---
name: careful
version: 0.1.0
description: Safety guardrails for destructive commands. (gstack)
triggers:
  - be careful
  - warn before destructive
  - safety mode
allowed-tools:
  - Bash
  - Read
hooks:
  PreToolUse:
    - matcher: "Bash"
      hooks:
        - type: command
          command: 'bash -c ''R=$(git rev-parse --show-toplevel 2>/dev/null); S="$R/.cursor/vendor/gstack/careful/bin/check-careful.sh"; [ -x "$S" ] || S="$HOME/.claude/skills/gstack/careful/bin/check-careful.sh"; exec bash "$S"'''
          statusMessage: "Checking for destructive commands..."
---

This skill is the git submodule file `.cursor/vendor/gstack/careful/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-careful/`. Do not update or commit the submodule pin from this skill.
