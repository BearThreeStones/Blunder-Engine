---
name: digital-twin
preamble-tier: 1
version: 0.1.0
description: "Use when testing or verifying external APIs, webhooks, OAuth, billing, email, multi-service workers without live keys or mocks. Use for: digital twin. (gstack)"
allowed-tools:
  - Bash
  - Read
  - Edit
  - Write
  - Grep
  - Glob
  - AskUserQuestion
  - Bash(~/.claude/skills/gstack/bin/gstack-skill-load:*)
triggers:
  - digital twin
  - e2e test for api
  - tests without a live key
  - e2e test a webhook twin
  - end-to-end test a webhook fake
---

This skill is the git submodule file `.cursor/vendor/gstack/digital-twin/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-digital-twin/`. Do not update or commit the submodule pin from this skill.