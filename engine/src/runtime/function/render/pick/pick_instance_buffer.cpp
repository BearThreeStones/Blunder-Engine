#include "runtime/function/render/pick/pick_instance_buffer.h"

#include <algorithm>
#include <cstring>

#include <cgltf.h>
#include <vk_mem_alloc.h>

#include "EASTL/sort.h"

#include "runtime/function/job/job_system.h"
#include "runtime/function/render/render_bounds_math.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_texture.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/texture2d_asset.h"

namespace Blunder {
namespace {

VulkanTexture* resolveBaseColorTexture(RenderSystem& render_system,
                                       const MeshRendererComponent& renderer) {
  if (!renderer.material) {
    return render_system.getFallbackTexture();
  }
  const eastl::shared_ptr<Texture2DAsset>& texture_asset =
      renderer.material->getBaseColorTextureAsset();
  if (!texture_asset) {
    return render_system.getFallbackTexture();
  }
  VulkanTexture* uploaded =
      render_system.ensureTextureUploaded(texture_asset.get());
  return uploaded != nullptr ? uploaded : render_system.getFallbackTexture();
}

void writeWorldAabb(PickInstanceGpu& row, const AABB& bounds) {
  row.aabb_min[0] = bounds.min.x;
  row.aabb_min[1] = bounds.min.y;
  row.aabb_min[2] = bounds.min.z;
  row.aabb_pad0 = 0.0f;
  row.aabb_max[0] = bounds.max.x;
  row.aabb_max[1] = bounds.max.y;
  row.aabb_max[2] = bounds.max.z;
  row.aabb_pad1 = 0.0f;
}

bool sameMatrixExact(const glm::mat4& a, const glm::mat4& b) {
  return std::memcmp(&a[0][0], &b[0][0], sizeof(glm::mat4)) == 0;
}

bool sameGpuRow(const PickInstanceGpu& a, const PickInstanceGpu& b) {
  return std::memcmp(&a, &b, sizeof(PickInstanceGpu)) == 0;
}

bool sameDrawMeta(const PickColdDrawMeta& a, const PickColdDrawMeta& b) {
  return a.gpu_mesh == b.gpu_mesh &&
         a.base_color_texture == b.base_color_texture &&
         a.alpha_mode == b.alpha_mode && a.alpha_cutoff == b.alpha_cutoff &&
         a.base_color_alpha == b.base_color_alpha &&
         a.has_base_color_texture == b.has_base_color_texture &&
         a.has_draw == b.has_draw;
}

template <typename T>
void swapRemoveAt(eastl::vector<T>& vec, size_t index, size_t last) {
  if (index != last) {
    vec[index] = eastl::move(vec[last]);
  }
  vec.pop_back();
}

}  // namespace

class PickInstanceBuffer::VulkanPickGpuSink final : public IPickGpuSink {
 public:
  void bind(VulkanAllocator* alloc, VulkanSync* sync) {
    m_allocator = alloc;
    m_sync = sync;
  }

  void setSync(VulkanSync* sync) { m_sync = sync; }

  uint64_t createBuffer(size_t byte_size) override {
    if (m_allocator == nullptr || byte_size == 0) {
      return 0;
    }
    eastl::unique_ptr<VulkanBuffer> buffer = eastl::make_unique<VulkanBuffer>();
    buffer->create(m_allocator, static_cast<VkDeviceSize>(byte_size),
                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                   VMA_MEMORY_USAGE_CPU_TO_GPU);
    for (size_t i = 0; i < m_buffers.size(); ++i) {
      if (!m_buffers[i]) {
        m_buffers[i] = eastl::move(buffer);
        return static_cast<uint64_t>(i + 1u);
      }
    }
    m_buffers.push_back(eastl::move(buffer));
    return static_cast<uint64_t>(m_buffers.size());
  }

  void destroyBuffer(uint64_t handle) override {
    if (handle == 0 || handle > m_buffers.size()) {
      return;
    }
    eastl::unique_ptr<VulkanBuffer>& buffer = m_buffers[handle - 1u];
    if (buffer) {
      buffer->destroy();
      buffer.reset();
    }
  }

  void uploadRanges(uint64_t handle, const PickGpuUploadRange* ranges,
                    size_t count) override {
    if (handle == 0 || handle > m_buffers.size() || ranges == nullptr ||
        count == 0) {
      return;
    }
    VulkanBuffer* buffer = m_buffers[handle - 1u].get();
    if (buffer == nullptr) {
      return;
    }
    m_vk_ranges.clear();
    m_vk_ranges.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      VulkanBufferUploadRange dst{};
      dst.offset = static_cast<VkDeviceSize>(ranges[i].offset);
      dst.data = ranges[i].data;
      dst.size = static_cast<VkDeviceSize>(ranges[i].size);
      m_vk_ranges.push_back(dst);
    }
    buffer->uploadRanges(m_vk_ranges.data(), m_vk_ranges.size());
  }

  bool isTimelineReached(uint64_t timeline_value) const override {
    if (timeline_value == 0 || m_sync == nullptr ||
        !m_sync->isTimelineAllocated()) {
      return true;
    }
    return m_sync->valueReached(timeline_value);
  }

  void waitTimeline(uint64_t timeline_value) override {
    if (timeline_value == 0 || m_sync == nullptr ||
        !m_sync->isTimelineAllocated()) {
      return;
    }
    m_sync->waitValue(timeline_value, UINT64_MAX);
  }

  VkBuffer vkBufferHandle(uint64_t handle) const override {
    if (handle == 0 || handle > m_buffers.size()) {
      return VK_NULL_HANDLE;
    }
    const VulkanBuffer* buffer = m_buffers[handle - 1u].get();
    return buffer != nullptr ? buffer->getBuffer() : VK_NULL_HANDLE;
  }

