# ADR 0087: Animation Visual Editor Slice 2 — 2D Visual Canvas, Dual-Track Inspector, and Live Runtime Binding

## Status

Accepted

## Context

Slice 1 ([ADR 0086](0086-animation-visual-editor-slice-1.md)) delivered StateMachine crossfade/interrupt, `AnimationTreeCanvasDocument` topology CRUD with coalesced Undo/Redo and sub-graph breadcrumbs, and the device-free `AnimationTreeLiveSnapshot` telemetry & scrub API. The UI remained a minimal Phase 7 Viewport overlay listing node IDs and edge labels.

Slice 2 upgrades this foundation into a full interactive 2D node-graph AnimationTree editor, mirroring the architecture established by Render Graph Slice 5b ([ADR 0085](0085-frame-graph-node-editor-live-inspector.md)).

## Decisions

1. **Device-Free, Slint-Free Controller (`AnimationTreeEditorController`)**:
   - Implemented under `engine/src/runtime/function/editor/animation_tree_editor_controller.{h,cpp}` with zero Vulkan, SDL, or Slint dependencies.
   - Owns viewport state (pan, cursor-centered zoom clamping, fit-to-view, reset, adaptive SVG grid generation), sub-graph projection (`RootPipeline`, `StateMachine`, `BlendSpace1D`, `BlendSpace2D`, `Blend2`) with bowed Bezier transitions + arrowheads, coalesced drag sessions, typed port wiring & transition creation, node/edge/parameter CRUD, breadcrumb drill-down, dual-track Inspector model projection & mutation, and live runtime overlay/scrubbing.
   - Fully unit-tested headlessly via `animation_tree_editor_controller_test`.

2. **In-Host Dockable Panel & Dedicated Slint Bridge TU**:
   - Added `DockPanelKind::animation_tree = 12` (`dockPanelOpensNativeOsWindow == false`, default bottom slot, skipped in `editor_session_restore.cpp` alongside `profiler` and `render_graph`), replacing the legacy fixed Viewport overlay.
   - Rebuilt `animation_tree_canvas_panel.slint` with toolbar, breadcrumb bar, contextual quick-add buttons, adaptive SVG grid, interactive BlendSpace 1D/2D domain with live cursor scrubbing, Bezier edges + arrowheads + midpoint pills, draggable/double-clickable nodes with live active/crossfade/pulse overlays, typed ports, positioned right-click context menu, dual-tab Inspector/Live pane, and `FocusScope` keyboard shortcuts.
   - Isolated Slint binding/diffing/live-entity-resolution in `engine/src/runtime/function/slint/slint_animation_tree_panel.cpp` (`SKIP_PRECOMPILE_HEADERS ON`, `/Zm400;/bigobj` on MSVC) to keep `slint_system.cpp` lean and prevent MSVC TU bloat.

3. **Dual-Track Inspector Synchronization & Validated Hot-Apply**:
   - `AnimationTreeCanvasSession::instance().document()` remains the single source of truth.
   - Enhanced the main `InspectorPanel` `AnimationTree` foldout with a dual-track selection summary, quick-edit field, live status badge, and Save action synced bidirectionally with the 2D canvas.
   - Every Inspector mutation flows through `AnimationTreeEditorController`, records Undo/Redo, updates the 2D canvas immediately, and hot-applies to any bound live `AnimationTree*` via Slice 1's `applyDocumentTopologyToLiveTree()`.

4. **`ObjectId`-Safe Live Binding & Clean Offline Fallback**:
   - Never caches raw `AnimationTree*` or `Object*` across frames; stores `ObjectId` + `AnimationTreeLiveBindMode` (`FollowSelection` vs `PinnedTarget`) and re-resolves via `ObjectDB::get()` / `SceneInstance::findBoundObject()` each tick.
   - When no compatible entity is bound, `collectAnimationTreeLiveSnapshot(nullptr)` clears all overlays (`valid == false`) and all scrub helpers return `false` safely while offline authoring remains fully functional.
   - Live scrubs call `advance(0.0f)` + `sampleBoundSkeleton()` and notify the Viewport via `RenderSystem::requestViewportRedraw()` and `SlintSystem::noteViewportLiveAuthoring()`.

## Consequences

- Full AnimationTree authoring, sub-graph drill-down, crossfade/BlendSpace/OneShot telemetry, and live parameter scrubbing work inside the editor without blocking offline workflows.
- Core editor logic stays testable headlessly on Windows and Linux CI.
- All Slint bindings (`*.gen.h` and `*Face.g.cs`) remain strictly synchronized via `slint_binding_gen --all engine/src/runtime/function/slint`.

## Non-Goals

- Slice 3 keyframe curve, bone track, and method-event timeline editing are deferred.
