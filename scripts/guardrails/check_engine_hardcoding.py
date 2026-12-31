#!/usr/bin/env python3
"""Guardrail 1: block new game-specific hardcoding under engine/.

Checks tracked files under engine/ (and optionally untracked files via
--include-untracked) for case-insensitive occurrences of DogWalkAudioStats,
DogWalk, Pinda, Chocomel, InteractableId, snow_patch, path_snowman,
Bark / Interact, snowGroundBounce, world_look_enabled, and januaryMs in both
file paths and text contents.

Pre-existing origin/main debt lives in a frozen, ratchet-only baseline JSON.
Any NEW occurrence must be covered by a separate, time-boxed allowlist YAML
entry with non-empty `approved-by` and valid unexpired `until: YYYY-MM-DD`.
Allowlist validation always runs, even if no new occurrence is present.
"""

from __future__ import annotations

import argparse
import datetime as dt
import fnmatch
import json
import re
import subprocess
import sys
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
from typing import Any

TERMS = (
    "dogwalkaudiostats",
    "dogwalk",
    "pinda",
    "chocomel",
    "interactableid",
    "snow_patch",
    "path_snowman",
    "bark / interact",
    "snowgroundbounce",
    "world_look_enabled",
    "januaryms",
)
# Order longer/more-specific terms before prefixes (e.g. DogWalkAudioStats before dogwalk).
TERM_RE = re.compile(
    "(" + "|".join(re.escape(term) for term in TERMS) + ")",
    re.IGNORECASE,
)
DATE_RE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
VALID_KINDS = ("content", "path", "both")
ALLOWED_KEYS = frozenset({"path", "kind", "pattern", "approved-by", "until", "reason"})


@dataclass(frozen=True)
class AllowlistEntry:
    index: int
    path: str
    kind: str
    pattern: str | None
    compiled_pattern: re.Pattern[str] | None
    approved_by: str
    until: dt.date
    reason: str


def _normalize_rel_path(path_str: str) -> str:
    return path_str.replace("\\", "/").lstrip("./")


def _normalize_line(line: str) -> str:
    return re.sub(r"\s+", " ", line.strip())


def _is_binary(raw: bytes) -> bool:
    return b"\x00" in raw[:8192]


def _strip_inline_comment(value: str) -> str:
    in_single = False
    in_double = False
    escaped = False
    for idx, ch in enumerate(value):
        if escaped:
            escaped = False
            continue
        if ch == "\\" and in_double:
            escaped = True
            continue
        if ch == "'" and not in_double:
            in_single = not in_single
        elif ch == '"' and not in_single:
            in_double = not in_double
        elif ch == "#" and not in_single and not in_double:
            if idx == 0 or value[idx - 1].isspace():
                return value[:idx].rstrip()
    return value.rstrip()


def _unquote_yaml_scalar(raw_val: str) -> str:
    val = _strip_inline_comment(raw_val).strip()
    if len(val) >= 2 and val[0] == val[-1] and val[0] in ("'", '"'):
        quote = val[0]
        inner = val[1:-1]
        if quote == '"':
            inner = inner.replace('\\"', '"').replace("\\\\", "\\")
        else:
            inner = inner.replace("''", "'")
        return inner.strip()
    return val


def _parse_kv_line(text: str, line_no: int) -> tuple[str, str]:
    if ":" not in text:
        raise ValueError(f"line {line_no}: expected 'key: value', got {text!r}")
    key, raw_val = text.split(":", 1)
    key = key.strip()
    if not key:
        raise ValueError(f"line {line_no}: empty key in {text!r}")
    return key, _unquote_yaml_scalar(raw_val)


