# ADR 0082: Frame graph Slice 4: Per-worker command pools and parallel wave pass recording

- **Status:** accepted
- **Date:** 2026-12-26
- **Related:** [ADR 0057](0057-task-job-system.md), [ADR 0059](0059-secondary-command-buffers.md), [ADR 0060](0060-vulkan-timeline-semaphores.md), [ADR 0077](0077-frame-graph-completion.md), [ADR 0080](0080-frame-graph-async-compute-timeline-qfot.md)

*(ADR 0081 is intentionally reserved for ECS DOD Slice 4.)*

## Context

Frame Graph Slice 3 ([ADR 0080](0080-frame-graph-async-compute-timeline-qfot.md)) introduced dedicated Async Compute scheduling, dual per-queue Timeline Semaphores, and Queue Family Ownership Transfer (QFOT) Release/Acquire barriers. Command recording itself remained single-threaded on one primary command buffer per submission.

[ADR 0077](0077-frame-graph-completion.md) Decision 5 originally envisioned secondary command buffers for parallel recording. Auditing Blunder's actual render passes shows two Vulkan spec constraints that make secondary command buffers unsuitable for *inter-pass* parallelism:
- Existing pass callbacks open and close their own `VkRenderPass` (`VUID-vkCmdBeginRenderPass-bufferlevel`), issue Compute dispatches/copies, and call `vkCmdExecuteCommands` via `SecondaryCommandBufferPool` ([ADR 0059](0059-secondary-command-buffers.md)) for *intra-pass* draw-list recording (`VUID-vkCmdExecuteCommands-bufferlevel`).
- Independent passes within a wave (for example `shadow` vs `gbuffer`, or `ssao_generate` vs `ssao_snapshot`) do not share attachments, render passes, or framebuffers, so `VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT` cannot group them.

## Decisions

1. **Per-worker Primary `VkCommandBuffer`s in a single `vkQueueSubmit` (refines ADR 0077 Decision 5):**
   - Inter-pass parallelism records independent passes in the same wave into disjoint primary command buffers, then submits `[CB_barriers(W), CB(P_0), CB(P_1), ..., CB(P_{M-1})]` in deterministic wave/pass order in one `vkQueueSubmit` (future-compatible with `vkQueueSubmit2`) per `FrameGraphSubmission`.
   - `SecondaryCommandBufferPool` remains the mechanism for *intra-pass* draw-list parallelism inside a single `VkRenderPass`.

2. **Lock-free TLS worker-slot identification & isolated priority batch waits on `JobSystem`:**
   - `JobSystem::workerSlotCount()` returns `dedicatedWorkerCount() + 1` (slot `0` = owner thread including wait-help inside `wait()`; slots `1..N` = dedicated worker threads).
   - `JobSystem::currentWorkerSlot()` uses a `thread_local` `{const JobSystem* system, uint32_t slot}` binding with RAII save/restore, providing O(1) lock-free slot lookup with multi-instance test isolation.
   - `JobSystem::submitPriority(fn, data, counter)` / `wait(counter)` place frame-graph wave jobs into a high-priority lane tracked by a per-batch `JobCounter` so `executeAndSubmit()` never drains or stalls on unrelated background `MeshLoader` / `TextureLoader` streaming jobs.
   - `JobSystem::isOwnerThread()` allows Release builds to detect non-owner / nested `executeAndSubmit()` calls and fall back cleanly to single-threaded recording.

3. **Per-worker × per-FIF `VulkanWorkerCommandPool` with timeline-synchronized reset:**
   - `VulkanWorkerCommandPool` owns cache-line-isolated (`alignas(64)`) `VkCommandPool`s per `(frame_slot, worker_slot)` for Graphics, and for Compute when `VulkanContext::hasDedicatedComputeQueue()` is true.
   - Pools use `VK_COMMAND_POOL_CREATE_TRANSIENT_BIT` (collective reset via `vkResetCommandPool` at frame boundary, zero mutex contention during `acquirePrimary`).
   - `VulkanFrameGraphExecutor` updates per-FIF-slot `last_graphics_timeline` and `last_compute_timeline` **immediately after each `queueSubmitTimeline()` inside the submission loop** (not just at function exit), and uses a `PartialSubmitGuard` that calls `vkDeviceWaitIdle` on early error exit if any submission was left un-signaled, ensuring `beginFrame(frame_slot)` never resets an in-flight command pool even on partial submission failure.

4. **Device-free wave scheduling in `frame_graph/`:**
   - `frame_graph/` remains strictly device-free (`#error` guard against `<vulkan/vulkan.h>` preserved).
   - Added `FrameGraphCompileOptions::enable_parallel_waves` (defaults to `false` for Slice 1–3 compatibility), `FrameGraphWave`, `FrameGraphSubmission::waves`, `GraphBuilder::setAllowParallelRecord()`, `FrameGraph::waveHasPreBarriers()`, `emitWaveBarriers()`, `emitSubmissionReleaseBarriers()`, and `executePass()`.
   - When `enable_parallel_waves == true`, intra-submission scheduling runs wave-first Kahn BFS (level-by-level min-heap) and enforces wave-safe transient pool aliasing (`slot.last_global_wave < res.first_global_wave`).
   - When `enable_parallel_waves == false`, Slice 3 topological ordering and aliasing are preserved verbatim and post-aliasing wave grouping splits waves on hazard and aliasing edges.
   - Post-culling intra-queue `Read -> Read` edges serialize readers with differing usages (e.g. `Sampled` vs `TransferSrc`, `Storage` vs `IndirectArgs`) while keeping same-usage readers parallel.
   - Barriers are indexed per `live_pos` (`m_pass_barrier_range`) so wave-prelude barrier emission runs in O(barriers in wave).

