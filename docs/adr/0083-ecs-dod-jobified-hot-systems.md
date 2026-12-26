# Jobified ECS/DOD hot systems with scoped parallel-for barrier

Upgrade `JobSystem::parallelFor` to a zero-allocation, priority `ActiveParallelBatch` barrier and parallelize five pure-data hot loops built on the Slice 1–4 SoA tables (`TransformHierarchy`, `RenderDrawTable`, `PickInstanceBuffer`, `GpuDrivenRenderer`, and `applyCpuSkinning`) while preserving bit-for-bit determinism and ADR 0057 thread-safety rules.

## Decision

1. **Scoped priority `ActiveParallelBatch` in `JobSystem`**:
   - Add `parallelFor(begin, end, min_grain, function, job_data)`, `isOwnerThread()`, `canDispatchParallel(count, min_grain)`, and inline helper `parallelForRange(...)` (`engine/src/runtime/function/job/job_system.h` / `.cpp`), keeping the existing 4-argument `parallelFor` overload intact.
   - Replace `eastl::vector<RangeJob> m_range_jobs` with a stack-local `ActiveParallelBatch` published via `m_active_batch` under `m_mutex`, prioritized ahead of `m_queue` in `workerLoop()`.
   - `parallelFor` cancels unclaimed helper invitations in O(1) once chunks are exhausted and waits only for `batch.active_helpers == 0` on `m_batch_done_cv`. It never touches `m_queue` from the owner thread and never blocks on unrelated background `submit()` jobs (such as `MeshLoader` / `TextureLoader` I/O and decode).
   - Overflow-safe 64-bit chunk range math covers `[0, UINT32_MAX]`. Re-entrant nested calls, `nullptr`, uninitialized, 0-worker, non-owner-thread calls, and ranges below `2 * max(min_grain, 1)` fall back inline with zero lock or allocation overhead.
2. **Five jobified pure-data hot loops** (all with explicit `JobSystem*` injection and serial fallback):
   - **`TransformHierarchy::propagate()`** (`k_parallel_min_grain = 128`): parallelizes each CSR depth level `d` across disjoint `m_depth_sorted_slots[i]` (parent reads strictly satisfy `depths[parent] < d`), followed by an owner-thread post-level `on_world_changed` sweep in exact CSR order. `SceneInstance` exposes `setJobSystem()` / `clearJobSystemOverride()` / `resolveJobSystem()`.
   - **`RenderDrawTable` & `RenderSystem` & `scene_render_bridge`** (`k_parallel_min_grain = 128`): parallelizes `buildForwardOpaqueDraws()` (pre-sized output + `any_invalid` compaction), `buildSortedTransparentDraws()` (parallel `depth_sq` + deterministic sort tie-breaking on `index` + parallel packing), and `updatePosesBatch()` (owner-thread O(1) stamp deduplication with last-wins semantics + parallel pose/world-AABB patching + owner-thread GPU-driven change aggregation).
   - **`PickInstanceBuffer` & `OverlaySystem`**: splits `rebuild()` into owner-thread metadata/residency gather and parallel world-AABB / `PickInstanceGpu` packing (`k_rebuild_parallel_min_grain = 256`), and adds `patchEntityTransformsBatch()` for `syncIncremental()` (`k_patch_parallel_min_grain = 128`) with owner-thread dirty-range and generation bookkeeping.
   - **`GpuDrivenRenderer` & `MeshShadowSystem`** (`k_parallel_min_grain = 128`): parallelizes `updateInstanceTransforms()` and adds stamp-deduplicated `patchInstanceWorldsBatch()` (parallel `glm::inverseTranspose` + deterministic fingerprint XOR) alongside `MeshShadowSystem::patchCasterWorldsBatch()`.
   - **`applyCpuSkinning()`** (`k_cpu_skinning_parallel_min_grain = 256`): vertex-parallel 4-bone linear blend skinning over disjoint `out_vertices[i]`.

## Invariants

- **Disjoint writes & no hot-path locks**: every worker writes unique indices with `min_grain >= 128` elements to avoid false sharing and zero mutexes inside worker callbacks.
- **Bit-for-bit determinism**: identical element math, deterministic sort tie-breaking, and owner-thread sequential aggregation produce identical results across `nullptr`, `0`, `1`, `2`, `4`, and `8` workers.
- **Zero steady-state heap allocations (for unskinned hot paths; GPU-skinned forward draws still copy `gpu_bone_palette`)**: stack-local `ActiveParallelBatch` plus reusable per-system scratch buffers.
- **ADR 0057 isolation**: no Vulkan, RHI, Slint, ClassDB, `Object`, `AssetManager`, `BindlessTextureTable`, `shared_ptr` refcount mutation, or `SceneInstance` structural mutation runs on worker threads.

**Status:** accepted

## Considered Options

- **Keep `parallelFor` on shared `m_queue` + global `wait()`** — rejected: stalls the main thread behind in-flight `MeshLoader` / `TextureLoader` jobs and pulls slow I/O onto the owner thread.
- **Call `SceneInstance::noteChangedWorld` / `PickInstanceBuffer::markDirtyRange` from workers under a mutex** — rejected: hot-path lock contention and non-deterministic generation/log ordering.
- **Parallelize `RenderDrawTable::rebuildGpuDrivenCompatIfDirty` and `GpuDrivenRenderer::packDraws`** — rejected: cold structural paths that copy `eastl::shared_ptr<MaterialAsset>` and mutate `BindlessTextureTable`.
- **Jobify `AnimationTree::advance` or Physics Kernel v0 in this slice** — rejected: not flat job data yet (ADR 0028, ADR 0032, ADR 0057).

## Consequences

- Depth-sorted transform propagation, bulk pose patching, forward/transparent draw packing, picking AABB/SSBO builds, and CPU skinning scale across CPU cores while remaining bit-for-bit deterministic and safe with `nullptr` or 0-worker `JobSystem`.
- `0082` remains reserved for Frame Graph Slice 4 (`feat/frame-graph-slice4`).