def parse_allowlist(allowlist_path: Path, today: dt.date) -> tuple[list[AllowlistEntry], list[str]]:
    """Parse and strictly validate the flat YAML-subset allowlist file."""
    errors: list[str] = []
    if not allowlist_path.is_file():
        return [], [f"allowlist file not found: {allowlist_path}"]

    text = allowlist_path.read_text(encoding="utf-8-sig", errors="replace")
    raw_entries: list[tuple[int, dict[str, str]]] = []
    current: dict[str, str] | None = None
    saw_header = False

    for line_no, raw_line in enumerate(text.splitlines(), start=1):
        stripped_no_comment = _strip_inline_comment(raw_line).strip()
        if not stripped_no_comment:
            continue

        indent = len(raw_line) - len(raw_line.lstrip(" "))
        if "\t" in raw_line[:indent]:
            errors.append(f"{allowlist_path}:{line_no}: tabs are not allowed for indentation")
            continue

        if indent == 0 and stripped_no_comment == "exemptions: []":
            if saw_header or raw_entries:
                errors.append(f"{allowlist_path}:{line_no}: duplicate 'exemptions' key")
            saw_header = True
            continue

        if indent == 0 and stripped_no_comment == "exemptions:":
            if saw_header or raw_entries:
                errors.append(f"{allowlist_path}:{line_no}: duplicate 'exemptions' key")
            saw_header = True
            continue

        if stripped_no_comment.startswith("- ") or stripped_no_comment == "-":
            if current is not None:
                raw_entries.append((current_start, current))
            current = {}
            current_start = line_no
            rest = stripped_no_comment[1:].strip()
            if rest:
                try:
                    k, v = _parse_kv_line(rest, line_no)
                    if k in current:
                        errors.append(f"{allowlist_path}:{line_no}: duplicate key {k!r}")
                    current[k] = v
                except ValueError as exc:
                    errors.append(f"{allowlist_path}: {exc}")
            continue

        if current is None:
            errors.append(
                f"{allowlist_path}:{line_no}: unexpected line outside exemptions list: {stripped_no_comment!r}"
            )
            continue

        try:
            k, v = _parse_kv_line(stripped_no_comment, line_no)
            if k in current:
                errors.append(f"{allowlist_path}:{line_no}: duplicate key {k!r}")
            current[k] = v
        except ValueError as exc:
            errors.append(f"{allowlist_path}: {exc}")

    if current is not None:
        raw_entries.append((current_start, current))

    if not saw_header and not raw_entries and not errors:
        errors.append(f"{allowlist_path}: missing 'exemptions:' top-level key")

    entries: list[AllowlistEntry] = []
    for idx, (start_line, data) in enumerate(raw_entries, start=1):
        entry_errors: list[str] = []
        unknown_keys = sorted(set(data.keys()) - ALLOWED_KEYS)
        if unknown_keys:
            entry_errors.append(f"unknown key(s): {', '.join(unknown_keys)}")

        path_val = _normalize_rel_path(data.get("path", "").strip())
        if not path_val:
            entry_errors.append("missing or empty 'path'")

        kind = data.get("kind", "content").strip().lower()
        if kind not in VALID_KINDS:
            entry_errors.append(f"invalid 'kind' {kind!r} (expected one of {', '.join(VALID_KINDS)})")

        approved_by = data.get("approved-by", "").strip()
        if not approved_by:
            entry_errors.append("missing or empty 'approved-by'")

        until_raw = data.get("until", "").strip()
        until_date: dt.date | None = None
        if not until_raw:
            entry_errors.append("missing or empty 'until' (expected YYYY-MM-DD)")
        elif not DATE_RE.match(until_raw):
            entry_errors.append(f"invalid 'until' date {until_raw!r} (expected YYYY-MM-DD)")
        else:
            try:
                until_date = dt.date.fromisoformat(until_raw)
            except ValueError:
                entry_errors.append(f"invalid calendar date in 'until': {until_raw!r}")
            else:
                if until_date < today:
                    entry_errors.append(
                        f"expired exemption: until={until_raw} < today={today.isoformat()}"
                    )

        pattern_raw = data.get("pattern")
        pattern_val: str | None = None
        compiled_pattern: re.Pattern[str] | None = None
        if kind in ("content", "both"):
            if pattern_raw is None or not pattern_raw.strip():
                entry_errors.append(f"missing or empty 'pattern' (required when kind={kind!r})")
            else:
                pattern_val = pattern_raw.strip()
                if pattern_val != "*":
                    try:
                        compiled_pattern = re.compile(pattern_val, re.IGNORECASE)
                    except re.error as exc:
                        entry_errors.append(f"invalid regex in 'pattern' {pattern_val!r}: {exc}")
        elif pattern_raw is not None and pattern_raw.strip():
            pattern_val = pattern_raw.strip()

        reason = data.get("reason", "").strip()

        if entry_errors:
            errors.append(
                f"{allowlist_path}:{start_line} (entry #{idx}, path={path_val or '<missing>'}): "
                + "; ".join(entry_errors)
            )
            continue

        assert until_date is not None
        entries.append(
            AllowlistEntry(
                index=idx,
                path=path_val,
                kind=kind,
                pattern=pattern_val,
                compiled_pattern=compiled_pattern,
                approved_by=approved_by,
                until=until_date,
                reason=reason,
            )
        )

    return entries, errors