5. **Single-CB fast path & safe fallbacks:**
   - Serial submissions, waves with `<= 1` pass, `JobSystem == nullptr`, `dedicatedWorkerCount() == 0`, worker-slot mismatch, or `BLUNDER_DISABLE_PARALLEL_RECORDING=1` execute on the single-CB fast path on slot `0`.
   - `owner_cmd` is always flushed (`vkEndCommandBuffer`) strictly before `JobSystem::submit()` so the owner thread can safely wait-help on slot `0` inside `wait()`.

6. **Main pipeline thread-safety hardening:**
   - Hoisted `SdfgiCascadePass::syncSceneGeometry()` out of `on_sdfgi_update` and `DeferredRenderPath::syncWorldLut()` (world 3D LUT reload / `vkDeviceWaitIdle`) out of `uploadLightingUniforms()` onto the owner thread before `executeAndSubmit()`.
   - Serialized `viewport.depth_post` (in both Deferred and Forward modes) and `viewport.lighting` via `setAllowParallelRecord(..., false)` in `MainRenderGraphBuilder` so shared `GpuDrivenRenderer` Hi-Z / `MeshShadowSystem` page-mark / lighting descriptor cache mutations never overlap concurrent passes.
   - Made `OffscreenRenderTarget::BufferSlot::color_layout` and `depth_layout` `std::atomic<VkImageLayout>` to eliminate layout-tracking data races across parallel passes.
   - Guarded `BindlessTextureTable::acquire()` / `release()` / `setFallback()` with a mutex to prevent future parallel-wave races on `m_indices`. (Note: `PhysicsFrameTrace::current()` writes distinct adjacent `double` fields from `on_shadow` and `on_gbuffer` — no data race, minor false sharing only.)
   - Partitioned `SecondaryCommandBufferPool` internally into one `VkCommandPool` per `(SecondaryPass, frame_index)` (`28` pools) while preserving all public APIs.
   - Made `GpuTimestampQueries::m_written_mask` `std::atomic<uint32_t>`.
   - Guarded parallel wave compilation and recording off (`run_parallel = parallel_enabled && !tracy_vk_active`) for frames where `frameTracyVk() != nullptr` under `TRACY_ENABLE`.
   - Guarded `recordPassJob()` with a `CmdEndGuard` so `vkEndCommandBuffer()` still runs if a pass throws, and preserved `beginSubmission()` / `endSubmission()` recorder callbacks on the parallel-wave path.

## Considered Options

- **Secondary CBs + `vkCmdExecuteCommands` + Dynamic Rendering migration:** Rejected due to Vulkan spec restrictions against opening render passes or nesting `vkCmdExecuteCommands` inside secondary CBs, and because migrating all existing render passes off `VkRenderPass`/`VkFramebuffer` is far outside Slice 4 scope.
- **Mutex-guarded shared `VkCommandPool`:** Rejected because it violates zero-contention recording and serializes Vulkan command recording.
- **Post-aliasing wave splitting only:** Rejected as the primary parallel mode because identical-size scratch transients in independent passes would alias and serialize the wave; retained as the backward-compatible default (`enable_parallel_waves = false`).
- **One `vkQueueSubmit` per wave:** Rejected due to extra submission overhead; submitting `[CB_barriers(W), CB(P_0)..CB(P_{M-1})]` in a single `vkQueueSubmit` gives exact ordering with zero extra submit calls.

## Consequences

- Pure CPU tests (`frame_graph_parallel_waves_test`, `job_system_test`, `main_render_graph_builder_test`) verify wave splitting, hazard/aliasing safety, barrier slicing, and TLS worker-slot uniqueness without a GPU.
- Real Vulkan GPU tests (`vulkan_frame_graph_parallel_test`) verify multi-worker parallel recording, GPU compute/transfer readback correctness, AsyncCompute + Graphics parallel waves with QFOT, fallback parity, FIF=2 overlapping pool-reset safety for **both** Graphics and AsyncCompute timelines, and wave-safe GPU transient pool aliasing with readback under `VK_LAYER_VALIDATE_SYNC=1`.
- In `MainRenderGraphBuilder` with Deferred + AsyncCompute + parallel waves enabled:
  - Submission 0 (`AsyncCompute`) Wave 0 records `{viewport.sdfgi_update, viewport.froxel_fill, viewport.volumetric_fog_compute}` 3-way in parallel.
  - Submission 1 (`Graphics`) records `{viewport.shadow, viewport.gbuffer}` 2-way in parallel.
  - Post-lighting records `{viewport.overlay_lines, viewport.overlay_aa_snapshot}` and `{viewport.ssao_generate, viewport.ssao_snapshot}` 2-way in parallel.
