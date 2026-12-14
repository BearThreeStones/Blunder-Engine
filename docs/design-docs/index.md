# Design docs

> Why and boundaries — not step-by-step how-to. For procedures, see [docs/agents/](../agents/). Every decision record is listed in [../adr/index.md](../adr/index.md).

| Document | Purpose |
|----------|---------|
| [architecture.md](architecture.md) | README five-layer model mapped to repo layout |
| [../golden-principles.md](../golden-principles.md) | Agent must-follow rules |
| [../../CONTENT_LAYOUT.md](../../CONTENT_LAYOUT.md) | Assets / Resources virtual paths and cook pipeline |
| [../adr/0012-pull-asset-pipeline.md](../adr/0012-pull-asset-pipeline.md) | Pull Asset Pipeline decision (three-tier + GUID refs) |
| [../adr/0014-play-mode-separate-player-process.md](../adr/0014-play-mode-separate-player-process.md) | Play Mode via dedicated Player process + IPC |
| [../adr/0047-play-reload.md](../adr/0047-play-reload.md) | Play Reload reinstantiates the captured On-disk Play entry |
| [../adr/0048-play-authorship-patch.md](../adr/0048-play-authorship-patch.md) | Play authorship patch: sealed Live Commands by entity name |
| [../adr/0051-docs-github-pages.md](../adr/0051-docs-github-pages.md) | Docs site: GitHub Pages + Jekyll same-shape tree |
| [../../CONTEXT.md](../../CONTEXT.md#asset-pipeline) | Asset pipeline domain vocabulary |
| [../../CONTEXT.md](../../CONTEXT.md#play) | Play Mode / Player domain vocabulary |

When changing boundaries (new top-level module, moving editor code, new content roots), update `architecture.md` and any affected agent guides in the same change.
