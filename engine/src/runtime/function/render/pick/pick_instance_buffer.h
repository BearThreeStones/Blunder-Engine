#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>

#include <cgltf.h>
#include <glm/mat4x4.hpp>
#include <vulkan/vulkan.h>

#include "EASTL/array.h"
#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include "runtime/core/math/geometry.h"
#include "runtime/function/render/overlay/pick_overlay.h"
#include "runtime/function/render/pick/pick_instance.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class GpuMesh;
class JobSystem;
class RenderSystem;
class SceneInstance;
class VulkanAllocator;
class VulkanBuffer;
class VulkanTexture;

enum class PickSyncMode : uint8_t {
  UpToDate = 0,
  IncrementalPatch = 1,
  FullRebuild = 2,
};

struct PickDirtyRange {
  uint32_t begin{0};  // inclusive dense index
  uint32_t end{0};    // exclusive dense index
};

struct PickColdDrawMeta {
  GpuMesh* gpu_mesh{nullptr};
  VulkanTexture* base_color_texture{nullptr};
  cgltf_alpha_mode alpha_mode{cgltf_alpha_mode_opaque};
  float alpha_cutoff{0.5f};
  float base_color_alpha{1.0f};
  bool has_base_color_texture{false};
  bool has_draw{false};
};

struct PickGpuUploadRange {
  size_t offset{0};
  const void* data{nullptr};
  size_t size{0};
};

/// Abstract GPU buffer sink for headless testing of multi-frame-in-flight
/// slot switching, range coalescing, capacity growth, and deferred retirement.
class BLUNDER_CORE_API IPickGpuSink {
 public:
  virtual ~IPickGpuSink() = default;
  virtual uint64_t createBuffer(size_t byte_size) = 0;
  virtual void destroyBuffer(uint64_t handle) = 0;
  virtual void uploadRanges(uint64_t handle, const PickGpuUploadRange* ranges,
                            size_t count) = 0;
  virtual bool isTimelineReached(uint64_t timeline_value) const = 0;
  virtual void waitTimeline(uint64_t timeline_value) = 0;
  virtual VkBuffer vkBufferHandle(uint64_t handle) const {
    (void)handle;
    return VK_NULL_HANDLE;
  }
};

struct PickGpuUploadStats {
  uint64_t full_uploads{0};
  uint64_t partial_uploads{0};
  uint64_t noop_uploads{0};
  uint64_t reallocations{0};
  uint64_t slot_switches{0};
  uint64_t retired_buffers{0};
  uint64_t reclaimed_buffers{0};
  size_t last_uploaded_bytes{0};
  size_t last_uploaded_ranges{0};
  uint32_t active_slot{0};
  uint32_t active_capacity{0};
};

/// SoA CPU picking table with O(1) sparse-slot lookup, O(1) swap-remove,
/// incremental SceneInstance delta sync, dirty-range coalescing, and
/// multi-frame-in-flight GPU buffer ring with deferred retirement.
class BLUNDER_CORE_API PickInstanceBuffer final {
 public:
  static constexpr uint32_t k_invalid_index = ~0u;
  static constexpr uint32_t k_gpu_slots = VulkanSync::k_max_frames_in_flight;
  static constexpr uint32_t k_min_gpu_capacity = 64u;
  static constexpr uint32_t k_shrink_min_capacity = 4096u;
  static constexpr uint32_t k_dirty_range_merge_gap = 4u;
  static constexpr size_t k_max_patch_ranges = 64u;
  static constexpr size_t k_pending_ranges_overflow_cap = 512u;
  static constexpr uint32_t k_rebuild_parallel_min_grain = 256u;
  static constexpr uint32_t k_patch_parallel_min_grain = 128u;

  PickInstanceBuffer();
  ~PickInstanceBuffer();

  PickInstanceBuffer(const PickInstanceBuffer&) = delete;
  PickInstanceBuffer& operator=(const PickInstanceBuffer&) = delete;

  void clear();
  void rebuild(SceneInstance& scene, RenderSystem* render_system,
               JobSystem* job_system = nullptr);
  PickSyncMode syncIncremental(SceneInstance& scene,
                               RenderSystem* render_system,
                               JobSystem* job_system = nullptr);

  bool upsertEntity(SceneInstance& scene, RenderSystem* render_system,
                    EntityId id);
  bool patchEntityTransform(SceneInstance& scene, EntityId id);
  bool patchEntityTransform(EntityId id, const glm::mat4& world_matrix);
  bool removeEntity(EntityId id);
  /// Refreshes cold base-color texture pointers in m_draw_meta after
  /// RenderSystem::refreshMeshDrawTextures() promotes streamed textures.
  bool refreshTextures(SceneInstance& scene, RenderSystem& render_system);

  bool isSyncedWith(const SceneInstance& scene,
                    const RenderSystem* render_system) const;
  bool hasEntity(EntityId id) const;
  bool findEntityBounds(EntityId id, AABB& out_world_bounds) const;

  /// O(H) direct sparse lookup extracting PickDraws only for `entity_ids`.
  void extractPickDrawsForEntities(
      const eastl::vector<EntityId>& entity_ids,
      eastl::vector<PickOverlay::PickDraw>& out) const;