 private:
  VulkanAllocator* m_allocator{nullptr};
  VulkanSync* m_sync{nullptr};
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_buffers;
  eastl::vector<VulkanBufferUploadRange> m_vk_ranges;
};

struct PickTransformTask {
  uint32_t dense{0};
  glm::mat4 world{1.0f};
};

struct PickInstanceBuffer::SyncScratch {
  eastl::vector<SceneInstance::MeshStateChange> state_changes;
  eastl::vector<PickTransformTask> transform_tasks;
  eastl::vector<uint8_t> transform_changed;
};

PickInstanceBuffer::PickInstanceBuffer()
    : m_sync_scratch(eastl::make_unique<SyncScratch>()) {}

PickInstanceBuffer::~PickInstanceBuffer() { shutdownGpu(); }

void PickInstanceBuffer::markDirtyRange(uint32_t begin, uint32_t end) {
  if (begin >= end) {
    return;
  }
  for (uint32_t s = 0; s < k_gpu_slots; ++s) {
    GpuSlot& slot = m_gpu_slots[s];
    if (slot.needs_full_upload) {
      continue;
    }
    if (slot.pending_ranges.size() >= k_pending_ranges_overflow_cap) {
      slot.pending_ranges.clear();
      slot.needs_full_upload = true;
      continue;
    }
    slot.pending_ranges.push_back(PickDirtyRange{begin, end});
  }
}

void PickInstanceBuffer::markAllSlotsFullUpload() {
  for (uint32_t s = 0; s < k_gpu_slots; ++s) {
    m_gpu_slots[s].needs_full_upload = true;
    m_gpu_slots[s].pending_ranges.clear();
  }
}

void PickInstanceBuffer::setSparseIndex(EntityId id, uint32_t dense_index) {
  if (!isValid(id)) {
    return;
  }
  const size_t slot = entitySlotIndex(id);
  if (slot >= m_dense_by_entity_slot.size()) {
    m_dense_by_entity_slot.resize(slot + 1u, k_invalid_index);
  }
  m_dense_by_entity_slot[slot] = dense_index;
}

uint32_t PickInstanceBuffer::findDenseIndex(EntityId id) const {
  if (!isValid(id)) {
    return k_invalid_index;
  }
  const size_t slot = entitySlotIndex(id);
  if (slot >= m_dense_by_entity_slot.size()) {
    return k_invalid_index;
  }
  const uint32_t dense = m_dense_by_entity_slot[slot];
  if (dense == k_invalid_index || dense >= m_entity_ids.size() ||
      m_entity_ids[dense] != id) {
    return k_invalid_index;
  }
  return dense;
}

bool PickInstanceBuffer::evaluatePickableMetadata(
    SceneInstance& scene, RenderSystem* render_system, EntityId id,
    glm::mat4& out_world_matrix, AABB& out_local_bounds,
    EntityId& out_parent_id, PickColdDrawMeta& out_meta) const {
  if (!scene.isValidEntity(id) || scene.isOmittedFromDocument(id) ||
      !scene.isActiveInHierarchy(id)) {
    return false;
  }
  const MeshRendererComponent* renderer = scene.getMeshRenderer(id);
  if (renderer == nullptr || !renderer->mesh) {
    return false;
  }
  if (renderer->material ? renderer->material->usesForwardTransparentPass()
                         : renderer->alpha_mode == cgltf_alpha_mode_blend) {
    return false;
  }

  out_meta = PickColdDrawMeta{};
  if (render_system != nullptr) {
    // Resolve from the entity's unskinned MeshAsset (64B Vertex layout),
    // never from RenderDrawTable (which may hold a 96B #gpu_skinned buffer
    // or a stale mesh prior to syncSceneToRender()).
    GpuMesh* gpu_mesh = render_system->findUploadedGpuMeshByAssetId(
        renderer->mesh->runtimeId());
    if (gpu_mesh == nullptr) {
      gpu_mesh =
          render_system->findUploadedGpuMesh(renderer->mesh->getVirtualPath());
    }
    if (gpu_mesh == nullptr) {
      const std::filesystem::path& absolute_path =
          renderer->mesh->getAbsolutePath();
      if (!absolute_path.empty()) {
        gpu_mesh = render_system->findUploadedGpuMesh(
            eastl::string(absolute_path.generic_string().c_str()));
      }
    }
    if (gpu_mesh == nullptr || gpu_mesh->getVertexBuffer() == nullptr ||
        gpu_mesh->getIndexBuffer() == nullptr ||
        gpu_mesh->getIndexCount() == 0) {
      return false;
    }

    out_meta.gpu_mesh = gpu_mesh;
    out_meta.alpha_mode = renderer->alpha_mode;
    out_meta.alpha_cutoff = renderer->alpha_cutoff;
    if (renderer->material) {
      out_meta.base_color_alpha = renderer->material->getBaseColorFactor().a;
      out_meta.has_base_color_texture =
          renderer->material->hasBaseColorTexture();
      out_meta.base_color_texture =
          resolveBaseColorTexture(*render_system, *renderer);
    } else {
      out_meta.base_color_texture = render_system->getFallbackTexture();
    }
    out_meta.has_draw = true;
  }

  out_world_matrix = scene.getWorldMatrix(id);
  out_local_bounds = renderer->mesh->getLocalBounds();
  const Entity* entity = scene.getEntity(id);
  out_parent_id =
      entity != nullptr ? entity->getParentId() : k_invalid_entity_id;
  return true;
}

