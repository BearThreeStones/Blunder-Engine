---
name: ubicloud
preamble-tier: 2
version: 1.0.0
description: "Run a suite, build or eval on an ephemeral 4-vCPU Ubicloud VM with reaper and watchdog. Use for: run on ubicloud, ubicloud vm, remote test run. (gstack)"
triggers:
  - run on ubicloud
  - ubicloud vm
  - remote test run
  - full suite on a vm
allowed-tools:
  - Bash
  - Read
  - Bash(~/.claude/skills/gstack/bin/gstack-skill-load:*)
---

This skill is the git submodule file `.cursor/vendor/gstack/ubicloud/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-ubicloud/`. Do not update or commit the submodule pin from this skill.