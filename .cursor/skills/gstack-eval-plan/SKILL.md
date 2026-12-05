---
name: eval-plan
preamble-tier: 2
version: 1.0.0
description: |
  Preregister a paid eval (bars, arms, decoys, stop rules), dry-run it at zero cost,
  then run a three-item priced pilot whose spend table gates approval. (gstack)
triggers:
  - plan an eval
  - preregister an eval
  - how much will this eval cost
  - pilot the eval
allowed-tools:
  - Bash
  - Read
  - Write
  - Edit
  - Glob
  - Grep
  - AskUserQuestion
  - Bash(~/.claude/skills/gstack/bin/gstack-skill-load:*)
---

This skill is the git submodule file `.cursor/vendor/gstack/eval-plan/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-eval-plan/`. Do not update or commit the submodule pin from this skill.