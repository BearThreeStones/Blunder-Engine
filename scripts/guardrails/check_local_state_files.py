#!/usr/bin/env python3
"""Guardrail 2: block tracked local-state, crash-dump, log, and scratch files.

Forbidden rules (case-insensitive, POSIX-normalized paths):
  1. Basename starts with debug-, play-, hs_err_pid, or replay_pid
  2. Root directory starts with debug- or play-
  3. Basename ends with .log
  4. Path is .blunder/asset_registry.yaml or .blunder/editor_session_restore.yaml
     (at repo root or any project subdirectory)

Ancestor directory names like openspec/specs/play-mode/spec.md and
openspec/specs/debug-api/spec.md are explicitly allowed.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path, PurePosixPath

FORBIDDEN_BASENAME_PREFIXES = ("debug-", "play-", "hs_err_pid", "replay_pid")
FORBIDDEN_ROOT_DIR_PREFIXES = ("debug-", "play-")
FORBIDDEN_BLUNDER_FILES = (
    ".blunder/asset_registry.yaml",
    ".blunder/editor_session_restore.yaml",
)


def normalize_rel_path(path_str: str) -> str:
    p = path_str.strip().replace("\\", "/")
    while p.startswith("./"):
        p = p[2:]
    return p


def check_path(raw_path: str) -> str | None:
    """Return a violation reason if forbidden, otherwise None."""
    rel = normalize_rel_path(raw_path)
    if not rel:
        return None
    posix = PurePosixPath(rel)
    parts = posix.parts
    if not parts:
        return None

    name_lower = posix.name.lower()
    rel_lower = rel.lower()

    for prefix in FORBIDDEN_BASENAME_PREFIXES:
        if name_lower.startswith(prefix):
            return f"forbidden filename prefix '{prefix}*'"

    if len(parts) > 1:
        root_lower = parts[0].lower()
        for prefix in FORBIDDEN_ROOT_DIR_PREFIXES:
            if root_lower.startswith(prefix):
                return f"forbidden root scratch directory '{prefix}*/'"

    if name_lower.endswith(".log"):
        return "forbidden log file '*.log'"

    for suffix in FORBIDDEN_BLUNDER_FILES:
        if rel_lower == suffix or rel_lower.endswith("/" + suffix):
            return f"forbidden local state file '{suffix}'"

    return None


def list_repo_files(repo_root: Path, include_untracked: bool) -> list[str]:
    cmd = ["git", "-C", str(repo_root), "ls-files", "-z"]
    if include_untracked:
        cmd.extend(["-co", "--exclude-standard"])
    proc = subprocess.run(cmd, capture_output=True, check=False)
    if proc.returncode != 0:
        stderr = proc.stderr.decode("utf-8", errors="replace").strip()
        raise RuntimeError(f"git ls-files failed (exit {proc.returncode}): {stderr}")
    return [
        normalize_rel_path(p.decode("utf-8", errors="surrogateescape"))
        for p in proc.stdout.split(b"\x00")
        if p
    ]


def load_paths_file(paths_file: Path) -> list[str]:
    result: list[str] = []
    for line in paths_file.read_text(encoding="utf-8-sig", errors="replace").splitlines():
        s = line.strip()
        if not s or s.startswith("#"):
            continue
        result.append(normalize_rel_path(s))
    return result


def main(argv: list[str] | None = None) -> int:
    default_repo_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=default_repo_root)
    parser.add_argument(
        "--include-untracked",
        action="store_true",
        help="Also check untracked non-ignored files",
    )
    parser.add_argument(
        "--paths-file",
        type=Path,
        default=None,
        help="Check paths listed in a file (one per line) instead of git ls-files",
    )
    args = parser.parse_args(argv)

    try:
        if args.paths_file is not None:
            paths = load_paths_file(args.paths_file)
        else:
            paths = list_repo_files(args.repo_root.resolve(), args.include_untracked)
    except Exception as exc:
        print(f"[local-state-guard] ERROR: {exc}", file=sys.stderr)
        return 1

    violations: list[tuple[str, str]] = []
    for rel in paths:
        reason = check_path(rel)
        if reason is not None:
            violations.append((rel, reason))

    if violations:
        print(f"[local-state-guard] FAILED ({len(violations)} forbidden file(s)):", file=sys.stderr)
        for rel, reason in violations:
            print(f"  - {rel}: {reason}", file=sys.stderr)
        print(
            "\nFix: remove from git tracking (e.g. git rm --cached <path>) and ensure it is ignored.",
            file=sys.stderr,
        )
        return 1

    print(f"[local-state-guard] OK (checked {len(paths)} path(s))")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
