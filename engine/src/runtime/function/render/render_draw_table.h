#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>

#include <cgltf.h>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include "EASTL/shared_ptr.h"
#include "EASTL/vector.h"

#include "runtime/core/math/geometry.h"
#include "runtime/function/render/gpu_driven/gpu_driven_types.h"
#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class GpuMesh;
class JobSystem;
class MaterialAsset;
class VulkanTexture;
struct ForwardOpaqueDraw;

/// POD pose-only update payload for batch unskinned transform patching.
struct RenderPosePatch {
  EntityId entity_id{k_invalid_entity_id};
  glm::mat4 model{1.0f};
};

enum class DrawBucket : uint8_t {
  None = 0,
  Opaque,
  Transparent,
  GpuDriven,
};

enum RenderDrawFlags : uint8_t {
  k_draw_flag_none = 0u,
  k_draw_flag_double_sided = 1u << 0,
  k_draw_flag_transparent = 1u << 1,
  k_draw_flag_has_bounds = 1u << 2,
  k_draw_flag_skinned = 1u << 3,
};

/// Compact 8-byte hot material/pass sort key.
struct RenderDrawKey {
  float alpha_cutoff{0.5f};
  uint8_t alpha_mode{0};  // cgltf_alpha_mode
  uint8_t flags{0};       // RenderDrawFlags
  uint16_t pad{0};
};
static_assert(sizeof(RenderDrawKey) == 8);

/// Cold texture bundle (touched only on texture refresh or draw build).
struct RenderDrawTextures {
  VulkanTexture* base_color{nullptr};
  VulkanTexture* metallic_roughness{nullptr};
  VulkanTexture* normal{nullptr};
  VulkanTexture* occlusion{nullptr};
};

/// Unified sparse slot entry (indexed by entitySlotIndex(EntityId)).
struct RenderDrawSlot {
  DrawBucket bucket{DrawBucket::None};
  uint32_t dense_index{0};
  EntityId entity_id{k_invalid_entity_id};
};

/// Reusable scratch element for zero-copy transparent back-to-front sorting.
struct TransparentSortEntry {
  float depth_sq{0.0f};
  uint32_t index{0};
};

/// Hot/cold SoA storage for forward opaque or transparent draws.
struct BLUNDER_CORE_API ForwardDrawBucketSoA {
  // Hot per-frame arrays.
  eastl::vector<glm::mat4> models;
  eastl::vector<AABB> local_bounds;
  eastl::vector<AABB> world_bounds;
  eastl::vector<GpuMesh*> gpu_meshes;
  eastl::vector<EntityId> entity_ids;
  eastl::vector<uint32_t> slot_indices;
  eastl::vector<RenderDrawKey> draw_keys;
  // Cold arrays.
  eastl::vector<RenderDrawTextures> textures;
  eastl::vector<eastl::shared_ptr<MaterialAsset>> materials;
  eastl::vector<eastl::vector<glm::mat4>> bone_palettes;

  size_t size() const { return entity_ids.size(); }
  bool empty() const { return entity_ids.empty(); }
  void clear();
  void reserve(size_t count);
};

/// Hot/cold SoA storage for GPU-driven static opaque / alpha-clip draws.
struct BLUNDER_CORE_API GpuDrivenDrawBucketSoA {
  // Hot per-frame arrays.
  eastl::vector<glm::mat4> models;
  eastl::vector<AABB> local_bounds;
  eastl::vector<AABB> world_bounds;
  eastl::vector<GpuMesh*> gpu_meshes;
  eastl::vector<EntityId> entity_ids;
  eastl::vector<uint32_t> receiver_ids;
  eastl::vector<RenderDrawKey> draw_keys;
  // Cold arrays.
  eastl::vector<RenderDrawTextures> textures;
  eastl::vector<eastl::shared_ptr<MaterialAsset>> materials;

  size_t size() const { return entity_ids.size(); }
  bool empty() const { return entity_ids.empty(); }
  void clear();
  void reserve(size_t count);
};

/// Render-side SoA draw table with O(1) sparse-slot mapping, O(1) swap-remove,
/// generational EntityId validation, and a lazily-synced GpuDrivenDraw AoS view
/// whose element pointers stay stable across in-place pose/texture patches.
class BLUNDER_CORE_API RenderDrawTable final {
 public:
  static constexpr uint32_t k_parallel_min_grain = 128u;