def _entry_matches_path(entry: AllowlistEntry, rel_path: str) -> bool:
    if rel_path == entry.path:
        return True
    return fnmatch.fnmatchcase(rel_path, entry.path)


def _is_path_allowed(entries: list[AllowlistEntry], rel_path: str) -> bool:
    for entry in entries:
        if entry.kind in ("path", "both") and _entry_matches_path(entry, rel_path):
            return True
    return False


def _is_content_allowed(entries: list[AllowlistEntry], rel_path: str, norm_line: str) -> bool:
    for entry in entries:
        if entry.kind not in ("content", "both"):
            continue
        if not _entry_matches_path(entry, rel_path):
            continue
        if entry.pattern == "*":
            return True
        if entry.compiled_pattern is not None and entry.compiled_pattern.search(norm_line):
            return True
    return False


def list_engine_files(repo_root: Path, include_untracked: bool) -> list[str]:
    cmd = ["git", "-C", str(repo_root), "ls-files", "-z"]
    if include_untracked:
        cmd.extend(["-co", "--exclude-standard"])
    cmd.extend(["--", "engine"])
    proc = subprocess.run(cmd, capture_output=True, check=False)
    if proc.returncode != 0:
        stderr = proc.stderr.decode("utf-8", errors="replace").strip()
        raise RuntimeError(f"git ls-files failed (exit {proc.returncode}): {stderr}")
    raw_paths = [p.decode("utf-8", errors="surrogateescape") for p in proc.stdout.split(b"\x00") if p]
    return sorted({_normalize_rel_path(p) for p in raw_paths})


