---
title: "Frame graph Slice 5b: Interactive Render Graph Node Editor and Live Inspector"
status: Accepted
date: 2026-12-26
---

# Frame graph Slice 5b: Interactive Render Graph Node Editor and Live Inspector

## Context

Frame Graph Slices 1–5a ([ADR 0061](0061-frame-graph-cpu-setup.md)–[ADR 0084](0084-frame-graph-asset-registry-hot-reload.md)) established a device-free compiled `FrameGraph`, transient resource aliasing, dedicated Async Compute with dual Timeline Semaphores and QFOT, parallel wave recording across per-worker command pools, and the `.rendergraph` asset format with a node registry, custom `.slang` passes, and atomic hot reload.

Authoring and debugging `.rendergraph` assets by hand remained error-prone because developers lacked:

- a visual node canvas with live typed-port compatibility and cycle checks,
- an inspector for parameters, `.slang` shaders, custom ports, and std430 push constants,
- inline dry-run and runtime hot-reload diagnostics linked back to offending nodes, and
- a live frame view showing actual executed vs culled passes, waves, queues, parallel recording flags, transient pool aliasing savings, synchronization waits/barriers, and honest CPU/GPU timings.

## Decisions

### 1. In-host dockable Slint panel (`DockPanelKind::render_graph`)

- Add `DockPanelKind::render_graph` (`11`) as an opt-in in-host dockable panel opened from the View menu (`Render Graph Editor`). Like `DockPanelKind::profiler`, it is not spawned on default startup, is skipped during session-restore persistence, and reports `dockPanelOpensNativeOsWindow() == false` so `FloatingPanelWindow` stays lean and default layout tests remain unchanged.
- Author the panel in `engine/src/runtime/function/slint/render_graph_editor_panel.slint` using `EditorTheme.*`, existing `editor_controls.slint` widgets, and BEM naming ([ADR 0076](0076-editor-and-dogwalk-ui-naming.md)).
- Isolate all Slint bridge logic, model projection, and SDL3 native file dialog queues in a dedicated translation unit (`engine/src/runtime/function/slint/slint_render_graph_panel.cpp`) compiled with `SKIP_PRECOMPILE_HEADERS ON` and `/Zm400;/bigobj` on MSVC to match `slint_console_panel.cpp` and avoid bloating `slint_system.cpp`.
- Route `SDL_ShowOpenFileDialog` / `SDL_ShowSaveFileDialog` through a main-thread pending request flag in `beginFrame()` and a `std::mutex`-protected completion queue so SDL background-thread callbacks never mutate Slint properties directly.

### 2. Device-free `RenderGraphEditorController`

- Introduce `engine/src/runtime/function/editor/render_graph_editor_controller.{h,cpp}` with zero Vulkan and zero Slint dependencies so all authoring logic is unit-testable headless.
- Owns the working `RenderGraphAsset`, file path, dirty baseline, coalesced Undo/Redo history (up to 100 entries; drags coalesce into one entry on `endNodeDrag()`), pan/zoom canvas state, and `editor_pos` persistence round-trip.
- Drives the categorized Add-Node palette directly from `FrameGraphNodeRegistry`.
- Validates typed port connections in real time (direction normalization, self-loop rejection, Texture vs Buffer shape, shape/usage compatibility, Async Compute queue legality, format compatibility, depth/color attachment rules, and BFS DAG cycle prevention). Connecting an unbound output synthesizes a compatible transient resource automatically.
- Computes and inspects std430 push-constant layout (offsets, sizes, alignments, and 128 B overflow detection) matching [ADR 0084](0084-frame-graph-asset-registry-hot-reload.md).
- Runs inline dry-run validation + `RenderGraphCompiler::buildAndCompile()` on mutations and merges runtime `RenderGraphHotReloadManager` diagnostics with click-to-focus node centering.
- Supports bidirectional selection sync between canvas nodes, live passes, and live resources.

### 3. Device-free `FrameGraphLiveSnapshot` and opt-in telemetry

- Add `engine/src/runtime/function/render/frame_graph/frame_graph_live_snapshot.{h,cpp}` with the compile-time `#if defined(VK_VERSION_1_0) || defined(VULKAN_H_) #error` guard in the `.cpp` (matching all other Slice 5a `frame_graph/*.cpp` translation units) so `frame_graph/` remains 100% device-free while allowing consumers to include both Vulkan and `frame_graph` headers in any order.
- Provide `FrameGraph::passResourceAccesses()` to inspect per-pass read/write resource indices for bidirectional pass-to-resource highlighting without changing scheduling or barrier planning.
- Provide `FrameGraphLiveSnapshotStore` as a thread-safe single-producer / multi-consumer mailbox gated by an atomic `isCaptureEnabled()` flag. When the Render Graph dock is closed or paused, capture is skipped with a single atomic read and zero overhead.
- Extend `VulkanFrameGraphExecutor::ExecuteSubmitParams` with opt-in `capture_pass_timings`:
  - Parallel waves write `std::chrono::steady_clock` durations to disjoint per-job slots (`m_wave_cpu_ms[k]`) and collect them only after `jobs->wait(wave_counter)` joins on the owner thread.
  - The serial single-command-buffer fast path emits a semantically equivalent Vulkan command stream (wave-grouped barriers before each wave rather than per-pass barriers) when `capture_pass_timings` is enabled and skips timing completely when disabled.
- Report GPU pass timings honestly: `mapPassNameToGpuTimestampZone()` matches only exact zones harvested by `FrameTimingService::ring().latest()` (`viewport.gbuffer`, `viewport.lighting`, `viewport.scene`, `viewport.ssao`, `viewport.volumetric_fog`, `viewport.copy`, `shadow`, `cull`, `froxel`). Uninstrumented passes report `has_gpu_time = false` and display `"—"`.
- Extend `RenderGraphHotReloadManager` with `lastReloadUnixMs()`, `hasAttemptedReload()`, and `loadFromTextWithBaseDir()` so in-memory Apply from the editor preserves relative `.slang` shader paths and keeps atomic staging/rollback semantics.
- Extend `RenderSystem` with `setActiveRenderGraphAssetFromText()`, `currentViewportGraphConfig()`, `isRenderGraphAssetOverrideActive()`, `frameGraphLiveSnapshots()`, and `frameGraphNodeRegistry()`. Camera Preview, Mesh Preview, and Scene Thumbnail remain completely isolated.

## Consequences

- Developers can visually author, validate, save, apply, hot-reload, and inspect Blunder Engine render graphs inside the editor with live telemetry and zero default-pipeline regression.
- `frame_graph/` remains completely decoupled from Vulkan headers.
- Default viewport startup and frame pacing are unaffected when the Render Graph panel is closed.

## Non-goals

- Native OS floating window support for `DockPanelKind::render_graph` is deferred to keep `FloatingPanelWindow` minimal.
- Dynamic per-pass GPU timestamp query pool expansion for arbitrary custom passes is deferred to a future profiler slice.