  RenderDrawTable() = default;

  bool addOpaque(GpuMesh* gpu_mesh, eastl::shared_ptr<MaterialAsset> material,
                 const RenderDrawTextures& textures, const glm::mat4& model,
                 float alpha_cutoff, cgltf_alpha_mode alpha_mode,
                 bool double_sided, eastl::vector<glm::mat4> gpu_bone_palette,
                 EntityId entity_id, const AABB* local_bounds = nullptr);

  bool addTransparent(GpuMesh* gpu_mesh,
                      eastl::shared_ptr<MaterialAsset> material,
                      const RenderDrawTextures& textures,
                      const glm::mat4& model, float alpha_cutoff,
                      bool double_sided,
                      eastl::vector<glm::mat4> gpu_bone_palette,
                      EntityId entity_id, const AABB* local_bounds = nullptr);

  bool addGpuDriven(GpuMesh* gpu_mesh,
                    eastl::shared_ptr<MaterialAsset> material,
                    const RenderDrawTextures& textures, const glm::mat4& model,
                    float alpha_cutoff, cgltf_alpha_mode alpha_mode,
                    bool double_sided, EntityId entity_id,
                    const AABB* local_bounds = nullptr,
                    uint32_t receiver_id = 0u);

  bool remove(EntityId entity_id);
  /// O(1) generational pose patch. Returns true iff model, mesh, or bone
  /// palette actually changed. Updates world_bounds and patches
  /// gpuDrivenCompatData() in place without reallocating.
  bool updatePose(EntityId entity_id, const glm::mat4& model, GpuMesh* gpu_mesh,
                  eastl::vector<glm::mat4> gpu_bone_palette,
                  bool& out_was_gpu_driven);

  /// Batch pose-only update for unskinned entities (model + world_bounds +
  /// in-place gpuDrivenCompat patch). Handles duplicate EntityIds with
  /// last-wins semantics and rejects stale generations. Writes changed
  /// GPU-driven EntityIds/models to `out_changed_gpu_driven` in deterministic
  /// resolved order.
  bool updatePosesBatch(const RenderPosePatch* patches, size_t count,
                        eastl::vector<RenderPosePatch>& out_changed_gpu_driven,
                        JobSystem* job_system = nullptr,
                        uint32_t* out_resolved_count = nullptr);

  bool clearOpaque();
  bool clearTransparent();
  bool clearGpuDriven();
  bool clearAll();
  void reserve(size_t expected_mesh_count);

  bool has(EntityId entity_id) const;
  bool findSlot(EntityId entity_id, RenderDrawSlot& out_slot) const;
  /// Slot-index occupant lookup ignoring generation. Intended only for
  /// eviction/capacity accounting before inserting a new generation into the
  /// same slot.
  bool findSlotOccupantByIndex(EntityId entity_id,
                               RenderDrawSlot& out_slot) const;
  bool findModel(EntityId entity_id, glm::mat4& out_model) const;
  bool findWorldBounds(EntityId entity_id, AABB& out_bounds) const;
  const GpuMesh* findGpuMesh(EntityId entity_id) const;
  GpuMesh* findGpuMeshMutable(EntityId entity_id);
  const MaterialAsset* findMaterial(EntityId entity_id) const;
  bool findForwardSlotIndex(EntityId entity_id, uint32_t& out_slot_index) const;

  size_t opaqueCount() const { return m_opaque.size(); }
  size_t transparentCount() const { return m_transparent.size(); }
  size_t gpuDrivenCount() const { return m_gpu_driven.size(); }

  const ForwardDrawBucketSoA& opaqueBucket() const { return m_opaque; }
  const ForwardDrawBucketSoA& transparentBucket() const {
    return m_transparent;
  }
  const GpuDrivenDrawBucketSoA& gpuDrivenBucket() const { return m_gpu_driven; }

