---
title: "Animation Visual Editor Slice 1: StateMachine Crossfade, Document CRUD/Undo, and Live Snapshot"
status: Accepted
date: 2026-12-26
---

# Animation Visual Editor Slice 1: StateMachine Crossfade, Document CRUD/Undo, and Live Snapshot

## Context

Animation Phases 4–7 ([ADR 0025](0025-animation-tree-phase-4.md)–[ADR 0030](0030-animation-tree-canvas-phase-7.md)) established the runtime `AnimationTree` (BlendSpace1D/2D, Blend2, OneShot, Add2, TimeSeek, StateMachine, bone filters, method dispatch), `.animtree.yaml` v2 assets, and a minimal `AnimationTreeCanvasDocument` with append-only authoring helpers.

To deliver a complete visual animation editor without mixing runtime, document-model, and Slint UI churn in one change, the Animation Visual Editor is split into three slices:

- **Slice 1 (this ADR):** StateMachine runtime upgrades, full `AnimationTreeCanvasDocument` CRUD with coalesced Undo/Redo and Breadcrumb navigation, and a device-free/Slint-free `AnimationTreeLiveSnapshot` + parameter scrub data layer.
- **Slice 2:** `DockPanelKind::animation_tree` Slint 2D visual node canvas, StateMachine/BlendSpace sub-graph editors, and live Viewport inspector binding.
- **Slice 3:** `AnimationWindowPanel` keyframe, curve, and method/event track editing.

## Decisions

### 1. StateMachine runtime upgrades & YAML v2 backward compatibility

- Keep `AnimationTreeTopologyData::kVersion = 2`. All new fields (`start_state`, BlendSpace1D/2D axis ranges, `int`/`trigger` tree parameters, transition `fade_duration`, `at_end`, and multi-condition AND `conditions`) are optional with backward-compatible defaults. Legacy Phase 5 (v1) and Phase 7 (v2) `.animtree.yaml` files continue to parse without modification.
- Retain all legacy flat condition fields on both `AnimationTreeTopologyData::TransitionDef` and `StateMachineTransition` so existing C++ callers and `slint_system.cpp` continue compiling and displaying labels unchanged. When `conditions` is non-empty, all entries are ANDed together and `conditions[0]` is mirrored into the legacy flat fields.
- Upgrade `animation_sampler.{h,cpp}` with `captureSkeletonPoseLocal`, `applyPoseLocalOntoSkeleton`, and `blendPoseBuffersOntoSkeleton`, and enforce explicit shortest-arc slerp (`dot < 0` hemisphere flip) in `blendBoneTransforms`.
- Implement per-edge crossfades (`travel(state, fade_duration)` and `fade_duration` on transition edges). Interrupting an active crossfade captures the current blended base state-machine pose (excluding OneShot, Add2, and modifiers) into a flat pose buffer (`use_captured_pose = true`), guaranteeing O(1) blend depth with no pops or recursion.
- Support `at_end` auto-exit transitions: non-looping clips fire when `m_sample_time >= len`; looping clips fire on the exact step `m_sample_time` wraps past `len` (`m_loop_end_crossed_this_step` is cleared at the end of the step). Destination clocks reset to `0.0f` on transition so chained `at_end` edges never skip states.
- Add `TreeParamKind::Int` and `TreeParamKind::Trigger`. Triggers auto-reset to `false` only when the winning transition referencing them actually fires.
- Keep `AnimationTree::advance()` deterministic: pre-advance transition pass, clock/crossfade/OneShot advance, post-advance `at_end` transition pass (skipped if a transition already fired this step), method-key dispatch, and skeleton refresh.
- Add `start_state` and `startDefaultState()`, plus read-only inspection getters (`isStateCrossfading`, `getCrossfade*`, `getOneShotTime`, `getCurrentStateDuration`, `getStateDefinition`), visitors (`visitTreeParams`, `visitBlend2Nodes`), and exact weight queries (`computeBlendSpace1DWeights`, `computeBlendSpace2DWeights`).
- Preserve BlendSpace1D/2D axis ranges (`min_scalar`/`max_scalar`, `min_x`/`max_x`/`min_y`/`max_y`) across both `AssetYaml` and `applyTopologyData`/`exportTopologyData`.

### 2. Full `AnimationTreeCanvasDocument` CRUD, Undo/Redo, and Breadcrumbs

- Add equality operators (`operator==` / `operator!=`) across `AnimationTreeTopologyData` and its nested structs for no-op mutation detection.
- Maintain a 100-entry Undo/Redo history (`k_max_undo_depth = 100`) with saved-baseline dirty tracking (`m_undo_cursor != m_save_baseline || (m_dragging && m_drag_mutated)`). Undoing back to the saved revision clears `isDirty()`; branching history or evicting the saved baseline invalidates it cleanly.
- Provide `beginDrag` / `endDrag` / `cancelDrag` coalescing for `setNodePosition`, `moveBlendSpace1DPoint`, and `moveBlendSpace2DPoint` so interactive dragging commits exactly one undo entry (or zero for a no-op drag).
- Implement full CRUD with cascading rename/remove integrity across top-level pipeline nodes (base selection, Blend2 + bone filter, OneShot, Add2 + bone filter, TimeSeek explicit elapse, canvas layout), StateMachine (states, `start_state`, transitions, reorder, multi-condition AND list), BlendSpace1D/2D (defaults, min/max ranges, points), and parameter table (`bool`, `float`, `int`, `trigger`, rename/remove/type-change cascades).
- Add a Breadcrumb sub-graph navigation stack (`RootPipeline`, `StateMachine`, `BlendSpace1D`, `BlendSpace2D`, `Blend2`) with rename updates and auto-reconciliation on remove, undo/redo, and Inspector YAML replacement.

### 3. Device-free, Slint-free `AnimationTreeLiveSnapshot` layer

- Introduce `engine/src/runtime/function/editor/animation_tree_live_snapshot.{h,cpp}` with zero Vulkan and zero Slint dependencies.
- `collectAnimationTreeLiveSnapshot()` returns deterministic, name-sorted snapshots of active state/progress, crossfade telemetry, BlendSpace1D/2D active weights, Blend2 amounts, OneShot progress, Add2 state, and live `bool`/`float`/`int`/`trigger` parameter values. Passing `nullptr` returns a clean offline snapshot (`valid == false`).
- Provide offline-safe live scrub helpers (`scrubAnimationTreeParam*`, `triggerAnimationTreeParam`, `scrubAnimationTreeBlendSpace*`, `scrubAnimationTreeBlend2Amount`, `scrubAnimationTreeAdd2Weight`, `triggerAnimationTreeOneShot`, `scrubAnimationTreeTravel`) that return `false` when `tree == nullptr`.
- Provide `applyDocumentTopologyToLiveTree()` to hot-apply open document edits onto a bound `AnimationTree` while preserving active status and re-entering the current state (or `start_state`).

## Consequences

- Slice 2 can bind the Slint 2D visual editor directly to `AnimationTreeCanvasDocument` and `AnimationTreeLiveSnapshot` without rewriting runtime or undo semantics.
- All Slice 1 logic is unit-testable headless with zero GPU or UI host dependencies.
- Existing `animation_tree_asset.{h,cpp}` and `slint_system.cpp` continue working without API breakage.

## Non-goals

- No Slint `.slint` or `slint_*.cpp` panel changes are included in Slice 1.
- Arbitrary OR-group condition expression trees are deferred; edges use flat AND-lists of conditions.
- Inertialization blending is deferred; interrupt-and-blend uses a flat base-pose snapshot.
