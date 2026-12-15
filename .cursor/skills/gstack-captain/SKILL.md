---
name: captain
preamble-tier: 2
version: 1.0.0
description: "Control a crew of coding agents (/crew): lanes send READY; controller merges trains, keeps the digest, and fixes flakes. Use for: captain, crew. (gstack)"
triggers:
  - captain
  - crew
  - run the crew
  - merge train
  - call the slot
  - validate this ready
  - write the digest
  - flaky pass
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

This skill is the git submodule file `.cursor/vendor/gstack/captain/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-captain/`. Do not update or commit the submodule pin from this skill.