bool PickInstanceBuffer::evaluatePickable(
    SceneInstance& scene, RenderSystem* render_system, EntityId id,
    glm::mat4& out_world_matrix, AABB& out_local_bounds, AABB& out_world_bounds,
    EntityId& out_parent_id, PickColdDrawMeta& out_meta) const {
  if (!evaluatePickableMetadata(scene, render_system, id, out_world_matrix,
                                out_local_bounds, out_parent_id, out_meta)) {
    return false;
  }
  out_world_bounds =
      computeConservativeWorldAabb(out_local_bounds, out_world_matrix);
  return true;
}

void PickInstanceBuffer::fillPickDraw(uint32_t dense,
                                      PickOverlay::PickDraw& out_draw) const {
  const PickColdDrawMeta& meta = m_draw_meta[dense];
  out_draw = PickOverlay::PickDraw{};
  out_draw.gpu_mesh = meta.gpu_mesh;
  out_draw.world_matrix = m_world_matrices[dense];
  out_draw.entity_id = m_entity_ids[dense];
  out_draw.alpha_mode = meta.alpha_mode;
  out_draw.alpha_cutoff = meta.alpha_cutoff;
  out_draw.has_base_color_texture = meta.has_base_color_texture;
  out_draw.base_color_alpha = meta.base_color_alpha;
  out_draw.base_color_texture = meta.base_color_texture;
}

void PickInstanceBuffer::clear() {
  m_dense_by_entity_slot.clear();
  m_entity_ids.clear();
  m_parent_ids.clear();
  m_flags.clear();
  m_local_bounds.clear();
  m_world_bounds.clear();
  m_world_matrices.clear();
  m_gpu_instances.clear();
  m_draw_meta.clear();
  m_draws_cache.clear();
  m_draws_cache_dirty = false;
  m_has_synced_baseline = false;
  m_synced_scene = nullptr;
  m_synced_scene_uid = 0;
  m_synced_render_system = nullptr;
  m_synced_mesh_state_generation = 0;
  m_synced_mesh_world_generation = 0;
  m_synced_gpu_mesh_catalog_generation = 0;
  m_synced_texture_residency_generation = 0;
  markAllSlotsFullUpload();
  ++m_generation;
}

void PickInstanceBuffer::rebuild(SceneInstance& scene,
                                 RenderSystem* render_system,
                                 JobSystem* job_system) {
  scene.ensureWorldMatrices();

  m_dense_by_entity_slot.clear();
  m_entity_ids.clear();
  m_parent_ids.clear();
  m_flags.clear();
  m_local_bounds.clear();
  m_world_bounds.clear();
  m_world_matrices.clear();
  m_gpu_instances.clear();
  m_draw_meta.clear();
  m_draws_cache.clear();
  m_draws_cache_dirty = true;

  const size_t expected = scene.meshRendererCount();
  m_entity_ids.reserve(expected);
  m_parent_ids.reserve(expected);
  m_flags.reserve(expected);
  m_local_bounds.reserve(expected);
  m_world_matrices.reserve(expected);
  m_draw_meta.reserve(expected);

  // Phase 1: owner-thread metadata/residency gather (zero SceneInstance/Vulkan
  // access on worker threads).
  scene.forEachMeshRenderer(
      [&](EntityId entity_id, const MeshRendererComponent&) {
        glm::mat4 world_matrix(1.0f);
        AABB local_bounds{};
        EntityId parent_id = k_invalid_entity_id;
        PickColdDrawMeta meta{};
        if (!evaluatePickableMetadata(scene, render_system, entity_id,
                                      world_matrix, local_bounds, parent_id,
                                      meta)) {
          return;
        }
        const uint32_t dense = static_cast<uint32_t>(m_entity_ids.size());
        m_entity_ids.push_back(entity_id);
        m_parent_ids.push_back(parent_id);
        m_flags.push_back(k_pick_instance_pickable);
        m_local_bounds.push_back(local_bounds);
        m_world_matrices.push_back(world_matrix);
        m_draw_meta.push_back(meta);
        setSparseIndex(entity_id, dense);
      });

  // Phase 2: parallel conservative world AABB & PickInstanceGpu packing.
  const size_t n = m_entity_ids.size();
  m_world_bounds.resize(n);
  m_gpu_instances.resize(n);
  if (n > 0u) {
    const EntityId* entity_ids = m_entity_ids.data();
    const EntityId* parent_ids = m_parent_ids.data();
    const AABB* local_bounds = m_local_bounds.data();
    const glm::mat4* world_matrices = m_world_matrices.data();
    const PickColdDrawMeta* draw_meta = m_draw_meta.data();
    AABB* world_bounds_out = m_world_bounds.data();
    PickInstanceGpu* gpu_out = m_gpu_instances.data();

    parallelForRange(
        job_system, 0u, static_cast<uint32_t>(n),
        k_rebuild_parallel_min_grain,
        [=](uint32_t c_begin, uint32_t c_end) {
          for (uint32_t i = c_begin; i < c_end; ++i) {
            const AABB wb = computeConservativeWorldAabb(local_bounds[i],
                                                         world_matrices[i]);
            world_bounds_out[i] = wb;
            PickInstanceGpu row{};
            row.entity_id = static_cast<uint32_t>(entity_ids[i]);
            row.parent_id = static_cast<uint32_t>(parent_ids[i]);
            row.flags = k_pick_instance_pickable;
            row.draw_index = draw_meta[i].has_draw ? i : 0u;
            writeWorldAabb(row, wb);
            gpu_out[i] = row;
          }
        });
  }

  m_has_synced_baseline = true;
  m_synced_scene = &scene;
  m_synced_scene_uid = scene.instanceUid();
  m_synced_render_system = render_system;
  m_synced_mesh_state_generation = scene.meshStateGeneration();
  m_synced_mesh_world_generation = scene.meshWorldGeneration();
  m_synced_gpu_mesh_catalog_generation =
      render_system != nullptr ? render_system->gpuMeshCatalogGeneration() : 0u;
  m_synced_texture_residency_generation =
      render_system != nullptr ? render_system->textureResidencyGeneration()
                               : 0u;

  markAllSlotsFullUpload();
  ++m_generation;
}

