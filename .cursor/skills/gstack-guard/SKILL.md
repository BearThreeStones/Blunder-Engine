---
name: guard
version: 0.1.0
description: "Full safety mode: destructive command warnings + directory-scoped edits. (gstack)"
triggers:
  - full safety mode
  - guard against mistakes
  - maximum safety
allowed-tools:
  - Bash
  - Read
  - AskUserQuestion
hooks:
  PreToolUse:
    - matcher: "Bash"
      hooks:
        - type: command
          command: 'bash -c ''R=$(git rev-parse --show-toplevel 2>/dev/null); S="$R/.cursor/vendor/gstack/careful/bin/check-careful.sh"; [ -x "$S" ] || S="$HOME/.claude/skills/gstack/careful/bin/check-careful.sh"; exec bash "$S"'''
          statusMessage: "Checking for destructive commands..."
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

This skill is the git submodule file `.cursor/vendor/gstack/guard/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-guard/`. Do not update or commit the submodule pin from this skill.