  /// Lazily materialized PickDraw compatibility cache.
  const eastl::vector<PickOverlay::PickDraw>& pickDraws() const;
  const eastl::vector<PickInstanceGpu>& gpuInstances() const {
    return m_gpu_instances;
  }
  const eastl::vector<EntityId>& entityIds() const { return m_entity_ids; }
  const eastl::vector<glm::mat4>& worldMatrices() const {
    return m_world_matrices;
  }
  const eastl::vector<AABB>& worldBounds() const { return m_world_bounds; }

  /// Sorts, clamps, and merges dirty ranges; sets `out_force_full_upload` when
  /// >=50% of instances are dirty or more than k_max_patch_ranges remain.
  static eastl::vector<PickDirtyRange> coalesceDirtyRanges(
      const eastl::vector<PickDirtyRange>& raw_ranges, uint32_t instance_count,
      bool& out_force_full_upload);

  void syncGpuWithSink(IPickGpuSink& sink);
  void reclaimRetiredBuffers(IPickGpuSink& sink);
  void shutdownGpuWithSink(IPickGpuSink& sink);

  bool hasRetiredGpuBuffers() const { return !m_retired_buffers.empty(); }
  void reclaimGpu(VulkanSync* sync = nullptr);
  void uploadToGpu(VulkanAllocator* alloc, VulkanSync* sync = nullptr);
  void shutdownGpu(VulkanSync* sync = nullptr);
  void notifyGpuReadSubmitted(uint64_t timeline_value);

  uint32_t generation() const { return m_generation; }
  VkBuffer gpuBuffer() const;
  uint32_t gpuInstanceCount() const {
    return static_cast<uint32_t>(m_gpu_instances.size());
  }
  const PickGpuUploadStats& uploadStats() const { return m_upload_stats; }

 private:
  struct GpuSlot {
    uint64_t buffer_handle{0};
    uint32_t capacity_instances{0};
    uint32_t uploaded_count{0};
    uint64_t in_flight_timeline{0};
    bool needs_full_upload{true};
    eastl::vector<PickDirtyRange> pending_ranges;
  };

  struct RetiredGpuBuffer {
    uint64_t handle{0};
    uint64_t retire_after_timeline{0};
  };

  class VulkanPickGpuSink;
  struct SyncScratch;

  void markDirtyRange(uint32_t begin, uint32_t end);
  void markAllSlotsFullUpload();
  void setSparseIndex(EntityId id, uint32_t dense_index);
  uint32_t findDenseIndex(EntityId id) const;
  bool evaluatePickableMetadata(SceneInstance& scene,
                                RenderSystem* render_system, EntityId id,
                                glm::mat4& out_world_matrix,
                                AABB& out_local_bounds,
                                EntityId& out_parent_id,
                                PickColdDrawMeta& out_meta) const;
  bool evaluatePickable(SceneInstance& scene, RenderSystem* render_system,
                        EntityId id, glm::mat4& out_world_matrix,
                        AABB& out_local_bounds, AABB& out_world_bounds,
                        EntityId& out_parent_id,
                        PickColdDrawMeta& out_meta) const;
  void patchEntityTransformsBatch(SceneInstance& scene,
                                  const eastl::vector<EntityId>& ids,
                                  JobSystem* job_system);
  void fillPickDraw(uint32_t dense, PickOverlay::PickDraw& out_draw) const;

  // Sparse entity slot -> dense pick row index (generation checked via
  // m_entity_ids[dense] == entity_id).
  eastl::vector<uint32_t> m_dense_by_entity_slot;

  // Hot SoA arrays (swap-removed in lockstep).
  eastl::vector<EntityId> m_entity_ids;
  eastl::vector<EntityId> m_parent_ids;
  eastl::vector<uint32_t> m_flags;
  eastl::vector<AABB> m_local_bounds;
  eastl::vector<AABB> m_world_bounds;
  eastl::vector<glm::mat4> m_world_matrices;
  eastl::vector<PickInstanceGpu> m_gpu_instances;

  // Cold SoA array.
  eastl::vector<PickColdDrawMeta> m_draw_meta;

  // Lazy narrow-phase compatibility cache.
  mutable eastl::vector<PickOverlay::PickDraw> m_draws_cache;
  mutable bool m_draws_cache_dirty{false};

  // Sync baseline state.
  bool m_has_synced_baseline{false};
  const SceneInstance* m_synced_scene{nullptr};
  uint64_t m_synced_scene_uid{0};
  const RenderSystem* m_synced_render_system{nullptr};
  uint64_t m_synced_mesh_state_generation{0};
  uint64_t m_synced_mesh_world_generation{0};
  uint64_t m_synced_gpu_mesh_catalog_generation{0};
  uint64_t m_synced_texture_residency_generation{0};

  // Multi-frame-in-flight GPU buffer ring & deferred retirement.
  eastl::array<GpuSlot, k_gpu_slots> m_gpu_slots{};
  eastl::vector<RetiredGpuBuffer> m_retired_buffers;
  uint32_t m_active_slot{0};
  eastl::unique_ptr<VulkanPickGpuSink> m_vk_sink;
  PickGpuUploadStats m_upload_stats{};

  // Reusable scratch buffers for syncIncremental (pimpl avoids pulling
  // scene_instance.h into pick_instance_buffer.h).
  eastl::unique_ptr<SyncScratch> m_sync_scratch;
  eastl::vector<EntityId> m_world_changes_scratch;

  uint32_t m_generation{0};
};

}  // namespace Blunder