bool PickInstanceBuffer::isSyncedWith(const SceneInstance& scene,
                                      const RenderSystem* render_system) const {
  if (!m_has_synced_baseline || m_synced_scene != &scene ||
      m_synced_scene_uid != scene.instanceUid() ||
      m_synced_render_system != render_system) {
    return false;
  }
  const uint64_t catalog_gen =
      render_system != nullptr ? render_system->gpuMeshCatalogGeneration() : 0u;
  if (catalog_gen != m_synced_gpu_mesh_catalog_generation) {
    return false;
  }
  const uint64_t tex_gen =
      render_system != nullptr ? render_system->textureResidencyGeneration()
                               : 0u;
  if (tex_gen != m_synced_texture_residency_generation) {
    return false;
  }
  return scene.meshStateGeneration() == m_synced_mesh_state_generation &&
         scene.meshWorldGeneration() == m_synced_mesh_world_generation;
}

bool PickInstanceBuffer::hasEntity(EntityId id) const {
  return findDenseIndex(id) != k_invalid_index;
}

bool PickInstanceBuffer::findEntityBounds(EntityId id,
                                          AABB& out_world_bounds) const {
  const uint32_t dense = findDenseIndex(id);
  if (dense == k_invalid_index) {
    return false;
  }
  out_world_bounds = m_world_bounds[dense];
  return true;
}

bool PickInstanceBuffer::upsertEntity(SceneInstance& scene,
                                      RenderSystem* render_system,
                                      EntityId id) {
  if (!isValid(id)) {
    return false;
  }

  glm::mat4 world_matrix(1.0f);
  AABB local_bounds{};
  AABB world_bounds{};
  EntityId parent_id = k_invalid_entity_id;
  PickColdDrawMeta meta{};
  const bool pickable =
      evaluatePickable(scene, render_system, id, world_matrix, local_bounds,
                       world_bounds, parent_id, meta);

  if (!pickable) {
    // Generation-checked removal: stale EntityId cannot evict a newer live
    // occupant sharing the same slot.
    return removeEntity(id);
  }

  const size_t slot = entitySlotIndex(id);
  const uint32_t existing_dense = slot < m_dense_by_entity_slot.size()
                                      ? m_dense_by_entity_slot[slot]
                                      : k_invalid_index;
  const bool slot_occupied =
      existing_dense != k_invalid_index && existing_dense < m_entity_ids.size();

  if (slot_occupied) {
    const uint32_t dense = existing_dense;
    PickInstanceGpu row{};
    row.entity_id = static_cast<uint32_t>(id);
    row.parent_id = static_cast<uint32_t>(parent_id);
    row.flags = k_pick_instance_pickable;
    row.draw_index = meta.has_draw ? dense : 0u;
    writeWorldAabb(row, world_bounds);

    const bool identity_changed = (m_entity_ids[dense] != id);
    const bool gpu_changed =
        identity_changed || !sameGpuRow(m_gpu_instances[dense], row);
    const bool matrix_changed =
        !sameMatrixExact(m_world_matrices[dense], world_matrix);
    const bool meta_changed = !sameDrawMeta(m_draw_meta[dense], meta);
    if (!gpu_changed && !matrix_changed && !meta_changed) {
      return false;
    }

    m_entity_ids[dense] = id;
    m_parent_ids[dense] = parent_id;
    m_flags[dense] = k_pick_instance_pickable;
    m_local_bounds[dense] = local_bounds;
    m_world_bounds[dense] = world_bounds;
    m_world_matrices[dense] = world_matrix;
    m_gpu_instances[dense] = row;
    m_draw_meta[dense] = meta;
    m_draws_cache_dirty = true;
    if (gpu_changed) {
      markDirtyRange(dense, dense + 1u);
    }
    ++m_generation;
    return true;
  }

  const uint32_t dense = static_cast<uint32_t>(m_entity_ids.size());
  PickInstanceGpu row{};
  row.entity_id = static_cast<uint32_t>(id);
  row.parent_id = static_cast<uint32_t>(parent_id);
  row.flags = k_pick_instance_pickable;
  row.draw_index = meta.has_draw ? dense : 0u;
  writeWorldAabb(row, world_bounds);

  m_entity_ids.push_back(id);
  m_parent_ids.push_back(parent_id);
  m_flags.push_back(k_pick_instance_pickable);
  m_local_bounds.push_back(local_bounds);
  m_world_bounds.push_back(world_bounds);
  m_world_matrices.push_back(world_matrix);
  m_gpu_instances.push_back(row);
  m_draw_meta.push_back(meta);
  setSparseIndex(id, dense);
  m_draws_cache_dirty = true;
  markDirtyRange(dense, dense + 1u);
  ++m_generation;
  return true;
}

bool PickInstanceBuffer::patchEntityTransform(SceneInstance& scene,
                                              EntityId id) {
  if (findDenseIndex(id) == k_invalid_index) {
    return false;
  }
  return patchEntityTransform(id, scene.getWorldMatrix(id));
}

