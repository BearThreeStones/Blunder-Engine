# Frame graph Slice 3: Async Compute, dual per-queue Timeline Semaphores, and QFOT

Building on [ADR 0060](0060-vulkan-timeline-semaphores.md) (Timeline Semaphores) and [ADR 0077](0077-frame-graph-completion.md) (Frame Graph Completion), Slice 3 introduces multi-queue scheduling inside the device-free FrameGraph core, queue-family ownership transfers (QFOT), a Vulkan dedicated Async Compute backend with transparent Graphics fallback, and initial Async Compute migration of four compute-heavy passes.

**Status:** accepted

## Decisions

1. **Device-free multi-queue scheduling in `frame_graph/`.**
   `engine/src/runtime/function/render/frame_graph/` remains strictly free of `vulkan.h`.
   `FrameGraph::compile(const FrameGraphCompileOptions&)` gains `dedicated_async_compute` (default `false` for backward compatibility).
   When enabled, dead-pass culling and cycle detection run first using only true data dependencies (`RAW`, `WAR`, `WAW`), followed by inserting cross-queue reader-to-reader edges only between live passes accessing `EXCLUSIVE` resources, or accessing `CONCURRENT` resources with different derived image layouts (preventing dead `AsyncCompute` reader resurrection, preserving overlap for same-layout reads on `CONCURRENT` resources, and ensuring layout transitions cannot race another queue's read).
   Deterministic wave-based batch partitioning then runs across `AsyncCompute` and `Graphics` (scheduling `AsyncCompute` before `Graphics` within each wave so drivers kick async work early). Passes whose dependencies include a cross-queue predecessor from the current wave are deferred to the next wave rather than merged into the current wave's other-queue submission, preserving Wave 0 overlap.

2. **Per-queue monotonic Timeline sync points and per-stage transitive wait pruning.**
   Each `FrameGraphSubmission` carries a 1-based per-source-queue relative `signal_value` assigned in strictly ascending submission order after all cross-queue edges and barriers are collected, and a list of `FrameGraphSemaphoreWait` entries (`timeline_value`, `source_queue`, `dst_stages`).
   `planBarriers()` merges required cross-queue waits per submission and tracks the maximum waited timeline value per individual `FrameGraphStage` bit (`last_waited_by_stage`), pruning a wait only when every requested stage bit has already waited on `>= max_val`.

3. **Paired QFOT Release / Acquire barriers, `concurrent_queues` imports, and Compute-queue stage sanitization.**
   `FrameGraphBarrier` adds `qfot` (`None`, `Release`, `Acquire`), `src_queue`, and `dst_queue`.
   `FrameGraphStage` adds `k_bottom_of_pipe`.
   `GraphBuilder::importExternal()` accepts `bool concurrent_queues = false` for `VK_SHARING_MODE_CONCURRENT` resources: cross-queue edges still emit timeline semaphore waits/signals and memory barriers, but use `VK_QUEUE_FAMILY_IGNORED` without QFOT ownership transfer.
   Cross-queue transitions on `EXCLUSIVE` resources are never elided (even `Read -> Read`) and emit paired Release (attached to the producer submission's `release_barriers`, `dst = BottomOfPipe / None`) and Acquire (emitted before the consumer pass, `src = dst_stage / None` so the Acquire layout transition executes after the cross-queue timeline semaphore wait at `dst_stage`) barriers with identical `oldLayout` / `newLayout`.
   All pipeline stages emitted on `AsyncCompute` (including caller-supplied `async_compute_external_wait_stage`) are masked to `TopOfPipe | ComputeShader | Transfer | BottomOfPipe`.

4. **Queue-safe Transient Pool aliasing.**
   When `dedicated_async_compute` is enabled, two transient resources may alias the same pool slot only when `slot.last_use < res.lifetime.first` and both occupy the same single hardware queue, preventing concurrent cross-queue memory reuse while preserving same-queue Graphics aliasing.

5. **Dual per-queue Vulkan Timeline Semaphores (`VulkanSync`).**
   A single timeline semaphore signaled concurrently by two independent queues can produce out-of-order signals and premature waiter wake-ups.
   `VulkanSync` therefore maintains `m_timeline` for Graphics and `m_compute_timeline` for dedicated Async Compute, each with strictly monotonic values.
   `waitSlot()` and `slotReached()` wait on both semaphores for that FIF slot before host readback, zero-copy Slint present, or transient-pool reuse.

6. **Dedicated Compute queue detection and transparent Graphics fallback.**
   `VulkanContext` prefers a queue family with `VK_QUEUE_COMPUTE_BIT && !VK_QUEUE_GRAPHICS_BIT`.
   When unavailable, or disabled via `VulkanContextCreateInfo::disable_async_compute` or `BLUNDER_DISABLE_ASYNC_COMPUTE=1`, `hasDedicatedComputeQueue()` returns `false`, `compile()` folds all passes into a single Graphics submission with zero QFOT barriers, and `VulkanFrameGraphExecutor` submits exclusively to the Graphics queue.

7. **Initial four Async Compute passes.**
   - `viewport.froxel_fill` (Deferred) — Wave 0 overlap with `cull`/`shadow`/`gbuffer`/`depth_post` (which sit in a wait-free Wave 0 Graphics submission while `lighting` is deferred to Wave 1); imports `froxel.counts` alongside `froxel.grid` with `concurrent_queues = true` backed by `VK_SHARING_MODE_CONCURRENT`; splits `uploadFroxelUniforms()` (Wave 0 Compute) from `uploadLightingUniforms()` (Wave 1 Graphics, after `on_cull` and `on_shadow`); `m_clustered_light_buffers` also uses `VK_SHARING_MODE_CONCURRENT`. Compute-queue timestamp profiling (`computeTimestampValidBits()`) is deferred to a follow-up slice.
   - `viewport.vrs_sobel` (Deferred, when VRS enabled) — imports `vrs.rate_prev` and `vrs.rate_curr` with `concurrent_queues = true` backed by `VK_SHARING_MODE_CONCURRENT` when a dedicated compute queue differs from Graphics (else `EXCLUSIVE`); removes Graphics-only `FRAGMENT_SHADING_RATE_ATTACHMENT` barriers from Compute recording; splits `writeVrsSobelDescriptors()` and `writeVrsMaskDescriptors()` so `vrs_rate_mask` never mutates `vrs_sobel`'s in-flight descriptor set; hands `vrs.rate_curr` back to Graphics in `FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR` before frame end via timeline semaphore sync and layout barrier (no QFOT needed on cross-frame slot reuse or after `clearRateImages()`).
   - `viewport.sdfgi_update` — Wave 0 overlap; strips `FRAGMENT_SHADER` stages on Compute; creates persistent cross-frame 3D volumes (`m_cascades`, `m_radiance_cascades`, `m_probe_cascades`) and `m_probe_ubo` (`sdfgi.sync`, imported with `concurrent_queues = true`) with `VK_SHARING_MODE_CONCURRENT`; waits on the previous frame's Graphics timeline externally (`m_prev_frame_graphics_timeline`) to avoid FIF=2 races on non-double-buffered volumes. Note: because `m_prev_frame_graphics_timeline` is signaled at the end of Frame `N-1`'s Graphics tail, it couples Wave 0 Async Compute start to Frame `N-1`'s `graphics_epilogue` (including `CameraPreview` when active); signaling a pre-epilogue timeline value can tighten overlap in a follow-up slice if needed.
   - `viewport.volumetric_fog_compute` / `viewport.volumetric_fog` — splits compute (`density`, `scatter`, `integrate`) from Graphics composite; Wave 0 overlap; creates `m_integrated` with `VK_SHARING_MODE_CONCURRENT` when a dedicated compute queue differs from Graphics (else `EXCLUSIVE`, while compute-only `m_density` and `m_scatter` remain `EXCLUSIVE`) and imports `volumetric_fog.integrated` with `concurrent_queues = true` so cross-frame reuse emits no QFOT; `m_uniform_buffer` uses `VK_SHARING_MODE_CONCURRENT`.

8. **Per-FIF multi-queue executor (`VulkanFrameGraphExecutor`) and dual-timeline pool retirement.**
   Owns per-FIF Graphics and (when dedicated) Compute command pools, records each `FrameGraphSubmission` into its own primary command buffer, rejects mismatched `compile({true})` graphs on fallback devices, sanitizes `async_compute_external_wait_stage` to compute-legal stages, maps relative sync points to real Vulkan timeline values, waits on any unwaited Compute tail in the last Graphics submission, and records Graphics prologue/epilogue (timestamps, overlay sync, Camera Preview, Tracy collection) on the Graphics queue only.
   `VulkanTransientPool` tracks both Graphics and Compute submitted/completed timeline values before destroying retired transient resources, ensuring trailing Compute submissions are covered.

## Considered Options

- **Single shared timeline semaphore across both queues** — rejected. Concurrent out-of-order queue submissions violate strict per-semaphore monotonicity assumptions.
- **Keep `sdfgi_update` and `volumetric_fog_compute` on Graphics** — rejected. Both are pure compute workloads independent of the current frame's G-buffer and depth buffer.
- **Double-buffer all 12 SDFGI 3D volumes** — rejected for Slice 3 to avoid doubling persistent 3D VRAM footprint; an external wait on the previous frame's Graphics timeline prevents FIF=2 races while still overlapping with `cull`, `shadow`, `gbuffer`, and `depth_post`.

## Consequences

- Pure CPU tests verify wave batching, transitive wait pruning, QFOT pairing, Compute stage sanitization, cross-queue reader serialization, transient aliasing safety, fallback folding, and deterministic DOT/JSON exports without a GPU.
- Headless Vulkan tests verify both Dedicated Async Compute and Forced Graphics Fallback paths with zero Vulkan Validation and Synchronization Validation errors.
- Existing `sdfgi_cascade_test` thresholds are untouched.
