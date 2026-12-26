# Render-side SoA draw and picking tables with incremental PickInstanceBuffer patching

`RenderSystem` and `PickInstanceBuffer` store draw and picking data in dedicated Structure-of-Arrays (SoA) tables indexed via sparse `entitySlotIndex(EntityId)` slots with generational validation, replacing heavy AoS draw vectors and full O(N) picking rebuilds/uploads.

## Render-Side Draw Table (`RenderDrawTable`)

`RenderDrawTable` (`engine/src/runtime/function/render/render_draw_table.h` / `.cpp`) replaces `RenderSystem`'s `m_opaque_mesh_draws`, `m_transparent_mesh_draws`, `m_gpu_driven_draws`, and `m_draw_slot_by_entity`:

- **Hot/cold bucket split**: `ForwardDrawBucketSoA` (`m_opaque`, `m_transparent`) and `GpuDrivenDrawBucketSoA` (`m_gpu_driven`) keep `models`, `local_bounds`, `world_bounds`, `gpu_meshes`, `entity_ids`, slot/receiver ids, and compact 8-byte `RenderDrawKey` contiguous and separate from cold `RenderDrawTextures`, `shared_ptr<MaterialAsset>`, and `bone_palettes`.
- **O(1) sparse-slot lookup and swap-remove**: `m_entity_to_slot` validates full generational `EntityId` identity. Stale-generation handles are rejected on reads/patches/removals; `findSlotOccupantByIndex()` serves eviction/capacity accounting in `RenderSystem::addOpaqueMeshDraw()`, `addTransparentMeshDraw()`, and `addGpuDrivenDraw()` so new generations evict stale occupants cleanly without false draw-limit rejections or missed `gpuDrivenDrawGeneration()` bumps.
- **Lazy AoS compatibility view**: `gpuDrivenCompatData()` materializes `GpuDrivenDraw` lazily only when `m_gpu_driven_compat_dirty` is set (structural edits). `clearGpuDriven()` and `clearAll()` clear `m_gpu_driven_compat` immediately to avoid dangling pointers or extended `MaterialAsset` lifetimes. In-place `updatePose()` and `refreshTextures()` patch `m_gpu_driven_compat[idx]` without reallocating, preserving raw `const GpuDrivenDraw*` pointers held by `MeshShadowSystem` across `scene_static` frames.
- **Zero-copy transparent sorting**: `buildSortedTransparentDraws()` streams only `m_transparent.models[i][3]` into reusable scratch indices, eliminating full `OpaqueMeshDraw` copies in Camera Preview and `tickVulkan()`.
- **Shared bounds math**: `computeConservativeWorldAabb()` (`engine/src/runtime/function/render/render_bounds_math.h`) uses the center + `|M3x3| * extents` formula.

## Incremental `PickInstanceBuffer` & Multi-Frame GPU Safety

- **`SceneInstance` non-consuming state log**: parallel to `m_mesh_world_change_log`, `SceneInstance` maintains `m_mesh_state_change_log` (`MeshStateChangeKind::Upsert` / `Remove`, cap 8,192) covering `setMeshRenderer`, `clearMeshRenderer`, `destroyEntity` (+ detached children), `updateSubtreeHierarchyFlags`, `setEntityParent`, `bindStreamedMeshes`, `rebindMeshRendererMaterialsFromMeshes`, and floor advance on `clear()`.
- **GPU mesh catalog & texture residency generations**: `RenderSystem::gpuMeshCatalogGeneration()` bumps whenever a `GpuMesh` is inserted or cleared so `PickInstanceBuffer::syncIncremental()` triggers a safe full rebuild when GPU mesh pointers change. `RenderSystem::textureResidencyGeneration()` bumps when `refreshMeshDrawTextures()` promotes a streamed texture so `PickInstanceBuffer::refreshTextures()` updates cold `base_color_texture` metadata without triggering a GPU SSBO upload.
- **Scene identity ABA guard & pick invalidation**: `SceneInstance::instanceUid()` assigns a monotonic process-wide UID checked alongside the `SceneInstance*` pointer in `PickInstanceBuffer::isSyncedWith()` and `syncIncremental()`. Both `RenderSystem::clearGpuMeshes()` and `notifyActiveSceneChanged()` call `HybridGpuPickSystem::cancelInFlight()`, clear `PickInstanceBuffer`, and mark it dirty; `HybridGpuPickSystem::poll()` additionally verifies request scene UID, catalog generation, and `isSyncedWith()` before extracting narrow draws.
- **SoA picking table**: `PickInstanceBuffer` stores sparse `m_dense_by_entity_slot`, hot arrays (`m_entity_ids`, `m_parent_ids`, `m_flags`, `m_local_bounds`, `m_world_bounds`, `m_world_matrices`, `m_gpu_instances`), cold `m_draw_meta`, and a lazy `m_draws_cache`. `evaluatePickable()` resolves directly from the entity's unskinned `MeshAsset` (64B `Vertex` layout) rather than `RenderDrawTable` (avoiding 96B `#gpu_skinned` stride mismatches and stale pre-sync mesh bindings). `upsertEntity()` delegates unpickable removals to generation-checked `removeEntity(id)`. `rebuild()` excludes `!scene.isActiveInHierarchy(entity_id)`.
- **O(H) narrow-phase draw extraction**: `HybridGpuPickSystem` no longer copies all N `PickDraw` structs on click; it calls `extractPickDrawsForEntities()` on broad-phase hit IDs only. `notifyGpuReadSubmitted()` is called only for the broad pass (which reads the SSBO), not the narrow raster pass.
- **Dirty-range coalescing & ring safety**: `coalesceDirtyRanges()` clamps, sorts, merges spans with gap `<= 4` instances, and falls back to full upload when `>= 50%` dirty or `> 64` spans. `VulkanBuffer::uploadRanges()` uploads multiple spans in one map/unmap pass. A 2-slot ring (`VulkanSync::k_max_frames_in_flight`) plus deferred retirement queue and `IPickGpuSink` seam prevents write-after-read and destroy-while-in-flight hazards across async broad-phase dispatches. `syncGpuWithSink()` resets failed `createBuffer()` slots without clearing `needs_full_upload`, and `OverlaySystem::rebuildPickInstancesIfNeeded()` calls `reclaimGpu()` even on the synced fast path. `OverlaySystem::shutdown()` shuts down `m_hybrid_pick` before `m_pick_instances.shutdownGpu()`.

**Status:** accepted

## Considered Options

- **Single unified draw + pick table** — rejected. Transparent and standalone preview draws are not pickable, and headless `PickInstanceBuffer` tests run without `RenderSystem`.
- **Keep AoS vectors with hash-map indexing** — rejected. Preserves cache pollution during pose patches, transparent sorting, and texture refreshes, and introduces hash/bucket overhead instead of flat slot arrays matching ADR 0078.
- **Single GPU pick buffer with full upload** — rejected. Causes O(N) uploads on 1-entity moves and write-after-read / destroy-while-in-flight hazards against async `pick_broad_phase.slang` dispatches.

## Consequences

- Pose patches, texture refreshes, transparent sorts, and 1%-dirty picking syncs scale O(K) with dirty entities and avoid cold-field cache traffic.
- `GpuDrivenDraw` and `MeshShadowCasterDraw` ABI and pointer stability are preserved with zero changes required in `MeshShadowSystem`.
- `PickInstanceBuffer` GPU slot switching, coalescing, capacity growth, shrinking, and deferred retirement are fully testable headlessly via `IPickGpuSink` without a Vulkan device.
- `0080` remains reserved for Frame Graph Slice 3 (PR #185).