bool PickInstanceBuffer::patchEntityTransform(EntityId id,
                                              const glm::mat4& world_matrix) {
  const uint32_t dense = findDenseIndex(id);
  if (dense == k_invalid_index) {
    return false;
  }
  if (sameMatrixExact(m_world_matrices[dense], world_matrix)) {
    return false;
  }
  const AABB world_bounds =
      computeConservativeWorldAabb(m_local_bounds[dense], world_matrix);
  m_world_matrices[dense] = world_matrix;
  m_world_bounds[dense] = world_bounds;
  writeWorldAabb(m_gpu_instances[dense], world_bounds);
  m_draws_cache_dirty = true;
  markDirtyRange(dense, dense + 1u);
  ++m_generation;
  return true;
}

bool PickInstanceBuffer::removeEntity(EntityId id) {
  const uint32_t dense = findDenseIndex(id);
  if (dense == k_invalid_index) {
    return false;
  }
  const size_t slot = entitySlotIndex(id);
  const size_t last = m_entity_ids.size() - 1u;
  swapRemoveAt(m_entity_ids, dense, last);
  swapRemoveAt(m_parent_ids, dense, last);
  swapRemoveAt(m_flags, dense, last);
  swapRemoveAt(m_local_bounds, dense, last);
  swapRemoveAt(m_world_bounds, dense, last);
  swapRemoveAt(m_world_matrices, dense, last);
  swapRemoveAt(m_gpu_instances, dense, last);
  swapRemoveAt(m_draw_meta, dense, last);
  m_dense_by_entity_slot[slot] = k_invalid_index;

  if (dense != last) {
    m_gpu_instances[dense].draw_index =
        m_draw_meta[dense].has_draw ? dense : 0u;
    setSparseIndex(m_entity_ids[dense], dense);
    markDirtyRange(dense, dense + 1u);
  }
  m_draws_cache_dirty = true;
  ++m_generation;
  return true;
}

bool PickInstanceBuffer::refreshTextures(SceneInstance& scene,
                                         RenderSystem& render_system) {
  bool any_changed = false;
  VulkanTexture* fallback = render_system.getFallbackTexture();
  const size_t n = m_entity_ids.size();
  for (size_t i = 0; i < n; ++i) {
    PickColdDrawMeta& meta = m_draw_meta[i];
    if (!meta.has_draw || !meta.has_base_color_texture) {
      continue;
    }
    const MeshRendererComponent* renderer =
        scene.getMeshRenderer(m_entity_ids[i]);
    if (renderer == nullptr || !renderer->material) {
      continue;
    }
    const eastl::shared_ptr<Texture2DAsset>& texture_asset =
        renderer->material->getBaseColorTextureAsset();
    if (!texture_asset) {
      continue;
    }
    VulkanTexture* uploaded =
        render_system.ensureTextureUploaded(texture_asset.get());
    VulkanTexture* next = uploaded;
    if (next == nullptr) {
      next = (meta.base_color_texture != nullptr &&
              meta.base_color_texture != fallback)
                 ? meta.base_color_texture
                 : fallback;
    }
    if (next != meta.base_color_texture) {
      meta.base_color_texture = next;
      any_changed = true;
    }
  }
  if (any_changed) {
    m_draws_cache_dirty = true;
    ++m_generation;
  }
  return any_changed;
}

void PickInstanceBuffer::patchEntityTransformsBatch(
    SceneInstance& scene, const eastl::vector<EntityId>& ids,
    JobSystem* job_system) {
  eastl::vector<PickTransformTask>& tasks = m_sync_scratch->transform_tasks;
  eastl::vector<uint8_t>& changed = m_sync_scratch->transform_changed;
  tasks.clear();
  if (tasks.capacity() < ids.size()) {
    tasks.reserve(ids.size());
  }

  // `ids` is already sorted and deduplicated by EntityId, so every resolved
  // `dense` index is strictly unique.
  for (EntityId id : ids) {
    const uint32_t dense = findDenseIndex(id);
    if (dense == k_invalid_index) {
      continue;
    }
    tasks.push_back(PickTransformTask{dense, scene.getWorldMatrix(id)});
  }

  const uint32_t task_count = static_cast<uint32_t>(tasks.size());
  if (task_count == 0u) {
    return;
  }
  if (changed.size() < task_count) {
    changed.resize(task_count);
  }

  const PickTransformTask* task_ptr = tasks.data();
  const AABB* local_bounds = m_local_bounds.data();
  glm::mat4* world_matrices = m_world_matrices.data();
  AABB* world_bounds_out = m_world_bounds.data();
  PickInstanceGpu* gpu_out = m_gpu_instances.data();
  uint8_t* changed_out = changed.data();

  parallelForRange(
      job_system, 0u, task_count, k_patch_parallel_min_grain,
      [=](uint32_t c_begin, uint32_t c_end) {
        for (uint32_t k = c_begin; k < c_end; ++k) {
          const uint32_t dense = task_ptr[k].dense;
          const glm::mat4& world = task_ptr[k].world;
          if (sameMatrixExact(world_matrices[dense], world)) {
            changed_out[k] = 0u;
            continue;
          }
          const AABB wb =
              computeConservativeWorldAabb(local_bounds[dense], world);
          world_matrices[dense] = world;
          world_bounds_out[dense] = wb;
          writeWorldAabb(gpu_out[dense], wb);
          changed_out[k] = 1u;
        }
      });

  for (uint32_t k = 0u; k < task_count; ++k) {
    if (changed[k] == 0u) {
      continue;
    }
    const uint32_t dense = tasks[k].dense;
    markDirtyRange(dense, dense + 1u);
    m_draws_cache_dirty = true;
    ++m_generation;
  }
}

