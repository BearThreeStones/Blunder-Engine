# Flat Transform Hierarchy SoA and depth-sorted SIMD propagation

`SceneInstance` stores transform data and world-matrix propagation state inside a dedicated slot-indexed Structure-of-Arrays container, `TransformHierarchy` (`engine/src/runtime/function/scene/transform_hierarchy.h` / `.cpp`), instead of mixing hot TRS reads with AoS `Entity` objects and running recursive/DFS full-scene matrix rebuilds.

Per-slot arrays are indexed directly by `slot = entitySlotIndex(EntityId)` with zero extra indirection:

- `m_local_positions` (`Vec3`), `m_local_rotations` (`Quat`), `m_local_scales` (`Vec3`)
- `m_world_matrices` (`Mat4`)
- `m_parent_slots` (`uint32_t`, `~0u` for roots), `m_depths` (`uint32_t`)
- `m_enabled`, `m_alive`, `m_dirty` (`uint8_t`)

Hierarchy ordering uses lazy CSR depth buckets (`m_depth_sorted_slots` and `m_depth_offsets`) rebuilt only when `m_topology_dirty` is set, via an iterative memoized depth walk (zero recursion, cycle-safe) and a two-pass O(N) counting sort.

Propagation (`TransformHierarchy::propagate`) iterates depth levels from `m_dirty_min_depth` through `m_max_depth`:

- Clean upper depth levels are skipped in O(1).
- Every parent at depth `< d` is guaranteed up to date before any child at depth `d`; dirtiness cascades downward without chasing intrusive child lists.
- Local matrices are composed directly via affine `composeLocalMatrix(p, q, s)` (avoiding two intermediate 4x4 multiplies per node).
- Parent-child multiplication uses `multiplyMat4Simd(a, b)` (SSE2 on x86/x64, portable scalar `a * b` fallback elsewhere), with an identity `scene_to_world` fast path for roots.

`Entity` remains a cold compatibility mirror kept in lockstep by `SceneInstance`. Direct `Entity*` TRS edits followed by `markTransformsDirty()` set `m_sync_locals_from_entities`, causing `syncLocalsFromEntities()` to diff only changed live entities into SoA before propagation. `setTransform()` on a clean scene retains an O(subtree) immediate update path over persistent intrusive child links using `TransformHierarchy`'s SoA/SIMD math so `getWorldMatrix()` and change queues update synchronously without setting `isWorldMatricesDirty()`.

**Status:** accepted

## Considered Options

- **Sparse-set `ComponentPool<Transform>`** — rejected. `runtime/core/math/transform.h` is an AoS OOP helper with a raw `Transform*` parent pointer and recursive `getWorldMatrix()`. Every live entity has a transform (100% density), so sparse-set indirection hurts locality for zero memory savings.
- **Dense depth-relocated SoA (`slot_to_dense` with physical array relocation)** — rejected. Adds an extra indirection on every `getWorldMatrix(id)` read across rendering, physics, shadows, SDFGI, and lights, and requires moving ~116 bytes/entity across multiple arrays on topology edits, while offering little gain when a small dynamic subset moves each frame.
- **Slot-indexed flat SoA + lazy CSR depth buckets** — accepted. Preserves O(1) direct `slot` indexing for `getWorldMatrix(id)`, separates hot transform arrays from cold `Entity` strings/vectors, eliminates recursion and per-call DFS allocations, and skips clean upper depth levels on incremental updates.

## Consequences

- Zero recursion and zero per-call heap allocations (after scratch buffer warmup) across `rebuildDepthBuckets()`, `propagate()`, `composeWorldFromLocals()`, and `rebuildHierarchyFlags()`.
- Reparenting recomputes `m_dirty_min_depth` from the updated depths during `rebuildDepthBuckets()`, preventing stale lower-bound skips when moving dirty subtrees shallower.
- Defense-in-depth cycle breaking in `rebuildDepthBuckets()` and the `m_depths[parent_slot] < d` guard in `propagate()` guarantee termination and prevent reading uncomputed parent matrices even under corrupted links.
- Existing callers that mutate `Entity*` TRS directly and call `markTransformsDirty()` continue to work unchanged.
