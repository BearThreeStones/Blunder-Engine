---
name: ci-audit
preamble-tier: 1
version: 0.2.0
description: "Audit GitHub Actions workflows, runner spend, cache reuse, concurrency, and VM defaults. Use for: ci audit, audit github actions, ci cost audit. (gstack)"
allowed-tools:
  - Bash
  - Read
  - Grep
  - Glob
  - AskUserQuestion
  - Bash(~/.claude/skills/gstack/bin/gstack-skill-load:*)
triggers:
  - ci audit
  - audit github actions
  - ci cost audit
  - runner spend audit
  - check workflow concurrency
---

This skill is the git submodule file `.cursor/vendor/gstack/ci-audit/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-ci-audit/`. Do not update or commit the submodule pin from this skill.