  /// Streams only cold texture/material arrays across all three buckets.
  /// `fn(const eastl::shared_ptr<MaterialAsset>&, RenderDrawTextures&)` returns
  /// true if any texture pointer was updated. Keeps gpuDrivenCompatData()
  /// pointers valid by patching updated entries in place.
  template <typename Fn>
  bool refreshTextures(Fn&& fn) {
    bool changed = false;
    const size_t opaque_n = m_opaque.size();
    for (size_t i = 0; i < opaque_n; ++i) {
      if (m_opaque.materials[i] &&
          fn(m_opaque.materials[i], m_opaque.textures[i])) {
        changed = true;
      }
    }
    const size_t trans_n = m_transparent.size();
    for (size_t i = 0; i < trans_n; ++i) {
      if (m_transparent.materials[i] &&
          fn(m_transparent.materials[i], m_transparent.textures[i])) {
        changed = true;
      }
    }
    const size_t gpu_n = m_gpu_driven.size();
    const bool sync_compat =
        !m_gpu_driven_compat_dirty && m_gpu_driven_compat.size() == gpu_n;
    for (size_t i = 0; i < gpu_n; ++i) {
      if (!m_gpu_driven.materials[i]) {
        continue;
      }
      if (fn(m_gpu_driven.materials[i], m_gpu_driven.textures[i])) {
        changed = true;
        if (sync_compat) {
          GpuDrivenDraw& compat = m_gpu_driven_compat[i];
          const RenderDrawTextures& tex = m_gpu_driven.textures[i];
          compat.base_color_texture = tex.base_color;
          compat.metallic_roughness_texture = tex.metallic_roughness;
          compat.normal_texture = tex.normal;
          compat.occlusion_texture = tex.occlusion;
        }
      }
    }
    return changed;
  }

  /// Extracts ForwardOpaqueDraw records from the opaque SoA bucket.
  void buildForwardOpaqueDraws(eastl::vector<ForwardOpaqueDraw>& out,
                               JobSystem* job_system = nullptr) const;

  /// Zero-copy back-to-front transparent sort (streams only model translations
  /// into `scratch`, never copies `bone_palettes` or `shared_ptr<MaterialAsset>`).
  void buildSortedTransparentDraws(
      const glm::vec3& camera_pos, eastl::vector<ForwardOpaqueDraw>& out,
      eastl::vector<TransparentSortEntry>& scratch,
      bool include_bone_palette = true,
      JobSystem* job_system = nullptr) const;

  /// Lazily synchronized AoS compatibility view for GpuDrivenRenderer and
  /// MeshShadowSystem. Element pointers remain stable across in-place
  /// updatePose() and refreshTextures() calls.
  const GpuDrivenDraw* gpuDrivenCompatData() const;
  size_t gpuDrivenCompatCount() const { return m_gpu_driven.size(); }

 private:
  void setSlot(EntityId entity_id, DrawBucket bucket, uint32_t dense_index);
  void clearSlot(EntityId entity_id);
  void renumberForwardSlots();
  void evictSlotIfOccupied(EntityId entity_id);
  void rebuildGpuDrivenCompatIfDirty() const;
  bool removeForwardIndex(DrawBucket bucket, uint32_t dense_index);

  ForwardDrawBucketSoA m_opaque;
  ForwardDrawBucketSoA m_transparent;
  GpuDrivenDrawBucketSoA m_gpu_driven;
  eastl::vector<RenderDrawSlot> m_entity_to_slot;

  mutable eastl::vector<GpuDrivenDraw> m_gpu_driven_compat;
  mutable bool m_gpu_driven_compat_dirty{false};

  // Reusable scratch buffers (zero steady-state heap allocations).
  mutable eastl::vector<uint8_t> m_draw_valid_scratch;
  struct ResolvedPosePatch {
    DrawBucket bucket{DrawBucket::None};
    uint32_t dense_index{0};
    EntityId entity_id{k_invalid_entity_id};
    glm::mat4 model{1.0f};
    uint8_t palette_cleared{0};
  };
  eastl::vector<uint32_t> m_batch_slot_stamp;
  eastl::vector<uint32_t> m_batch_slot_task_idx;
  uint32_t m_batch_stamp{0};
  eastl::vector<ResolvedPosePatch> m_resolved_pose_scratch;
  eastl::vector<uint8_t> m_pose_changed_scratch;
};

}  // namespace Blunder
