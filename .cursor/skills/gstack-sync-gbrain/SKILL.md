---
name: sync-gbrain
preamble-tier: 2
version: 1.0.0
description: Keep gbrain current with this repo's code and refresh agent search guidance in CLAUDE.md. (gstack)
triggers:
  - sync gbrain
  - refresh gbrain
  - reindex repo
  - update gbrain
allowed-tools:
  - Bash
  - Read
  - Write
  - Edit
  - Glob
  - Grep
  - AskUserQuestion
---

This skill is the git submodule file `.cursor/vendor/gstack/sync-gbrain/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-sync-gbrain/`. Do not update or commit the submodule pin from this skill.