PickSyncMode PickInstanceBuffer::syncIncremental(SceneInstance& scene,
                                                 RenderSystem* render_system,
                                                 JobSystem* job_system) {
  scene.ensureWorldMatrices();

  const uint64_t catalog_gen =
      render_system != nullptr ? render_system->gpuMeshCatalogGeneration() : 0u;
  if (!m_has_synced_baseline || m_synced_scene != &scene ||
      m_synced_scene_uid != scene.instanceUid() ||
      m_synced_render_system != render_system ||
      catalog_gen != m_synced_gpu_mesh_catalog_generation) {
    rebuild(scene, render_system, job_system);
    return PickSyncMode::FullRebuild;
  }

  const uint64_t tex_gen =
      render_system != nullptr ? render_system->textureResidencyGeneration()
                               : 0u;
  bool textures_changed = false;
  if (tex_gen != m_synced_texture_residency_generation) {
    if (render_system != nullptr) {
      textures_changed = refreshTextures(scene, *render_system);
    }
    m_synced_texture_residency_generation = tex_gen;
  }

  const uint64_t cur_state_gen = scene.meshStateGeneration();
  const uint64_t cur_world_gen = scene.meshWorldGeneration();
  if (cur_state_gen == m_synced_mesh_state_generation &&
      cur_world_gen == m_synced_mesh_world_generation) {
    return textures_changed ? PickSyncMode::IncrementalPatch
                            : PickSyncMode::UpToDate;
  }

  eastl::vector<SceneInstance::MeshStateChange>& state_changes =
      m_sync_scratch->state_changes;
  state_changes.clear();
  m_world_changes_scratch.clear();
  const bool state_ok =
      cur_state_gen == m_synced_mesh_state_generation ||
      scene.collectMeshStateChangesSince(m_synced_mesh_state_generation,
                                         state_changes);
  const bool world_ok =
      cur_world_gen == m_synced_mesh_world_generation ||
      scene.collectMeshWorldChangesSince(m_synced_mesh_world_generation,
                                         m_world_changes_scratch);
  if (!state_ok || !world_ok) {
    rebuild(scene, render_system, job_system);
    return PickSyncMode::FullRebuild;
  }

  const size_t total_events =
      state_changes.size() + m_world_changes_scratch.size();
  if (m_entity_ids.size() > 128u && total_events * 2u > m_entity_ids.size()) {
    rebuild(scene, render_system, job_system);
    return PickSyncMode::FullRebuild;
  }

  for (const SceneInstance::MeshStateChange& change : state_changes) {
    if (change.kind == SceneInstance::MeshStateChangeKind::Remove) {
      removeEntity(change.id);
    } else {
      upsertEntity(scene, render_system, change.id);
    }
  }

  if (m_world_changes_scratch.size() > 1u) {
    eastl::sort(m_world_changes_scratch.begin(), m_world_changes_scratch.end());
    m_world_changes_scratch.erase(
        eastl::unique(m_world_changes_scratch.begin(),
                      m_world_changes_scratch.end()),
        m_world_changes_scratch.end());
  }
  if (m_world_changes_scratch.size() >=
          static_cast<size_t>(k_patch_parallel_min_grain) * 2u &&
      job_system != nullptr &&
      job_system->canDispatchParallel(
          static_cast<uint32_t>(m_world_changes_scratch.size()),
          k_patch_parallel_min_grain)) {
    patchEntityTransformsBatch(scene, m_world_changes_scratch, job_system);
  } else {
    for (EntityId id : m_world_changes_scratch) {
      patchEntityTransform(scene, id);
    }
  }

  m_synced_mesh_state_generation = cur_state_gen;
  m_synced_mesh_world_generation = cur_world_gen;
  return PickSyncMode::IncrementalPatch;
}

void PickInstanceBuffer::extractPickDrawsForEntities(
    const eastl::vector<EntityId>& entity_ids,
    eastl::vector<PickOverlay::PickDraw>& out) const {
  out.clear();
  out.reserve(entity_ids.size());
  for (EntityId id : entity_ids) {
    const uint32_t dense = findDenseIndex(id);
    if (dense == k_invalid_index || !m_draw_meta[dense].has_draw) {
      continue;
    }
    PickOverlay::PickDraw draw{};
    fillPickDraw(dense, draw);
    out.push_back(draw);
  }
}

const eastl::vector<PickOverlay::PickDraw>& PickInstanceBuffer::pickDraws()
    const {
  if (m_draws_cache_dirty) {
    m_draws_cache.clear();
    const size_t n = m_entity_ids.size();
    m_draws_cache.reserve(n);
    for (uint32_t i = 0; i < static_cast<uint32_t>(n); ++i) {
      if (!m_draw_meta[i].has_draw) {
        continue;
      }
      PickOverlay::PickDraw draw{};
      fillPickDraw(i, draw);
      m_draws_cache.push_back(draw);
    }
    m_draws_cache_dirty = false;
  }
  return m_draws_cache;
}

