---
name: write-skill
preamble-tier: 2
version: 0.1.0
description: "Write or slim an agent skill without bloat: edit ladder, levels, drift and size checks, full diets. Use for: write a skill, improve this skill. (gstack)"
triggers:
  - write a skill
  - improve this skill
  - add this lesson to the skill
  - put this skill on a diet
allowed-tools:
  - Bash
  - Read
  - Write
  - Edit
  - Grep
  - Glob
  - AskUserQuestion
  - Bash(~/.claude/skills/gstack/bin/gstack-skill-load:*)
---

This skill is the git submodule file `.cursor/vendor/gstack/write-skill/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-write-skill/`. Do not update or commit the submodule pin from this skill.