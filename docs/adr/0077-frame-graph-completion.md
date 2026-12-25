# Frame graph completion across the main render pipeline

The existing Frame graph slices ([ADR 0061](0061-frame-graph-cpu-setup.md)–[ADR 0069](0069-frame-graph-deferred-split.md)) established CPU Setup, External resolve, per-resource allocate, barrier planning, GPU Execute, and partial editor viewport wiring. However, shadow, G-buffer, lighting, volumetric fog, SSAO, DoF, SDFGI, overlays, post-processing, and copy/present still mix callback-local resources, hand-managed barriers, and the ADR 0068 handshake hack. We decided to complete the Frame graph as the single scheduling, transient aliasing, synchronization, and authoring backbone across the entire main render pipeline in six incremental slices.

This decision builds on the Task Job System ([ADR 0057](0057-task-job-system.md)), Secondary Command Buffers ([ADR 0059](0059-secondary-command-buffers.md)), Vulkan Timeline Semaphores ([ADR 0060](0060-vulkan-timeline-semaphores.md)), GPU-driven rendering ([ADR 0070](0070-gpu-driven-rendering.md)), and Image-based VRS ([ADR 0074](0074-image-based-variable-rate-shading.md)).

**Status:** accepted

## Locked Decisions

1. **Full main-pipeline scope.** Completion covers the whole main render pipeline — shadow, G-buffer, lighting, volumetric fog, SSAO, DoF, SDFGI, overlays, post-processing, and copy/present — rather than stopping at the editor viewport wrapper.
2. **Unified Editor + Player graph builder.** One shared graph builder serves both Editor and Player, parameterized by host and surface capabilities instead of maintaining divergent rendering paths.
3. **Deterministic Transient Pool.** Live transient resources with identical normalized `(shape, desc)` and strictly non-overlapping live-pass intervals (`last_X < first_Y || last_Y < first_X`) share pool slots. Reused slots emit explicit aliasing barriers (`aliasing = true`, `from.undefined = true` carrying the previous occupant's final stage and write access).
4. **Async Compute with Timeline Semaphores and QFOT.** Passes declare `FrameGraphQueueKind` (`Graphics` or `AsyncCompute`). Cross-queue transitions synchronize with Vulkan Timeline Semaphores and queue-family ownership transfers (QFOT). When no dedicated compute queue exists, `AsyncCompute` passes degrade transparently to the graphics queue.
5. **Per-worker `VkCommandPool` and parallel Pass recording.** Independent passes record into Secondary Command Buffers via the Task Job System using per-worker `VkCommandPool` instances ([ADR 0057](0057-task-job-system.md), [ADR 0059](0059-secondary-command-buffers.md)).
6. **Full graph split and removal of the ADR 0068 handshake hack.** Nested sub-passes and the `Sampled -> ColorAttachment -> Sampled` overlay handshake hack from [ADR 0068](0068-frame-graph-viewport-overlays.md) are replaced by explicit resources and real pass boundaries.
7. **Device-free core boundary.** `engine/src/runtime/function/render/frame_graph/` must never include `vulkan.h` or depend on Vulkan types. Barrier layout/access/stage derivation and snapshot export remain pure CPU and unit-testable without a GPU device.
8. **`FrameGraph::reset()` capacity reuse without cross-frame DAG caching.** Each frame clears and rebuilds the graph while preserving vector capacities (no `shrink_to_fit()` and no per-pass nested access vectors). Cross-frame DAG caching is rejected to avoid stale-cache complexity under dynamic pass toggles.
9. **`.rendergraph` asset, custom passes, and dual-mode node editor.** Future authoring uses a `.rendergraph` asset format with `CustomComputePass` and `CustomFullscreenPass` extension points and a dual-mode node editor.
10. **Six incremental slices.**
    - Slice 1: Core enum/desc expansion, pure CPU sync derivation, `reset()` capacity reuse, deterministic Transient Pool slot planning and device-free `FrameGraphTransientPool`, aliasing barriers, DOT/JSON snapshots, and this ADR.
    - Slice 2: Vulkan Transient Pool backing allocation and real barrier/layout execution in `vulkan_backend`.
    - Slice 3: Full main-pipeline split, unified Editor + Player graph builder, and removal of the ADR 0068 handshake hack.
    - Slice 4: Async Compute scheduling, Timeline Semaphore synchronization, QFOT, and automatic graphics-queue fallback.
    - Slice 5: Per-worker `VkCommandPool` and parallel Secondary Command Buffer pass recording.
    - Slice 6: `.rendergraph` asset, `CustomComputePass` / `CustomFullscreenPass`, and dual-mode node editor.
11. **Deterministic compilation and snapshot export as CI gate.** Pass ordering, pool slot assignment, barrier ordering, and DOT/JSON exports are strictly deterministic (no unordered container or pointer-address ordering) and serve as CPU regression gates.
12. **Complete resource state machine and barrier derivation.** All eight `FrameGraphUsage` values (`Sampled`, `ColorAttachment`, `DepthAttachment`, `Storage`, `TransferSrc`, `TransferDst`, `IndirectArgs`, `ShadingRate`) map to exact image layouts, access masks, and pipeline stages, while keeping same-usage `Read -> Read` barrier elision and emitting slot aliasing barriers.
13. **Unified External and Transient resource modeling.** Swapchain targets, persistent history buffers/textures, and asset resources are imported as External resources alongside pooled Transient resources under one lifetime and barrier planner.
14. **Incremental migration with per-slice acceptance gates.** Each slice must keep existing contracts green (including retaining non-pooled `allocate(IFrameGraphAllocator&)` semantics alongside `allocate(FrameGraphTransientPool&)`) and pass pure CPU unit tests and visual checks before the next slice proceeds.

## Considered Options

- **Viewport-only completion** — rejected. Leaves shadow, post-processing, and Player paths outside the dependency and aliasing model.
- **Separate Editor and Player render graphs** — rejected. Duplicates pass wiring and creates parity drift between Editor viewport and standalone Player.
- **Cross-frame compiled DAG caching** — rejected. Dynamic pass toggles, resize events, and debug views would introduce fragile invalidation logic; per-frame `reset()` with retained capacities is simple and predictable.
- **Include Vulkan types in `frame_graph/` core** — rejected. Breaks pure CPU testing, leaks backend details into scheduling, and blocks future backend reuse.
- **Immediate pooling inside `allocate(IFrameGraphAllocator&)`** — rejected. Breaks the existing per-resource ownership contract from [ADR 0064](0064-frame-graph-allocate.md) and existing unit tests; `allocate(FrameGraphTransientPool&)` provides pooling cleanly without breaking callers.

## Consequences

- `frame_graph/` stays strictly pure CPU with compile-time guards rejecting `vulkan.h`.
- Existing callers (`render_system.cpp`, `allocate(IFrameGraphAllocator&)`) remain source- and behavior-compatible through Slice 1.
- `vulkan_frame_graph_recorder.cpp` covers all eight `FrameGraphUsage` values and `aliasing` barriers with `VK_IMAGE_LAYOUT_UNDEFINED` old layout and WAR-safe `srcAccessMask = 0` on read predecessors.
- Slices 2–6 can land independently against locked interfaces, deterministic DOT/JSON snapshots, and unit test gates.