eastl::vector<PickDirtyRange> PickInstanceBuffer::coalesceDirtyRanges(
    const eastl::vector<PickDirtyRange>& raw_ranges, uint32_t instance_count,
    bool& out_force_full_upload) {
  out_force_full_upload = false;
  eastl::vector<PickDirtyRange> filtered;
  if (instance_count == 0 || raw_ranges.empty()) {
    return filtered;
  }
  filtered.reserve(raw_ranges.size());
  for (const PickDirtyRange& raw : raw_ranges) {
    const uint32_t begin = raw.begin;
    const uint32_t end = std::min(raw.end, instance_count);
    if (begin < instance_count && begin < end) {
      filtered.push_back(PickDirtyRange{begin, end});
    }
  }
  if (filtered.empty()) {
    return filtered;
  }
  eastl::sort(filtered.begin(), filtered.end(),
              [](const PickDirtyRange& a, const PickDirtyRange& b) {
                return (a.begin != b.begin) ? (a.begin < b.begin)
                                            : (a.end < b.end);
              });

  eastl::vector<PickDirtyRange> merged;
  merged.reserve(filtered.size());
  merged.push_back(filtered[0]);
  for (size_t i = 1; i < filtered.size(); ++i) {
    PickDirtyRange& cur = merged.back();
    const PickDirtyRange& next = filtered[i];
    if (next.begin <= cur.end + k_dirty_range_merge_gap) {
      cur.end = std::max(cur.end, next.end);
    } else {
      merged.push_back(next);
    }
  }

  size_t dirty_instances = 0;
  for (const PickDirtyRange& r : merged) {
    dirty_instances += static_cast<size_t>(r.end - r.begin);
  }
  if (dirty_instances * 2u >= static_cast<size_t>(instance_count) ||
      merged.size() > k_max_patch_ranges) {
    out_force_full_upload = true;
    merged.clear();
    merged.push_back(PickDirtyRange{0u, instance_count});
  }
  return merged;
}

void PickInstanceBuffer::reclaimRetiredBuffers(IPickGpuSink& sink) {
  size_t i = 0;
  while (i < m_retired_buffers.size()) {
    const RetiredGpuBuffer entry = m_retired_buffers[i];
    if (sink.isTimelineReached(entry.retire_after_timeline)) {
      sink.destroyBuffer(entry.handle);
      ++m_upload_stats.reclaimed_buffers;
      m_retired_buffers[i] = m_retired_buffers.back();
      m_retired_buffers.pop_back();
    } else {
      ++i;
    }
  }
}

void PickInstanceBuffer::syncGpuWithSink(IPickGpuSink& sink) {
  reclaimRetiredBuffers(sink);

  const uint32_t instance_count = static_cast<uint32_t>(m_gpu_instances.size());
  if (instance_count == 0) {
    for (uint32_t s = 0; s < k_gpu_slots; ++s) {
      GpuSlot& slot = m_gpu_slots[s];
      if (slot.buffer_handle != 0) {
        if (slot.in_flight_timeline != 0 &&
            !sink.isTimelineReached(slot.in_flight_timeline)) {
          m_retired_buffers.push_back(
              RetiredGpuBuffer{slot.buffer_handle, slot.in_flight_timeline});
          ++m_upload_stats.retired_buffers;
        } else {
          sink.destroyBuffer(slot.buffer_handle);
        }
      }
      slot = GpuSlot{};
    }
    m_upload_stats.last_uploaded_bytes = 0;
    m_upload_stats.last_uploaded_ranges = 0;
    m_upload_stats.active_slot = m_active_slot;
    m_upload_stats.active_capacity = 0;
    return;
  }

  GpuSlot& active = m_gpu_slots[m_active_slot];
  bool active_force_full = active.needs_full_upload ||
                           active.uploaded_count == 0 ||
                           active.buffer_handle == 0 ||
                           active.capacity_instances < instance_count;
  eastl::vector<PickDirtyRange> active_coalesced;
  if (!active_force_full && !active.pending_ranges.empty()) {
    active_coalesced = coalesceDirtyRanges(active.pending_ranges,
                                           instance_count, active_force_full);
  }
  const bool needs_write = active_force_full || !active_coalesced.empty();
  if (!needs_write) {
    active.uploaded_count = instance_count;
    active.pending_ranges.clear();
    active.needs_full_upload = false;
    ++m_upload_stats.noop_uploads;
    m_upload_stats.last_uploaded_bytes = 0;
    m_upload_stats.last_uploaded_ranges = 0;
    m_upload_stats.active_slot = m_active_slot;
    m_upload_stats.active_capacity = active.capacity_instances;
    return;
  }

  // If the currently active slot is still being read by GPU broad-phase,
  // switch to the alternate slot so we never overwrite an in-flight buffer.
  if (active.buffer_handle != 0 && active.in_flight_timeline != 0 &&
      !sink.isTimelineReached(active.in_flight_timeline)) {
    m_active_slot = (m_active_slot + 1u) % k_gpu_slots;
    ++m_upload_stats.slot_switches;
    GpuSlot& next = m_gpu_slots[m_active_slot];
    if (next.buffer_handle != 0 && next.in_flight_timeline != 0 &&
        !sink.isTimelineReached(next.in_flight_timeline)) {
      sink.waitTimeline(next.in_flight_timeline);
      next.in_flight_timeline = 0;
    }
  }

  GpuSlot& slot = m_gpu_slots[m_active_slot];
  const bool need_grow =
      (slot.buffer_handle == 0 || slot.capacity_instances < instance_count);
  const bool allow_shrink =
      slot.needs_full_upload &&
      slot.capacity_instances >= k_shrink_min_capacity &&
      instance_count * 4u < slot.capacity_instances;

  if (need_grow || allow_shrink) {
    const uint32_t new_capacity =
        need_grow
            ? std::max<uint32_t>(
                  instance_count,
                  std::max<uint32_t>(k_min_gpu_capacity,
                                     slot.capacity_instances * 2u))
            : std::max<uint32_t>(instance_count, k_min_gpu_capacity);
    if (slot.buffer_handle != 0) {
      if (slot.in_flight_timeline != 0 &&
          !sink.isTimelineReached(slot.in_flight_timeline)) {
        m_retired_buffers.push_back(
            RetiredGpuBuffer{slot.buffer_handle, slot.in_flight_timeline});
        ++m_upload_stats.retired_buffers;
      } else {
        sink.destroyBuffer(slot.buffer_handle);
      }
    }
    slot.buffer_handle = sink.createBuffer(
        static_cast<size_t>(new_capacity) * sizeof(PickInstanceGpu));
    if (slot.buffer_handle == 0) {
      slot = GpuSlot{};
      m_upload_stats.last_uploaded_bytes = 0;
      m_upload_stats.last_uploaded_ranges = 0;
      m_upload_stats.active_slot = m_active_slot;
      m_upload_stats.active_capacity = 0;
      return;
    }
    slot.capacity_instances = new_capacity;
    slot.uploaded_count = 0;
    slot.in_flight_timeline = 0;
    slot.needs_full_upload = true;
    slot.pending_ranges.clear();
    ++m_upload_stats.reallocations;
  }

  bool force_full = slot.needs_full_upload || slot.uploaded_count == 0;
  eastl::vector<PickDirtyRange> coalesced;
  if (!force_full) {
    coalesced =
        coalesceDirtyRanges(slot.pending_ranges, instance_count, force_full);
  }

  if (force_full) {
    const size_t byte_size =
        static_cast<size_t>(instance_count) * sizeof(PickInstanceGpu);
    const PickGpuUploadRange full_range{0u, m_gpu_instances.data(), byte_size};
    sink.uploadRanges(slot.buffer_handle, &full_range, 1u);
    ++m_upload_stats.full_uploads;
    m_upload_stats.last_uploaded_bytes = byte_size;
    m_upload_stats.last_uploaded_ranges = 1u;
  } else if (!coalesced.empty()) {
    eastl::vector<PickGpuUploadRange> upload_ranges;
    upload_ranges.reserve(coalesced.size());
    size_t total_bytes = 0;
    for (const PickDirtyRange& r : coalesced) {
      const size_t offset =
          static_cast<size_t>(r.begin) * sizeof(PickInstanceGpu);
      const size_t size =
          static_cast<size_t>(r.end - r.begin) * sizeof(PickInstanceGpu);
      upload_ranges.push_back(
          PickGpuUploadRange{offset, m_gpu_instances.data() + r.begin, size});
      total_bytes += size;
    }
    sink.uploadRanges(slot.buffer_handle, upload_ranges.data(),
                      upload_ranges.size());
    ++m_upload_stats.partial_uploads;
    m_upload_stats.last_uploaded_bytes = total_bytes;
    m_upload_stats.last_uploaded_ranges = upload_ranges.size();
  } else {
    ++m_upload_stats.noop_uploads;
    m_upload_stats.last_uploaded_bytes = 0;
    m_upload_stats.last_uploaded_ranges = 0;
  }

  slot.uploaded_count = instance_count;
  slot.needs_full_upload = false;
  slot.pending_ranges.clear();
  m_upload_stats.active_slot = m_active_slot;
  m_upload_stats.active_capacity = slot.capacity_instances;
}

