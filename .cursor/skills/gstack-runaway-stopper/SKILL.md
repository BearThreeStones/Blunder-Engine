---
name: runaway-stopper
preamble-tier: 1
version: 0.1.0
description: "Find runaway Capy threads and subagents, stop or rotate them safely, and prevent repeats. Use for: find runaway threads, stop runaway jobs. (gstack)"
triggers:
  - find runaway threads
  - stop runaway jobs
  - rotate this thread
  - token sweep
allowed-tools:
  - Bash
  - Read
  - Write
  - Bash(~/.claude/skills/gstack/bin/gstack-skill-load:*)
---

This skill is the git submodule file `.cursor/vendor/gstack/runaway-stopper/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-runaway-stopper/`. Do not update or commit the submodule pin from this skill.