# Sparse-set ComponentPool<T> and 32-bit generational EntityId

`SceneInstance` stores all per-entity components, bound `ObjectId` mappings, and default animation clip names in contiguous sparse-set `ComponentPool<T>` arrays instead of `eastl::unordered_map<EntityId, T>`. `EntityId` remains a 32-bit `uint32_t` with a bit-packed generational layout:

- bits `[0..19]` (20 bits): slot index (`0 .. 1,048,575`)
- bits `[20..30]` (11 bits): generation (`1 .. 2,047`; `0` reserved for invalid)
- bit `[31]` (1 bit): always `0` so every valid handle is strictly positive in Slint's signed 32-bit `int`

`isValid(EntityId)` stays `id != k_invalid_entity_id` to preserve standalone unit tests and fakes (such as `object_db_test`'s `FakeEntityStore`) that construct synthetic handles like `EntityId{1}`. `SceneInstance::isValidEntity(EntityId)` enforces non-zero generation, slot bounds, live slot occupancy, and exact generation equality across runtime entry points.

`SceneInstance::destroyEntity(EntityId)` performs hard destruction: it unlinks hierarchy and duplicate-name chains, destroys the bound `Object` via `ObjectDB`, removes all components from every `ComponentPool<T>`, removes the entity from the dense live-entity list in order (shifting trailing entries left and updating their live-index map), increments the slot generation (wrapping `2047 -> 1`, never `0`), and pushes the slot onto a free-list for reuse. Tombstone undo/redo (`softDeleteEntity` / `restoreEntity`) does **not** destroy the entity, recycle the slot, or bump its generation, keeping `getEntityCount()` and undo handles stable.

Render-side dense lookup vectors (`RenderSystem::m_draw_slot_by_entity`, `GpuDrivenRenderer::m_packed_index_by_entity`, and `MeshShadowSystem::m_caster_index_by_entity`) index by `entitySlotIndex(entity_id)` and verify exact `EntityId` equality so slot-index vectors remain compact while rejecting stale-generation lookups.

**Status:** accepted

## Considered Options

- **64-bit `EntityId` (32-bit slot + 32-bit generation)** — rejected. `EntityId` crosses hard 32-bit boundaries: 48-byte `PickInstanceGpu` SSBO (`static_assert(sizeof == 48)`), `R32_UINT` GPU pick readback, `GpuDrivenInstanceGpu::pad0`, Slint's 32-bit signed `int`, and generated C# UI faces (`*.g.cs`). Keeping `EntityId` 32-bit avoids breaking ABI, shader layouts, and UI faces while still carrying generation bits end-to-end.
- **Change `isValid(EntityId)` to require `entityGeneration(id) != 0`** — rejected. Existing tests including Merge CI's `object_db_test` pass synthetic generation-0 handles (`EntityId{1}`, `EntityId{42}`) outside `SceneInstance`.
- **Keep `eastl::unordered_map<EntityId, T>` for cold components** — rejected. Unifying all 17 component tables plus bound objects and default clip names onto `ComponentPool<T>` removes every `EntityId`-keyed hash map from `SceneInstance`, simplifies `destroyEntity`, and keeps dense iteration cache-friendly with zero memory overhead for unused pools.
- **Unify `softDeleteEntity` with `destroyEntity`** — rejected. Editor Undo/Redo relies on tombstones preserving `EntityId`, components, and `SceneDocument` ordering for `restoreEntity`.

## Consequences

- `SceneInstance` has zero `eastl::unordered_map<EntityId, ...>` containers; only `m_name_to_id` (`eastl::string -> EntityId`) remains.
- Maximum concurrent entities per `SceneInstance` is 1,048,576 (`2^20`), with 2,047 reuse generations before wrap-around (`2047 -> 1`).
- `SceneSerializer`'s `documentSlotsMatchLiveOrder` checks `entitySlotCount() == doc.entityCount()`, `entitySlotIndex(id) == i`, and `entityGeneration(id) == 1u`, so any hard destroy + slot reuse cleanly falls back from positional span patching to full JSON export.
- Callers indexing dense arrays by entity identity must use `entitySlotIndex(id)` and compare the full `EntityId` to stay memory-compact and generation-safe.
