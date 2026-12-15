---
name: test-audit
preamble-tier: 2
version: 1.0.0
description: "Find low-value or duplicate tests and the test-only code they keep alive. Use for: audit the test suite, find low-value tests. (gstack)"
triggers:
  - audit the test suite
  - find low-value tests
  - prune useless tests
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

This skill is the git submodule file `.cursor/vendor/gstack/test-audit/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-test-audit/`. Do not update or commit the submodule pin from this skill.