# ADR 0088: Animation Visual Editor Slice 3 — TRS & Method Event Timeline Editing, Undo/Redo, and Read-Only glTF Duplicate Protection

## Status

Accepted

## Context

Slice 1 ([ADR 0086](0086-animation-visual-editor-slice-1.md)) and Slice 2 ([ADR 0087](0087-animation-visual-editor-slice-2.md)) delivered interactive AnimationTree state-machine/blend authoring and live runtime binding. However, `AnimationWindowPanel` remained a read-only clip anatomy viewer: keyframes could not be selected, dragged, added, edited, or deleted; method events had no timeline track; and there was no safe authoring workflow to prevent in-place mutations on imported glTF clips (which re-import overwrites).

Additionally, `resolveAnimationClipFromAssets()` unconditionally transformed every loaded clip from glTF Y-up to engine Z-up (`convertClipTracksGltfToEngine`). Saving an edited engine-space clip without an explicit coordinate-space marker would double-rotate every track upon reload.

## Decisions

1. **Self-Contained `.anim.asset` Format & Explicit Coordinate Space**:
   - Introduce `AnimationClipCoordinateSpace` (`GltfYUp = 0`, `EngineZUp = 1`) on `AnimationClipData` (omitted from YAML when `GltfYUp` to preserve 100% backward compatibility with existing `.anim.yaml` intermediates and tests).
   - Introduce self-contained native `.anim.asset` files (`type: AnimationClip`, `guid`, `read_only: false`, `origin: native`, optional `duplicated_from`, `coordinate_space: engine_z_up`, `version: 1`, `name`, `duration`, `tracks`, optional `method_keys`).
   - Update `resolveAnimationClipFromAssets()` and `AnimationClipDocument::openFromAssetGuid()` to apply `convertClipTracksGltfToEngine()` only when `coordinate_space == GltfYUp`, then mark the in-memory clip `EngineZUp`. This eliminates double conversion on save/reload.
   - Register `.anim.asset` alongside `.animation.yaml` across `AssetRegistry`, `AssetImportService` (self-contained delete with no intermediate body), `AssetDependencyGraph`, Content Browser classification/drag/drop/delete, and `animation_clip_binding_ops.h`.

2. **Read-Only glTF Protection & One-Click Duplicate**:
   - Add optional `read_only` and `origin` fields on `AnimationClipAssetDescriptor`, emitted as `read_only: true` / `origin: gltf` by `gltf_animation_clip_extractor.cpp`.
   - `inspectAnimationClipOrigin()` reliably classifies clips as `ImportedGltfReadOnly` when `read_only == true`, `origin == "gltf"`, `source` is under `resources/Animations/` or `resources/Models/` or ends with `.gltf`/`.glb`, or `archived_source` ends with `.gltf`/`.glb` (catching legacy descriptors without explicit flags).
   - Every mutating method and `save()` on `AnimationClipDocument` is strictly blocked when `isReadOnly()` is true.
   - One-click Duplicate (`duplicateToEditableAsset` / `duplicateReadOnlyClip`) clones the once-converted engine Z-up clip into a unique `<folder>/<stem>_copy[_N].anim.asset` (checking both `FileSystem::exists` and `AssetRegistry::findGuidForPath`), registers & saves the registry, switches the document to editable mode with a clean history baseline, rebinds the logical clip name on `AnimationPlayer`, injects the cloned clip data, refreshes anatomy/preview, and returns before/after bindings so the UI shell records `makeSetAnimationPlayerClipBindingsCommand` onto Document History.

3. **Device-Free, Slint-Free Document & Controller Layer**:
   - `AnimationClipDocument` (`engine/src/runtime/function/editor/animation_clip_document.{h,cpp}`): owns TRS keyframe CRUD (Position/Scale `Vec3`, Rotation `Quat` normalized xyzw with zero/NaN guards and Euler degrees ZYX conversion via `SceneSerializer`), Method Event CRUD (`name`, `time`, float `args`), Linear/Constant interpolation only (no Bezier/tangent curves), monotonic time clamping/re-sorting, duration auto-expansion (never shrinking below `maxKeyTime()`), 100-entry coalesced Undo/Redo with save-baseline dirty tracking, and native `.anim.asset` persistence.
   - `AnimationClipEditorController` (`engine/src/runtime/function/editor/animation_clip_editor_controller.{h,cpp}`): owns selection, snap toggle + configurable FPS (`[1, 240]`, default `30`), coalesced horizontal drag sessions that dynamically track re-sorted key indices across ticks (commit pushes 1 Undo entry; cancel restores exact pre-drag clip and duration with 0 entries), live runtime push (`injectClipData` + `seekRuler` + `invalidateClipAnatomy` + `resampleBoundSkeleton`), and timeline/inspector projection.
   - `AnimationPlayer::injectClipData()` now also refreshes `m_current_clip` and `m_clip_length` when the active standalone clip name maps to the injected GUID.
   - `buildClipAnatomy()` contract remains untouched (ignores `method_keys` and never consults `Skeleton`).

4. **Interactive `AnimationWindowPanel` & Dedicated Slint Bridge TU**:
   - Extended `animation_window_panel.slint` (forwarded to both docked `editor_window.slint` and floated `floating_panel_window.slint` / `DockFloatingWindowHost`) with an authoring toolbar (Undo/Redo/Save/Snap/FPS/`+ Key`/`+ Event`/`Delete`), read-only glTF banner with one-click Duplicate button, dedicated `Events` method-track lane with distinct chips, interactive clickable/draggable keyframe diamonds (with lane background `TouchArea` preserved for playhead scrubbing), and selected keyframe/event inspector bar (Euler/Quat toggle without mutating stored quaternion; Linear/Constant toggle; method name + CSV args with 4-arg runtime cap hint). Keyboard shortcuts (`Ctrl+Z`, `Ctrl+Y`/`Ctrl+Shift+Z`, `Ctrl+S`, `Delete`/`Backspace`, `Escape`) are handled in C++ via `SlintSystem::handleAnimationWindowShortcut(SDL_Event, bool from_floating)` — gated by a timeline-scoped `FocusScope` (excluding the bone search and inspector text fields), active Animation dock tab (or floating Animation panel), and modifier guards — rather than `FocusScope::key-pressed`.
   - Isolated all Slint bridge wiring in `engine/src/runtime/function/slint/slint_animation_window_panel.cpp` (`SKIP_PRECOMPILE_HEADERS ON`, `/Zm400;/bigobj` on MSVC), keeping `slint_system.cpp` lean.

## Consequences

- Artists and engineers can author TRS keyframes and Method Events directly in `AnimationWindowPanel` with coalesced Undo/Redo, snap, live viewport feedback, and clean round-trip `.anim.asset` persistence.
- Imported glTF clips are protected from destructive in-place edits and re-import data loss while offering a zero-friction one-click Duplicate workflow with no coordinate-space double conversion.
- Core document/controller logic is headlessly verified by `animation_clip_editor_test` with zero Vulkan, SDL, or Slint dependencies.
- Scope remains intentionally limited to `Linear` (linear/slerp) and `Constant` interpolation without Bezier/tangent curves.