def get_head_commit(repo_root: Path) -> str:
    proc = subprocess.run(
        ["git", "-C", str(repo_root), "rev-parse", "HEAD"],
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        return "unknown"
    return proc.stdout.strip()


def scan_engine(
    repo_root: Path, include_untracked: bool
) -> tuple[list[str], dict[str, dict[str, int]], dict[str, dict[str, list[int]]]]:
    """Return (path_matches, content_counts, line_numbers)."""
    files = list_engine_files(repo_root, include_untracked)
    path_matches: list[str] = []
    content_counts: dict[str, dict[str, int]] = {}
    line_numbers: dict[str, dict[str, list[int]]] = {}

    for rel_path in files:
        full_path = repo_root / rel_path
        if not full_path.is_file() or full_path.is_symlink():
            continue

        if TERM_RE.search(rel_path):
            path_matches.append(rel_path)

        raw = full_path.read_bytes()
        if _is_binary(raw):
            continue

        text = raw.decode("utf-8", errors="replace")
        counts: Counter[str] = Counter()
        lines_by_norm: dict[str, list[int]] = {}
        for line_no, line in enumerate(text.splitlines(), start=1):
            if TERM_RE.search(line):
                norm = _normalize_line(line)
                counts[norm] += 1
                lines_by_norm.setdefault(norm, []).append(line_no)

        if counts:
            content_counts[rel_path] = dict(sorted(counts.items()))
            line_numbers[rel_path] = lines_by_norm

    return sorted(path_matches), dict(sorted(content_counts.items())), line_numbers


def load_baseline(baseline_path: Path) -> tuple[set[str], dict[str, dict[str, int]], dict[str, Any]]:
    if not baseline_path.is_file():
        raise FileNotFoundError(f"baseline file not found: {baseline_path}")
    data = json.loads(baseline_path.read_text(encoding="utf-8-sig"))
    if data.get("schema_version") != 1:
        raise ValueError(f"unsupported baseline schema_version: {data.get('schema_version')!r}")
    path_matches = {_normalize_rel_path(p) for p in data.get("path_matches", [])}
    content_matches: dict[str, dict[str, int]] = {}
    for rel, lines in data.get("content_matches", {}).items():
        content_matches[_normalize_rel_path(rel)] = {str(k): int(v) for k, v in lines.items()}
    return path_matches, content_matches, data


def write_baseline(
    baseline_path: Path,
    commit: str,
    path_matches: list[str],
    content_counts: dict[str, dict[str, int]],
) -> None:
    payload = {
        "schema_version": 1,
        "generated_from_commit": commit,
        "terms": list(TERMS),
        "path_matches": sorted(path_matches),
        "content_matches": {
            rel: dict(sorted(lines.items()))
            for rel, lines in sorted(content_counts.items())
            if lines
        },
    }
    baseline_path.parent.mkdir(parents=True, exist_ok=True)
    baseline_path.write_text(json.dumps(payload, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def _extract_terms(text: str) -> str:
    seen: list[str] = []
    for match in TERM_RE.finditer(text):
        tok = match.group(0)
        if tok.lower() not in [s.lower() for s in seen]:
            seen.append(tok)
    return ", ".join(seen)


def main(argv: list[str] | None = None) -> int:
    default_repo_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=default_repo_root)
    parser.add_argument(
        "--baseline",
        type=Path,
        default=None,
        help="Path to frozen baseline JSON (default: <repo-root>/scripts/guardrails/engine_game_hardcoding_baseline.json)",
    )
    parser.add_argument(
        "--allowlist",
        type=Path,
        default=None,
        help="Path to expiring allowlist YAML (default: <repo-root>/scripts/guardrails/engine_game_hardcoding_allowlist.yaml)",
    )
    parser.add_argument(
        "--include-untracked",
        action="store_true",
        help="Also scan untracked non-ignored files under engine/",
    )
    parser.add_argument(
        "--today",
        type=str,
        default=None,
        help="Override current UTC date (YYYY-MM-DD) for deterministic expiry testing",
    )
    parser.add_argument(
        "--generate-baseline",
        action="store_true",
        help="Generate/overwrite baseline JSON from current tracked engine/ files",
    )
    parser.add_argument(
        "--ratchet-baseline",
        action="store_true",
        help="Only remove or decrement baseline entries no longer present; refuse additions",
    )
    args = parser.parse_args(argv)

    repo_root = args.repo_root.resolve()
    baseline_path = (
        args.baseline
        if args.baseline is not None
        else repo_root / "scripts" / "guardrails" / "engine_game_hardcoding_baseline.json"
    )
    allowlist_path = (
        args.allowlist
        if args.allowlist is not None
        else repo_root / "scripts" / "guardrails" / "engine_game_hardcoding_allowlist.yaml"
    )

    if args.today is not None:
        if not DATE_RE.match(args.today):
            print(f"[hardcoding-guard] ERROR: invalid --today value {args.today!r} (expected YYYY-MM-DD)", file=sys.stderr)
            return 1
        try:
            today = dt.date.fromisoformat(args.today)
        except ValueError:
            print(f"[hardcoding-guard] ERROR: invalid calendar date in --today {args.today!r}", file=sys.stderr)
            return 1
    else:
        today = dt.datetime.now(dt.timezone.utc).date()

    if args.generate_baseline and args.ratchet_baseline:
        print("[hardcoding-guard] ERROR: cannot combine --generate-baseline and --ratchet-baseline", file=sys.stderr)
        return 1

    if args.generate_baseline:
        path_matches, content_counts, _ = scan_engine(repo_root, include_untracked=False)
        commit = get_head_commit(repo_root)
        write_baseline(baseline_path, commit, path_matches, content_counts)
        total_lines = sum(sum(c.values()) for c in content_counts.values())
        print(
            f"[hardcoding-guard] Generated baseline at {baseline_path} "
            f"(commit={commit[:12]}, files={len(set(path_matches) | set(content_counts))}, "
            f"path_matches={len(path_matches)}, content_lines={total_lines})"
        )
        return 0

    try:
        base_paths, base_content, base_raw = load_baseline(baseline_path)
    except Exception as exc:
        print(f"[hardcoding-guard] ERROR: failed to load baseline: {exc}", file=sys.stderr)
        return 1

    if args.ratchet_baseline:
        path_matches, content_counts, _ = scan_engine(repo_root, include_untracked=False)
        obs_path_set = set(path_matches)
        new_paths = sorted(obs_path_set - base_paths)
        if new_paths:
            print(
                f"[hardcoding-guard] ERROR: --ratchet-baseline refuses to add new path(s): {', '.join(new_paths[:10])}",
                file=sys.stderr,
            )
            return 1
        ratcheted_paths = sorted(base_paths & obs_path_set)
        ratcheted_content: dict[str, dict[str, int]] = {}
        for rel, base_lines in sorted(base_content.items()):
            obs_lines = content_counts.get(rel, {})
            for norm, allowed in sorted(base_lines.items()):
                obs = obs_lines.get(norm, 0)
                if obs > allowed:
                    print(
                        f"[hardcoding-guard] ERROR: --ratchet-baseline refuses to increase {rel}: {norm[:120]!r} ({allowed} -> {obs})",
                        file=sys.stderr,
                    )
                    return 1
                if obs > 0:
                    ratcheted_content.setdefault(rel, {})[norm] = obs
        write_baseline(
            baseline_path,
            str(base_raw.get("generated_from_commit", get_head_commit(repo_root))),
            ratcheted_paths,
            ratcheted_content,
        )
        print(f"[hardcoding-guard] Ratcheted baseline at {baseline_path}")
        return 0

    # Always validate allowlist strictly, even when there are no new occurrences.
    allowlist_entries, allowlist_errors = parse_allowlist(allowlist_path, today)

    try:
        path_matches, content_counts, line_numbers = scan_engine(repo_root, args.include_untracked)
    except Exception as exc:
        print(f"[hardcoding-guard] ERROR: scan failed: {exc}", file=sys.stderr)
        return 1

    path_violations: list[str] = []
    for rel_path in path_matches:
        if rel_path in base_paths:
            continue
        if _is_path_allowed(allowlist_entries, rel_path):
            continue
        path_violations.append(f"PATH {rel_path} (matched: {_extract_terms(rel_path)})")

    content_violations: list[str] = []
    for rel_path, counts in content_counts.items():
        base_lines = base_content.get(rel_path, {})
        for norm, obs in counts.items():
            allowed = base_lines.get(norm, 0)
            if obs <= allowed:
                continue
            excess = obs - allowed
            if _is_content_allowed(allowlist_entries, rel_path, norm):
                continue
            ln_list = line_numbers.get(rel_path, {}).get(norm, [])
            line_hint = f":{ln_list[0]}" if ln_list else ""
            snippet = norm if len(norm) <= 140 else norm[:137] + "..."
            content_violations.append(
                f"CONTENT {rel_path}{line_hint} (matched: {_extract_terms(norm)}, "
                f"count={obs}, baseline={allowed}, excess={excess}): {snippet}"
            )

    if allowlist_errors or path_violations or content_violations:
        print("[hardcoding-guard] FAILED", file=sys.stderr)
        if allowlist_errors:
            print(f"\nAllowlist validation errors ({len(allowlist_errors)}):", file=sys.stderr)
            for err in allowlist_errors:
                print(f"  - {err}", file=sys.stderr)
        if path_violations:
            print(f"\nNew game-specific path violations ({len(path_violations)}):", file=sys.stderr)
            for v in path_violations:
                print(f"  - {v}", file=sys.stderr)
        if content_violations:
            print(f"\nNew game-specific content violations ({len(content_violations)}):", file=sys.stderr)
            for v in content_violations:
                print(f"  - {v}", file=sys.stderr)
        print(
            "\nFix: remove the game-specific reference from engine/, or add a time-boxed "
            f"entry with 'approved-by' and 'until: YYYY-MM-DD' to {allowlist_path}.",
            file=sys.stderr,
        )
        return 1

    total_lines = sum(sum(c.values()) for c in content_counts.values())
    all_files = len(set(path_matches) | set(content_counts))
    print(
        f"[hardcoding-guard] OK (today={today.isoformat()}, allowlist_entries={len(allowlist_entries)}, "
        f"baselined_or_allowed_files={all_files}, path_matches={len(path_matches)}, content_lines={total_lines})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
