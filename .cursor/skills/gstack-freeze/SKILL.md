---
name: freeze
version: 0.1.0
description: Restrict file edits to a specific directory for the session. (gstack)
triggers:
  - freeze edits to directory
  - lock editing scope
  - restrict file changes
allowed-tools:
  - Bash
  - Read
  - AskUserQuestion
hooks:
  PreToolUse:
    - matcher: "Edit"
      hooks:
        - type: command
          command: 'bash -c ''R=$(git rev-parse --show-toplevel 2>/dev/null); S="$R/.cursor/vendor/gstack/freeze/bin/check-freeze.sh"; [ -x "$S" ] || S="$HOME/.claude/skills/gstack/freeze/bin/check-freeze.sh"; exec bash "$S"'''
          statusMessage: "Checking freeze boundary..."
    - matcher: "Write"
      hooks:
        - type: command
          command: 'bash -c ''R=$(git rev-parse --show-toplevel 2>/dev/null); S="$R/.cursor/vendor/gstack/freeze/bin/check-freeze.sh"; [ -x "$S" ] || S="$HOME/.claude/skills/gstack/freeze/bin/check-freeze.sh"; exec bash "$S"'''
          statusMessage: "Checking freeze boundary..."
---

This skill is the git submodule file `.cursor/vendor/gstack/freeze/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-freeze/`. Do not update or commit the submodule pin from this skill.
