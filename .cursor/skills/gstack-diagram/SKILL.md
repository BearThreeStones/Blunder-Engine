---
name: diagram
preamble-tier: 1
version: 1.0.0
description: "Turn English or mermaid into a diagram triplet: source, editable .excalidraw file, and rendered SVG + PNG. Use for: make a diagram, draw a diagram. (gstack)"
allowed-tools:
  - Bash
  - Read
  - Write
  - AskUserQuestion
  - Bash(~/.claude/skills/gstack/bin/gstack-skill-load:*)
triggers:
  - make a diagram
  - draw a diagram
  - create a flowchart
  - diagram this
  - visualize this flow
  - architecture diagram
---

This skill is the git submodule file `.cursor/vendor/gstack/diagram/SKILL.md`. Read that file now and follow it in full. If that file names `$HOME/.claude/skills/gstack` or `~/.claude/skills/gstack`, use `.cursor/vendor/gstack` instead. This stub exists so Cursor discovers the skill under `.cursor/skills/gstack-diagram/`. Do not update or commit the submodule pin from this skill.