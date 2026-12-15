---
name: modernize
preamble-tier: 2
version: 0.1.0
description: "Bring an aging PR onto its current base and decide: MODERNIZE, REWORK or CLOSE. Use for: modernize this pr, rebase this old pr. (gstack)"
triggers:
  - modernize this pr
  - rebase this old pr
  - revive this branch
  - is this pr still worth landing
allowed-tools:
  - Bash
  - Read
  - Grep
  - Glob
  - AskUserQuestion
  - Bash(~/.claude/skills/gstack/bin/gstack-skill-load:*)
disable-model-invocation: true
---

This skill is the git submodule file `.cursor/vendor/gstack/modernize/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-modernize/`. Do not update or commit the submodule pin from this skill.