void PickInstanceBuffer::shutdownGpuWithSink(IPickGpuSink& sink) {
  for (uint32_t s = 0; s < k_gpu_slots; ++s) {
    GpuSlot& slot = m_gpu_slots[s];
    if (slot.buffer_handle != 0) {
      if (slot.in_flight_timeline != 0 &&
          !sink.isTimelineReached(slot.in_flight_timeline)) {
        sink.waitTimeline(slot.in_flight_timeline);
      }
      sink.destroyBuffer(slot.buffer_handle);
    }
    slot = GpuSlot{};
  }
  for (const RetiredGpuBuffer& entry : m_retired_buffers) {
    if (entry.handle != 0) {
      if (entry.retire_after_timeline != 0 &&
          !sink.isTimelineReached(entry.retire_after_timeline)) {
        sink.waitTimeline(entry.retire_after_timeline);
      }
      sink.destroyBuffer(entry.handle);
      ++m_upload_stats.reclaimed_buffers;
    }
  }
  m_retired_buffers.clear();
  m_active_slot = 0;
  m_upload_stats.active_slot = 0;
  m_upload_stats.active_capacity = 0;
}

void PickInstanceBuffer::reclaimGpu(VulkanSync* sync) {
  if (!m_vk_sink || m_retired_buffers.empty()) {
    return;
  }
  m_vk_sink->setSync(sync);
  reclaimRetiredBuffers(*m_vk_sink);
}

void PickInstanceBuffer::uploadToGpu(VulkanAllocator* alloc, VulkanSync* sync) {
  if (alloc == nullptr) {
    return;
  }
  if (!m_vk_sink) {
    m_vk_sink = eastl::make_unique<VulkanPickGpuSink>();
  }
  m_vk_sink->bind(alloc, sync);
  syncGpuWithSink(*m_vk_sink);
}

void PickInstanceBuffer::shutdownGpu(VulkanSync* sync) {
  if (!m_vk_sink) {
    return;
  }
  m_vk_sink->bind(nullptr, sync);
  shutdownGpuWithSink(*m_vk_sink);
}

void PickInstanceBuffer::notifyGpuReadSubmitted(uint64_t timeline_value) {
  if (timeline_value == 0) {
    return;
  }
  GpuSlot& slot = m_gpu_slots[m_active_slot];
  if (timeline_value > slot.in_flight_timeline) {
    slot.in_flight_timeline = timeline_value;
  }
}

VkBuffer PickInstanceBuffer::gpuBuffer() const {
  if (!m_vk_sink) {
    return VK_NULL_HANDLE;
  }
  return m_vk_sink->vkBufferHandle(m_gpu_slots[m_active_slot].buffer_handle);
}

}  // namespace Blunder
