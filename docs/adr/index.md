---
title: Architecture decision records
---

# Architecture decision records

One row per decision record in this folder. The number is the filename prefix. The title is that file's heading. This page is the index, not a record.

**0030** names two records. **0057** names two records. Both files are listed.

| Number | Title |
|--------|-------|
| [0001](0001-inspector-authoritative-quaternion.md) | Inspector rotation is Quaternion-authoritative with a fixed Euler view |
| [0002](0002-inspector-multi-edit-absolute-delta.md) | Inspector multi-select Transform uses Absolute/Delta with Rotation-delta-only |
| [0003](0003-dual-track-object-and-ecs.md) | Dual-track Object identity layer and ECS data layer |
| [0004](0004-classdb-clang-export-and-call-paths.md) | ClassDB is Clang-exported with PtrCall primary and Variant secondary |
| [0005](0005-reflection-kernel-mvp-scope.md) | Reflection kernel is the first reflection milestone |
| [0006](0006-editor-history-document-command-model.md) | Editor History is document-scoped command undo |
| [0007](0007-editor-history-mvp-scope.md) | Editor History MVP covers transform, spawn, and soft-delete |
| [0008](0008-history-panel-and-global-history.md) | History Panel uses dual stacks; Global History ships empty |
| [0009](0009-project-manager-open-via-relaunch.md) | Project Manager opens Projects by spawning engine_editor |
| [0010](0010-debug-may-skip-project-manager.md) | Debug engine_editor may omit --project-root via BLUNDER_PROJECT_ROOT |
| [0011](0011-csharp-behaviour-scripting.md) | C# Behaviours are the gameplay scripting model |
| [0012](0012-pull-asset-pipeline.md) | Pull Asset Pipeline with three-tier content |
| [0013](0013-collada-intermediate.md) | COLLADA as mesh Intermediate (not glTF) |
| [0014](0014-play-mode-separate-player-process.md) | Play Mode runs in a separate Player process |
| [0015](0015-gameplay-input-nativeabi-actions.md) | Gameplay Input reaches C# through NativeAbi Actions |
| [0016](0016-inspector-behaviour-declaration-authoritative.md) | Inspector Behaviour UX is declaration-authoritative with a build-time type catalog |
| [0017](0017-object-message-communication.md) | Directed Object Messages for cross-Object gameplay communication |
| [0018](0018-camera-preview-secondary-offscreen.md) | Camera Preview uses a dedicated secondary offscreen and second Slint image |
| [0019](0019-gltf-intermediate.md) | glTF as mesh Intermediate (supersedes COLLADA) |
| [0020](0020-animation-player-two-slot-blend.md) | AnimationPlayer Phase 2 uses a unified two-slot blend model |
| [0021](0021-companion-animation-gltf-import.md) | Companion Animation glTF Import (no AnimationLibrary) |
| [0022](0022-mesh-preview-render-offscreen.md) | Mesh Preview Render uses a dedicated offscreen (not Camera Preview / main viewport) |
| [0023](0023-animation-sync-group.md) | Phase 3 SYNC uses a runtime Sync Group with per-member Fire |
| [0024](0024-scene-thumbnail-render-offscreen.md) | Scene thumbnails use a dedicated Scene Thumbnail Render offscreen |
| [0025](0025-animation-tree-phase-4.md) | AnimationTree for DogWalk animation Phase 4 |
| [0026](0026-animation-phase-5.md) | DogWalk animation Phase 5: modifiers, method tracks, BlendSpace2D, Tree Asset |
| [0027](0027-animation-phase-6.md) | DogWalk animation Phase 6: product SkeletonModifiers (PaperMouth, Attach, LookAt) |
| [0028](0028-physics-kernel-fixedpoint-lockstep.md) | Physics Kernel: self-built Q32.32 lockstep core |
| [0029](0029-detection-action-and-editor-mesh-hot-reload.md) | Detection Action + Editor Mesh Hot Reload |
| [0030](0030-animation-tree-canvas-phase-7.md) | DogWalk animation Phase 7: AnimationTree Canvas + conditional StateMachine transitions |
| [0030](0030-remove-child-scenes.md) | Remove Child Scene composition |
| [0031](0031-animation-clip-independent-of-mesh.md) | AnimationClip independent of Mesh (Import & graph) |
| [0032](0032-animation-pipeline-evaluator.md) | Animation Pipeline as first-class evaluator |
| [0033](0033-inspector-add-menu.md) | Inspector Add… is an authorship picker, not Add Component |
| [0034](0034-skeleton-hydration-on-add.md) | Add… hydrates Skeleton from the entity’s skinned mesh glTF |
| [0035](0035-first-party-seams-beside-privileged-core.md) | First-party seams beside a privileged core |
| [0036](0036-clip-binding-authorship.md) | Clip Binding authorship: asset assign + logical name, not pasted GUID |
| [0037](0037-content-browser-global-history.md) | Content Browser filesystem mutations use Global History |
| [0038](0038-delete-scene-detach-global-command.md) | Scene detach on Asset/Folder delete rides the Global Command |
| [0039](0039-modern-dark-editor-theme.md) | Modern dark Editor Theme with Godot icons and Godot Inspector value cells |
| [0040](0040-console-play-log-on-control-channel.md) | Play log forwarding rides the Play control channel |
| [0041](0041-authorship-contract.md) | Authorship contract sits above Editor Commands |
| [0042](0042-icon-first-chrome-labels.md) | Icon-first chrome labels |
| [0043](0043-host-observation.md) | Host observation sits beside Authorship; Headless is no window |
| [0044](0044-machine-adapters.md) | Machine adapters live in Headless engine_editor; CLI and MCP share one verb set |
| [0045](0045-code-first-play-on-animation-tree.md) | Code-first clip play stays on AnimationTree |
| [0046](0046-editor-session-restore.md) | Editor Session restore is Project-local cache, not Save |
| [0047](0047-play-reload.md) | Play Reload reinstantiates the captured On-disk Play entry |
| [0048](0048-play-authorship-patch.md) | Play authorship patch applies sealed Live Commands by entity name |
| [0049](0049-standalone-play-preview-and-patch.md) | Product Play is Standalone plus preview and patch, not PIE |
| [0050](0050-default-change-path.md) | Default change path grafts document-driven QC onto OpenSpec |
| [0051](0051-docs-github-pages.md) | Docs site is GitHub Pages with Jekyll over a same-shape tree |
| [0052](0052-startup-cover-same-window.md) | Startup cover lives on the Editor Session window |
| [0053](0053-object-active-not-scene-visibility.md) | Object Active is GameObject active, not Scene Visibility |
| [0054](0054-slang-shader-resource-layout.md) | Slang extracts Shader resource layout |
| [0055](0055-engine-gpu-cache-user-level.md) | Engine GPU cache is user-level, not Project `.blunder/` |
| [0056](0056-bindless-texture-table.md) | Bindless texture table is device-wide color textures, not shadow |
| [0057](0057-scene-collision-bridge.md) | Scene collision bridge: Unique colliders, static trimesh, queries, CCT |
| [0057](0057-task-job-system.md) | Task Job System, not fibers |
| [0058](0058-async-texture-loader.md) | Async Texture Loader, not a second AssetManager |
| [0059](0059-secondary-command-buffers.md) | Secondary command buffers, owner-thread first |
| [0060](0060-vulkan-timeline-semaphores.md) | Vulkan timeline semaphore is the CPU–GPU wait primitive |
| [0061](0061-frame-graph-cpu-setup.md) | CPU Frame graph Setup before Execute |
| [0062](0062-deferred-render-path.md) | Deferred Render Path is a hardcoded viewport opt-in sibling |
| [0063](0063-frame-graph-resolve.md) | Frame graph resolve attaches External RHI at Setup |
| [0064](0064-frame-graph-allocate.md) | Frame graph allocate is its own phase |
| [0065](0065-frame-graph-barrier-plan.md) | Frame graph barrier plan is its own CPU phase |
| [0066](0066-frame-graph-gpu-execute.md) | Frame graph GPU Execute records barriers onto a recorder |
| [0067](0067-frame-graph-viewport-wire.md) | Viewport Scene records through Frame graph execute |
| [0068](0068-frame-graph-viewport-overlays.md) | Viewport overlays record through Frame graph execute |
| [0069](0069-frame-graph-deferred-split.md) | Editor Deferred is a G-buffer Pass then a Lighting Pass |
| [0070](0070-gpu-driven-rendering.md) | GPU-driven rendering is the default for static opaque geometry |
| [0071](0071-se-world-flatten.md) | SE-world flatten is a baked flat Scene Asset |
| [0072](0072-async-scene-mesh-streaming.md) | Unique Mesh Assets stream; entities do not |
| [0073](0073-editor-open-progress-overlay.md) | Editor open progress is a Shell modal, not a second splash |
| [0074](0074-image-based-variable-rate-shading.md) | Image-based VRS hangs off clustered-deferred lighting |
| [0075](0075-frame-timing-hud-and-tracy.md) | Frame timing HUD and dock; Tracy is dual-write only |
| [0076](0076-editor-and-dogwalk-ui-naming.md) | Editor and DogWalk UI names use BEM |
| [0077](0077-frame-graph-completion.md) | Frame graph completion across the main render pipeline |
| [0078](0078-ecs-dod-component-pool-and-generational-entity-id.md) | Sparse-set ComponentPool<T> and 32-bit generational EntityId |
| [0079](0079-ecs-dod-flat-transform-hierarchy-soa.md) | Flat Transform Hierarchy SoA and depth-sorted SIMD propagation |
| [0080](0080-frame-graph-async-compute-timeline-qfot.md) | Frame graph Slice 3: Async Compute, dual per-queue Timeline Semaphores, and QFOT |
| [0081](0081-ecs-dod-render-soa-draw-picking-tables.md) | Render-side SoA draw and picking tables with incremental PickInstanceBuffer patching |
| [0082](0082-frame-graph-parallel-recording-worker-pools.md) | Frame graph Slice 4: Per-worker command pools and parallel wave pass recording |
| [0083](0083-ecs-dod-jobified-hot-systems.md) | Jobified ECS/DOD hot systems with scoped parallel-for barrier |
| [0084](0084-frame-graph-asset-registry-hot-reload.md) | Frame graph Slice 5a: .rendergraph asset format, node registry, custom passes, and atomic hot reload |
| [0085](0085-frame-graph-node-editor-live-inspector.md) | Frame graph Slice 5b: Interactive Render Graph Node Editor and Live Inspector |
| [0086](0086-animation-visual-editor-slice-1.md) | Animation Visual Editor Slice 1: StateMachine Crossfade, Document CRUD/Undo, and Live Snapshot |
| [0087](0087-animation-visual-editor-slice-2.md) | Animation Visual Editor Slice 2: 2D Visual Canvas, Dual-Track Inspector, and Live Runtime Binding |
| [0088](0088-animation-visual-editor-slice-3.md) | Animation Visual Editor Slice 3: TRS & Method Event Timeline Editing, Undo/Redo, and Read-Only glTF Duplicate Protection |
| [0089](0089-dogwalk-rendering-architecture-evolution-roadmap.md) | DogWalk rendering architecture evolution roadmap (M1–M5) |
