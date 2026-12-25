#!/usr/bin/env python3
"""Guardrail 3: require agy verification evidence on coding PR descriptions.

Coding PRs must include all three items in the PR body:
  1. Exact `agy` command invocation
  2. Exit code (e.g. `exit code: 0`, `rc=0`)
  3. Log path (e.g. `log path: logs/run.log` or a path ending in .log/.txt/.jsonl)

Skips cleanly (exit 0) for:
  - Non-pull_request events (push, workflow_dispatch, etc.)
  - Bot PRs (user type == Bot or login ends with [bot])
  - Docs-only / non-coding PRs
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any

COMMAND_RE = re.compile(r"(?im)(?:^|[\s`\"'(])agy(?:\.exe)?[ \t]+[a-z0-9_./:-]+")
EXIT_CODE_RE = re.compile(
    r"(?im)\b(?:exit[\s_-]*code|exit[\s_-]*status|rc)[ \t]*[:=][ \t]*\d+\b|\bexited[ \t]+with[ \t]+(?:code[ \t]+)?\d+\b"
)
LOG_PATH_RE = re.compile(
    r"(?im)(?:\blog[ \t_-]*path[ \t]*[:=][ \t]*`?[^\s`]+`?|(?:[A-Za-z]:[/\\]|/)?[\w.\-/\\]+[/\\][\w.\-]+\.(?:log|txt|jsonl)\b)"
)

NON_CODING_RULES: dict[str, tuple[tuple[str, ...], frozenset[str], tuple[str, ...]]] = {
    "engine": (
        ("docs/", "openspec/", ".github/pages/"),
        frozenset({"LICENSE", ".clang-format", ".editorconfig", "Blunder-Engine.code-workspace"}),
        (".md",),
    ),
    "game": (
        ("docs/",),
        frozenset({"LICENSE", ".editorconfig"}),
        (".md",),
    ),
}

TEMPLATE = """\
Required PR evidence template for coding PRs:
```text
Command: agy <exact command>
Exit code: 0
Log path: <path/to/output.log>
```"""


def normalize_rel_path(path_str: str) -> str:
    p = path_str.strip().replace("\\", "/")
    while p.startswith("./"):
        p = p[2:]
    return p


def is_non_coding_path(repo_kind: str, raw_path: str) -> bool:
    rel = normalize_rel_path(raw_path)
    prefixes, exact_names, suffixes = NON_CODING_RULES[repo_kind]
    if rel in exact_names:
        return True
    if any(rel.startswith(prefix) for prefix in prefixes):
        return True
    rel_lower = rel.lower()
    if any(rel_lower.endswith(suffix) for suffix in suffixes):
        return True
    return False


def _parse_next_link(link_header: str | None) -> str | None:
    if not link_header:
        return None
    for part in link_header.split(","):
        pieces = part.split(";")
        if len(pieces) < 2:
            continue
        url_part = pieces[0].strip()
        rel_part = ";".join(pieces[1:])
        if 'rel="next"' in rel_part and url_part.startswith("<") and url_part.endswith(">"):
            return url_part[1:-1]
    return None


def fetch_pr_files_from_api(repository: str, pr_number: int, token: str) -> list[str]:
    api_base = os.environ.get("GITHUB_API_URL", "https://api.github.com").rstrip("/")
    url: str | None = f"{api_base}/repos/{repository}/pulls/{pr_number}/files?per_page=100"
    files: list[str] = []
    while url:
        req = urllib.request.Request(
            url,
            headers={
                "Accept": "application/vnd.github+json",
                "Authorization": f"Bearer {token}",
                "X-GitHub-Api-Version": "2022-11-28",
                "User-Agent": "blunder-pr-evidence-guard",
            },
        )
        with urllib.request.urlopen(req, timeout=30) as resp:
            payload = json.loads(resp.read().decode("utf-8"))
            for item in payload:
                filename = item.get("filename")
                if filename:
                    files.append(normalize_rel_path(str(filename)))
                prev = item.get("previous_filename")
                if prev:
                    files.append(normalize_rel_path(str(prev)))
            url = _parse_next_link(resp.headers.get("Link"))
    return sorted(set(files))


def git_diff_names(repo_root: Path, diff_spec: str) -> list[str]:
    proc = subprocess.run(
        ["git", "-C", str(repo_root), "diff", "--name-only", diff_spec],
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"git diff --name-only {diff_spec} failed: {proc.stderr.strip()}")
    return sorted({normalize_rel_path(line) for line in proc.stdout.splitlines() if line.strip()})


def load_event(event_path: str | None) -> dict[str, Any]:
    if not event_path:
        return {}
    path = Path(event_path)
    if not path.is_file():
        return {}
    return json.loads(path.read_text(encoding="utf-8-sig"))


def check_evidence(body: str) -> list[str]:
    missing: list[str] = []
    if not COMMAND_RE.search(body):
        missing.append("agy command (e.g. `agy ...`)")
    if not EXIT_CODE_RE.search(body):
        missing.append("exit code (e.g. `exit code: 0` or `rc=0`)")
    if not LOG_PATH_RE.search(body):
        missing.append("log path (e.g. `log path: logs/run.log` or path ending in .log/.txt/.jsonl)")
    return missing


def main(argv: list[str] | None = None) -> int:
    default_repo_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", choices=("engine", "game"), required=True)
    parser.add_argument("--repo-root", type=Path, default=default_repo_root)
    parser.add_argument("--event-name", default=os.environ.get("GITHUB_EVENT_NAME", ""))
    parser.add_argument("--event-path", default=os.environ.get("GITHUB_EVENT_PATH", ""))
    parser.add_argument("--actor", default=None)
    parser.add_argument("--user-type", default=None)
    parser.add_argument("--pr-body-file", type=Path, default=None)
    parser.add_argument("--changed-files-file", type=Path, default=None)
    parser.add_argument("--base-ref", default=None)
    args = parser.parse_args(argv)

    event_name = (args.event_name or "").strip()
    if event_name != "pull_request":
        print(f"[pr-evidence] SKIP: event '{event_name or '<empty>'}' is not pull_request.")
        return 0

    event = load_event(args.event_path)
    pr = event.get("pull_request") if isinstance(event, dict) else None
    pr_user = (pr.get("user") if isinstance(pr, dict) else None) or {}

    actor = args.actor if args.actor is not None else str(pr_user.get("login") or os.environ.get("GITHUB_ACTOR") or "")
    user_type = args.user_type if args.user_type is not None else str(pr_user.get("type") or "")

    if user_type == "Bot" or actor.lower().endswith("[bot]"):
        print(f"[pr-evidence] SKIP: bot PR (actor={actor!r}, type={user_type!r}).")
        return 0

    repo_root = args.repo_root.resolve()
    changed_files: list[str] | None = None
    try:
        if args.changed_files_file is not None:
            raw_lines = args.changed_files_file.read_text(encoding="utf-8-sig", errors="replace").splitlines()
            changed_files = sorted(
                {normalize_rel_path(ln) for ln in raw_lines if ln.strip() and not ln.strip().startswith("#")}
            )
        elif args.base_ref is not None:
            changed_files = git_diff_names(repo_root, f"{args.base_ref}...HEAD")
        elif isinstance(pr, dict):
            repository = str(
                event.get("repository", {}).get("full_name") or os.environ.get("GITHUB_REPOSITORY") or ""
            )
            pr_number = pr.get("number") or event.get("number")
            token = os.environ.get("GITHUB_TOKEN") or os.environ.get("GH_TOKEN") or ""
            if repository and pr_number and token:
                try:
                    changed_files = fetch_pr_files_from_api(repository, int(pr_number), token)
                except (urllib.error.URLError, urllib.error.HTTPError, TimeoutError, ValueError) as exc:
                    print(f"[pr-evidence] WARN: GitHub API file listing failed ({exc}); trying git diff fallback.", file=sys.stderr)
            if changed_files is None:
                base_sha = str((pr.get("base") or {}).get("sha") or "")
                head_sha = str((pr.get("head") or {}).get("sha") or "")
                if base_sha and head_sha:
                    changed_files = git_diff_names(repo_root, f"{base_sha}...{head_sha}")
    except Exception as exc:
        print(f"[pr-evidence] ERROR: failed to determine changed files: {exc}", file=sys.stderr)
        return 1

    if changed_files is None:
        print(
            "[pr-evidence] ERROR: could not determine changed files "
            "(provide --changed-files-file, --base-ref, or GITHUB_TOKEN + GITHUB_EVENT_PATH).",
            file=sys.stderr,
        )
        return 1

    coding_files = [f for f in changed_files if not is_non_coding_path(args.repo, f)]
    if not coding_files:
        print(f"[pr-evidence] SKIP: non-coding / docs-only PR ({len(changed_files)} changed file(s)).")
        return 0

    if args.pr_body_file is not None:
        body = args.pr_body_file.read_text(encoding="utf-8-sig", errors="replace")
    elif isinstance(pr, dict):
        body = str(pr.get("body") or "")
    else:
        body = ""

    missing = check_evidence(body)
    if missing:
        print("[pr-evidence] FAILED: coding PR is missing required agy evidence:", file=sys.stderr)
        for item in missing:
            print(f"  - missing {item}", file=sys.stderr)
        shown = coding_files[:10]
        print(f"\nTriggering coding file(s) ({len(coding_files)} total):", file=sys.stderr)
        for f in shown:
            print(f"  - {f}", file=sys.stderr)
        if len(coding_files) > len(shown):
            print(f"  ... and {len(coding_files) - len(shown)} more", file=sys.stderr)
        print("\n" + TEMPLATE, file=sys.stderr)
        return 1

    print(
        f"[pr-evidence] OK: agy evidence present for coding PR "
        f"(repo={args.repo}, coding_files={len(coding_files)}, total_files={len(changed_files)})."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
