#include "runtime/function/render/render_draw_table.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/mat3x3.hpp>

#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/render_bounds_math.h"

namespace Blunder {
namespace {

bool sameMatrix(const glm::mat4& a, const glm::mat4& b) {
  const float* pa = &a[0][0];
  const float* pb = &b[0][0];
  for (int i = 0; i < 16; ++i) {
    const float x = pa[i];
    const float y = pb[i];
    if (x != y) {
      if (std::isnan(x) && std::isnan(y)) {
        continue;
      }
      return false;
    }
  }
  return true;
}

bool sameBonePalette(const eastl::vector<glm::mat4>& a,
                     const eastl::vector<glm::mat4>& b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (!sameMatrix(a[i], b[i])) {
      return false;
    }
  }
  return true;
}

template <typename T>
void swapRemoveAt(eastl::vector<T>& vec, size_t index, size_t last) {
  if (index != last) {
    vec[index] = eastl::move(vec[last]);
  }
  vec.pop_back();
}

void appendForwardDrawFromBucket(const ForwardDrawBucketSoA& bucket,
                                 size_t index, bool include_bone_palette,
                                 eastl::vector<ForwardOpaqueDraw>& out) {
  GpuMesh* gpu_mesh = bucket.gpu_meshes[index];
  if (gpu_mesh == nullptr) {
    return;
  }
  VulkanBuffer* vertex_buffer = gpu_mesh->getVertexBuffer();
  VulkanBuffer* index_buffer = gpu_mesh->getIndexBuffer();
  const uint32_t index_count = gpu_mesh->getIndexCount();
  if (vertex_buffer == nullptr || index_buffer == nullptr || index_count == 0) {
    return;
  }

  const glm::mat4& model = bucket.models[index];
  const RenderDrawKey& key = bucket.draw_keys[index];
  const RenderDrawTextures& tex = bucket.textures[index];

  ForwardOpaqueDraw draw{};
  draw.slot_index = bucket.slot_indices[index];
  draw.vertex_buffer = vertex_buffer;
  draw.index_buffer = index_buffer;
  draw.index_count = index_count;
  draw.model = model;
  const glm::mat3 model3(model);
  const float det = glm::determinant(model3);
  draw.normal_matrix = std::fabs(det) > 1e-12f
                           ? glm::mat4(glm::transpose(glm::inverse(model3)))
                           : glm::mat4(1.0f);
  draw.material = bucket.materials[index].get();
  draw.base_color_texture = tex.base_color;
  draw.metallic_roughness_texture = tex.metallic_roughness;
  draw.normal_texture = tex.normal;
  draw.occlusion_texture = tex.occlusion;
  draw.alpha_cutoff = key.alpha_cutoff;
  draw.alpha_mode = static_cast<cgltf_alpha_mode>(key.alpha_mode);
  draw.double_sided = (key.flags & k_draw_flag_double_sided) != 0u;
  draw.entity_id = bucket.entity_ids[index];
  if (include_bone_palette && !bucket.bone_palettes[index].empty()) {
    draw.gpu_bone_palette = bucket.bone_palettes[index];
  }
  out.push_back(eastl::move(draw));
}

void pushForwardRow(ForwardDrawBucketSoA& bucket, GpuMesh* gpu_mesh,
                    eastl::shared_ptr<MaterialAsset> material,
                    const RenderDrawTextures& textures, const glm::mat4& model,
                    const RenderDrawKey& key, uint32_t slot_index,
                    eastl::vector<glm::mat4> gpu_bone_palette,
                    EntityId entity_id, const AABB* local_bounds) {
  const AABB local = local_bounds != nullptr ? *local_bounds : AABB{};
  const AABB world = (key.flags & k_draw_flag_has_bounds) != 0u
                         ? computeConservativeWorldAabb(local, model)
                         : AABB{};
  bucket.models.push_back(model);
  bucket.local_bounds.push_back(local);
  bucket.world_bounds.push_back(world);
  bucket.gpu_meshes.push_back(gpu_mesh);
  bucket.entity_ids.push_back(entity_id);
  bucket.slot_indices.push_back(slot_index);
  bucket.draw_keys.push_back(key);
  bucket.textures.push_back(textures);
  bucket.materials.push_back(eastl::move(material));
  bucket.bone_palettes.push_back(eastl::move(gpu_bone_palette));
}

}  // namespace

void ForwardDrawBucketSoA::clear() {
  models.clear();
  local_bounds.clear();
  world_bounds.clear();
  gpu_meshes.clear();
  entity_ids.clear();
  slot_indices.clear();
  draw_keys.clear();
  textures.clear();
  materials.clear();
  bone_palettes.clear();
}

void ForwardDrawBucketSoA::reserve(size_t count) {
  if (count <= entity_ids.capacity()) {
    return;
  }
  models.reserve(count);
  local_bounds.reserve(count);
  world_bounds.reserve(count);
  gpu_meshes.reserve(count);
  entity_ids.reserve(count);
  slot_indices.reserve(count);
  draw_keys.reserve(count);
  textures.reserve(count);
  materials.reserve(count);
  bone_palettes.reserve(count);
}

void GpuDrivenDrawBucketSoA::clear() {
  models.clear();
  local_bounds.clear();
  world_bounds.clear();
  gpu_meshes.clear();
  entity_ids.clear();
  receiver_ids.clear();
  draw_keys.clear();
  textures.clear();
  materials.clear();
}

void GpuDrivenDrawBucketSoA::reserve(size_t count) {
  if (count <= entity_ids.capacity()) {
    return;
  }
  models.reserve(count);
  local_bounds.reserve(count);
  world_bounds.reserve(count);
  gpu_meshes.reserve(count);
  entity_ids.reserve(count);
  receiver_ids.reserve(count);
  draw_keys.reserve(count);
  textures.reserve(count);
  materials.reserve(count);
}

void RenderDrawTable::setSlot(EntityId entity_id, DrawBucket bucket,
                              uint32_t dense_index) {
  if (!isValid(entity_id)) {
    return;
  }
  const size_t slot_idx = entitySlotIndex(entity_id);
  if (slot_idx >= m_entity_to_slot.size()) {
    m_entity_to_slot.resize(slot_idx + 1u);
  }
  m_entity_to_slot[slot_idx] = RenderDrawSlot{bucket, dense_index, entity_id};
}

void RenderDrawTable::clearSlot(EntityId entity_id) {
  if (!isValid(entity_id)) {
    return;
  }
  const size_t slot_idx = entitySlotIndex(entity_id);
  if (slot_idx < m_entity_to_slot.size() &&
      m_entity_to_slot[slot_idx].entity_id == entity_id) {
    m_entity_to_slot[slot_idx] = RenderDrawSlot{};
  }
}

void RenderDrawTable::evictSlotIfOccupied(EntityId entity_id) {
  if (!isValid(entity_id)) {
    return;
  }
  const size_t slot_idx = entitySlotIndex(entity_id);
  if (slot_idx < m_entity_to_slot.size() &&
      m_entity_to_slot[slot_idx].bucket != DrawBucket::None) {
    remove(m_entity_to_slot[slot_idx].entity_id);
  }
}

void RenderDrawTable::renumberForwardSlots() {
  const size_t opaque_n = m_opaque.size();
  for (size_t i = 0; i < opaque_n; ++i) {
    m_opaque.slot_indices[i] = static_cast<uint32_t>(i);
  }
  const uint32_t base = static_cast<uint32_t>(opaque_n);
  const size_t trans_n = m_transparent.size();
  for (size_t i = 0; i < trans_n; ++i) {
    m_transparent.slot_indices[i] = base + static_cast<uint32_t>(i);
  }
}

bool RenderDrawTable::addOpaque(
    GpuMesh* gpu_mesh, eastl::shared_ptr<MaterialAsset> material,
    const RenderDrawTextures& textures, const glm::mat4& model,
    float alpha_cutoff, cgltf_alpha_mode alpha_mode, bool double_sided,
    eastl::vector<glm::mat4> gpu_bone_palette, EntityId entity_id,
    const AABB* local_bounds) {
  evictSlotIfOccupied(entity_id);

  RenderDrawKey key{};
  key.alpha_cutoff = alpha_cutoff;
  key.alpha_mode = static_cast<uint8_t>(alpha_mode);
  if (double_sided) {
    key.flags |= k_draw_flag_double_sided;
  }
  if (local_bounds != nullptr) {
    key.flags |= k_draw_flag_has_bounds;
  }
  if (!gpu_bone_palette.empty()) {
    key.flags |= k_draw_flag_skinned;
  }

  const uint32_t dense = static_cast<uint32_t>(m_opaque.size());
  pushForwardRow(m_opaque, gpu_mesh, eastl::move(material), textures, model,
                 key, dense, eastl::move(gpu_bone_palette), entity_id,
                 local_bounds);
  setSlot(entity_id, DrawBucket::Opaque, dense);
  if (!m_transparent.empty()) {
    renumberForwardSlots();
  }
  return true;
}

bool RenderDrawTable::addTransparent(
    GpuMesh* gpu_mesh, eastl::shared_ptr<MaterialAsset> material,
    const RenderDrawTextures& textures, const glm::mat4& model,
    float alpha_cutoff, bool double_sided,
    eastl::vector<glm::mat4> gpu_bone_palette, EntityId entity_id,
    const AABB* local_bounds) {
  evictSlotIfOccupied(entity_id);

  RenderDrawKey key{};
  key.alpha_cutoff = alpha_cutoff;
  key.alpha_mode = static_cast<uint8_t>(cgltf_alpha_mode_blend);
  key.flags |= k_draw_flag_transparent;
  if (double_sided) {
    key.flags |= k_draw_flag_double_sided;
  }
  if (local_bounds != nullptr) {
    key.flags |= k_draw_flag_has_bounds;
  }
  if (!gpu_bone_palette.empty()) {
    key.flags |= k_draw_flag_skinned;
  }

  const uint32_t dense = static_cast<uint32_t>(m_transparent.size());
  const uint32_t slot_index = static_cast<uint32_t>(m_opaque.size()) + dense;
  pushForwardRow(m_transparent, gpu_mesh, eastl::move(material), textures,
                 model, key, slot_index, eastl::move(gpu_bone_palette),
                 entity_id, local_bounds);
  setSlot(entity_id, DrawBucket::Transparent, dense);
  return true;
}

bool RenderDrawTable::addGpuDriven(
    GpuMesh* gpu_mesh, eastl::shared_ptr<MaterialAsset> material,
    const RenderDrawTextures& textures, const glm::mat4& model,
    float alpha_cutoff, cgltf_alpha_mode alpha_mode, bool double_sided,
    EntityId entity_id, const AABB* local_bounds, uint32_t receiver_id) {
  evictSlotIfOccupied(entity_id);

  RenderDrawKey key{};
  key.alpha_cutoff = alpha_cutoff;
  key.alpha_mode = static_cast<uint8_t>(alpha_mode);
  if (double_sided) {
    key.flags |= k_draw_flag_double_sided;
  }
  if (local_bounds != nullptr) {
    key.flags |= k_draw_flag_has_bounds;
  }

  const AABB local = local_bounds != nullptr ? *local_bounds : AABB{};
  const AABB world = local_bounds != nullptr
                         ? computeConservativeWorldAabb(local, model)
                         : AABB{};
  const uint32_t dense = static_cast<uint32_t>(m_gpu_driven.size());
  m_gpu_driven.models.push_back(model);
  m_gpu_driven.local_bounds.push_back(local);
  m_gpu_driven.world_bounds.push_back(world);
  m_gpu_driven.gpu_meshes.push_back(gpu_mesh);
  m_gpu_driven.entity_ids.push_back(entity_id);
  m_gpu_driven.receiver_ids.push_back(receiver_id);
  m_gpu_driven.draw_keys.push_back(key);
  m_gpu_driven.textures.push_back(textures);
  m_gpu_driven.materials.push_back(eastl::move(material));

  setSlot(entity_id, DrawBucket::GpuDriven, dense);
  m_gpu_driven_compat_dirty = true;
  return true;
}

bool RenderDrawTable::removeForwardIndex(DrawBucket bucket,
                                         uint32_t dense_index) {
  ForwardDrawBucketSoA& target =
      (bucket == DrawBucket::Opaque) ? m_opaque : m_transparent;
  const size_t last = target.size() - 1u;
  swapRemoveAt(target.models, dense_index, last);
  swapRemoveAt(target.local_bounds, dense_index, last);
  swapRemoveAt(target.world_bounds, dense_index, last);
  swapRemoveAt(target.gpu_meshes, dense_index, last);
  swapRemoveAt(target.entity_ids, dense_index, last);
  swapRemoveAt(target.slot_indices, dense_index, last);
  swapRemoveAt(target.draw_keys, dense_index, last);
  swapRemoveAt(target.textures, dense_index, last);
  swapRemoveAt(target.materials, dense_index, last);
  swapRemoveAt(target.bone_palettes, dense_index, last);
  if (dense_index != last) {
    const EntityId moved_id = target.entity_ids[dense_index];
    if (isValid(moved_id)) {
      setSlot(moved_id, bucket, dense_index);
    }
  }
  renumberForwardSlots();
  return true;
}

bool RenderDrawTable::remove(EntityId entity_id) {
  if (!isValid(entity_id)) {
    return false;
  }
  const size_t slot_idx = entitySlotIndex(entity_id);
  if (slot_idx >= m_entity_to_slot.size()) {
    return false;
  }
  const RenderDrawSlot slot = m_entity_to_slot[slot_idx];
  if (slot.bucket == DrawBucket::None || slot.entity_id != entity_id) {
    return false;
  }
  m_entity_to_slot[slot_idx] = RenderDrawSlot{};

  if (slot.bucket == DrawBucket::GpuDriven) {
    const size_t last = m_gpu_driven.size() - 1u;
    swapRemoveAt(m_gpu_driven.models, slot.dense_index, last);
    swapRemoveAt(m_gpu_driven.local_bounds, slot.dense_index, last);
    swapRemoveAt(m_gpu_driven.world_bounds, slot.dense_index, last);
    swapRemoveAt(m_gpu_driven.gpu_meshes, slot.dense_index, last);
    swapRemoveAt(m_gpu_driven.entity_ids, slot.dense_index, last);
    swapRemoveAt(m_gpu_driven.receiver_ids, slot.dense_index, last);
    swapRemoveAt(m_gpu_driven.draw_keys, slot.dense_index, last);
    swapRemoveAt(m_gpu_driven.textures, slot.dense_index, last);
    swapRemoveAt(m_gpu_driven.materials, slot.dense_index, last);
    if (slot.dense_index != last) {
      const EntityId moved_id = m_gpu_driven.entity_ids[slot.dense_index];
      if (isValid(moved_id)) {
        setSlot(moved_id, DrawBucket::GpuDriven, slot.dense_index);
      }
    }
    m_gpu_driven_compat_dirty = true;
    return true;
  }

  return removeForwardIndex(slot.bucket, slot.dense_index);
}

bool RenderDrawTable::updatePose(EntityId entity_id, const glm::mat4& model,
                                 GpuMesh* gpu_mesh,
                                 eastl::vector<glm::mat4> gpu_bone_palette,
                                 bool& out_was_gpu_driven) {
  out_was_gpu_driven = false;
  RenderDrawSlot slot{};
  if (!findSlot(entity_id, slot)) {
    return false;
  }

  if (slot.bucket == DrawBucket::Opaque ||
      slot.bucket == DrawBucket::Transparent) {
    ForwardDrawBucketSoA& bucket =
        (slot.bucket == DrawBucket::Opaque) ? m_opaque : m_transparent;
    const uint32_t idx = slot.dense_index;
    const bool model_same = sameMatrix(bucket.models[idx], model);
    const bool mesh_same =
        (gpu_mesh == nullptr || bucket.gpu_meshes[idx] == gpu_mesh);
    const bool palette_same =
        sameBonePalette(bucket.bone_palettes[idx], gpu_bone_palette);
    if (model_same && mesh_same && palette_same) {
      return false;
    }
    bucket.models[idx] = model;
    if ((bucket.draw_keys[idx].flags & k_draw_flag_has_bounds) != 0u) {
      bucket.world_bounds[idx] =
          computeConservativeWorldAabb(bucket.local_bounds[idx], model);
    }
    if (gpu_mesh != nullptr) {
      bucket.gpu_meshes[idx] = gpu_mesh;
    }
    if (!gpu_bone_palette.empty()) {
      bucket.draw_keys[idx].flags |= k_draw_flag_skinned;
    } else {
      bucket.draw_keys[idx].flags &= static_cast<uint8_t>(~k_draw_flag_skinned);
    }
    bucket.bone_palettes[idx] = eastl::move(gpu_bone_palette);
    return true;
  }

  out_was_gpu_driven = true;
  const uint32_t idx = slot.dense_index;
  const bool model_same = sameMatrix(m_gpu_driven.models[idx], model);
  const bool mesh_same =
      (gpu_mesh == nullptr || m_gpu_driven.gpu_meshes[idx] == gpu_mesh);
  if (model_same && mesh_same) {
    return false;
  }
  m_gpu_driven.models[idx] = model;
  if ((m_gpu_driven.draw_keys[idx].flags & k_draw_flag_has_bounds) != 0u) {
    m_gpu_driven.world_bounds[idx] =
        computeConservativeWorldAabb(m_gpu_driven.local_bounds[idx], model);
  }
  if (gpu_mesh != nullptr) {
    m_gpu_driven.gpu_meshes[idx] = gpu_mesh;
  }
  // In-place patch keeps GpuDrivenDraw* pointers held by MeshShadowSystem valid
  // across scene_static frames without reallocation.
  if (!m_gpu_driven_compat_dirty && idx < m_gpu_driven_compat.size()) {
    GpuDrivenDraw& compat = m_gpu_driven_compat[idx];
    compat.model = model;
    if (gpu_mesh != nullptr) {
      compat.gpu_mesh = gpu_mesh;
    }
  }
  return true;
}

bool RenderDrawTable::clearOpaque() {
  const bool had = !m_opaque.empty();
  for (EntityId id : m_opaque.entity_ids) {
    clearSlot(id);
  }
  m_opaque.clear();
  renumberForwardSlots();
  return had;
}

bool RenderDrawTable::clearTransparent() {
  const bool had = !m_transparent.empty();
  for (EntityId id : m_transparent.entity_ids) {
    clearSlot(id);
  }
  m_transparent.clear();
  return had;
}

bool RenderDrawTable::clearGpuDriven() {
  const bool had = !m_gpu_driven.empty();
  for (EntityId id : m_gpu_driven.entity_ids) {
    clearSlot(id);
  }
  m_gpu_driven.clear();
  m_gpu_driven_compat.clear();
  m_gpu_driven_compat_dirty = true;
  return had;
}

bool RenderDrawTable::clearAll() {
  const bool had = !m_opaque.empty() || !m_transparent.empty() ||
                   !m_gpu_driven.empty();
  m_opaque.clear();
  m_transparent.clear();
  m_gpu_driven.clear();
  m_gpu_driven_compat.clear();
  m_entity_to_slot.clear();
  m_gpu_driven_compat_dirty = true;
  return had;
}

void RenderDrawTable::reserve(size_t expected_mesh_count) {
  m_gpu_driven.reserve(expected_mesh_count);
  if (expected_mesh_count + 1u > m_entity_to_slot.capacity()) {
    m_entity_to_slot.reserve(expected_mesh_count + 1u);
  }
}

bool RenderDrawTable::has(EntityId entity_id) const {
  RenderDrawSlot slot{};
  return findSlot(entity_id, slot);
}

bool RenderDrawTable::findSlot(EntityId entity_id,
                               RenderDrawSlot& out_slot) const {
  if (!isValid(entity_id)) {
    return false;
  }
  const size_t slot_idx = entitySlotIndex(entity_id);
  if (slot_idx >= m_entity_to_slot.size()) {
    return false;
  }
  const RenderDrawSlot slot = m_entity_to_slot[slot_idx];
  if (slot.bucket == DrawBucket::None || slot.entity_id != entity_id) {
    return false;
  }
  out_slot = slot;
  return true;
}

bool RenderDrawTable::findSlotOccupantByIndex(EntityId entity_id,
                                              RenderDrawSlot& out_slot) const {
  if (!isValid(entity_id)) {
    return false;
  }
  const size_t slot_idx = entitySlotIndex(entity_id);
  if (slot_idx >= m_entity_to_slot.size()) {
    return false;
  }
  const RenderDrawSlot slot = m_entity_to_slot[slot_idx];
  if (slot.bucket == DrawBucket::None) {
    return false;
  }
  out_slot = slot;
  return true;
}

bool RenderDrawTable::findModel(EntityId entity_id, glm::mat4& out_model) const {
  RenderDrawSlot slot{};
  if (!findSlot(entity_id, slot)) {
    return false;
  }
  switch (slot.bucket) {
    case DrawBucket::Opaque:
      out_model = m_opaque.models[slot.dense_index];
      return true;
    case DrawBucket::Transparent:
      out_model = m_transparent.models[slot.dense_index];
      return true;
    case DrawBucket::GpuDriven:
      out_model = m_gpu_driven.models[slot.dense_index];
      return true;
    case DrawBucket::None:
    default:
      return false;
  }
}

bool RenderDrawTable::findWorldBounds(EntityId entity_id,
                                      AABB& out_bounds) const {
  RenderDrawSlot slot{};
  if (!findSlot(entity_id, slot)) {
    return false;
  }
  switch (slot.bucket) {
    case DrawBucket::Opaque:
      if ((m_opaque.draw_keys[slot.dense_index].flags &
           k_draw_flag_has_bounds) == 0u) {
        return false;
      }
      out_bounds = m_opaque.world_bounds[slot.dense_index];
      return true;
    case DrawBucket::Transparent:
      if ((m_transparent.draw_keys[slot.dense_index].flags &
           k_draw_flag_has_bounds) == 0u) {
        return false;
      }
      out_bounds = m_transparent.world_bounds[slot.dense_index];
      return true;
    case DrawBucket::GpuDriven:
      if ((m_gpu_driven.draw_keys[slot.dense_index].flags &
           k_draw_flag_has_bounds) == 0u) {
        return false;
      }
      out_bounds = m_gpu_driven.world_bounds[slot.dense_index];
      return true;
    case DrawBucket::None:
    default:
      return false;
  }
}

const GpuMesh* RenderDrawTable::findGpuMesh(EntityId entity_id) const {
  RenderDrawSlot slot{};
  if (!findSlot(entity_id, slot)) {
    return nullptr;
  }
  switch (slot.bucket) {
    case DrawBucket::Opaque:
      return m_opaque.gpu_meshes[slot.dense_index];
    case DrawBucket::Transparent:
      return m_transparent.gpu_meshes[slot.dense_index];
    case DrawBucket::GpuDriven:
      return m_gpu_driven.gpu_meshes[slot.dense_index];
    case DrawBucket::None:
    default:
      return nullptr;
  }
}

GpuMesh* RenderDrawTable::findGpuMeshMutable(EntityId entity_id) {
  RenderDrawSlot slot{};
  if (!findSlot(entity_id, slot)) {
    return nullptr;
  }
  switch (slot.bucket) {
    case DrawBucket::Opaque:
      return m_opaque.gpu_meshes[slot.dense_index];
    case DrawBucket::Transparent:
      return m_transparent.gpu_meshes[slot.dense_index];
    case DrawBucket::GpuDriven:
      return m_gpu_driven.gpu_meshes[slot.dense_index];
    case DrawBucket::None:
    default:
      return nullptr;
  }
}

const MaterialAsset* RenderDrawTable::findMaterial(EntityId entity_id) const {
  RenderDrawSlot slot{};
  if (!findSlot(entity_id, slot)) {
    return nullptr;
  }
  switch (slot.bucket) {
    case DrawBucket::Opaque:
      return m_opaque.materials[slot.dense_index].get();
    case DrawBucket::Transparent:
      return m_transparent.materials[slot.dense_index].get();
    case DrawBucket::GpuDriven:
      return m_gpu_driven.materials[slot.dense_index].get();
    case DrawBucket::None:
    default:
      return nullptr;
  }
}

bool RenderDrawTable::findForwardSlotIndex(EntityId entity_id,
                                           uint32_t& out_slot_index) const {
  RenderDrawSlot slot{};
  if (!findSlot(entity_id, slot)) {
    return false;
  }
  if (slot.bucket == DrawBucket::Opaque) {
    out_slot_index = m_opaque.slot_indices[slot.dense_index];
    return true;
  }
  if (slot.bucket == DrawBucket::Transparent) {
    out_slot_index = m_transparent.slot_indices[slot.dense_index];
    return true;
  }
  return false;
}

void RenderDrawTable::buildForwardOpaqueDraws(
    eastl::vector<ForwardOpaqueDraw>& out) const {
  const size_t n = m_opaque.size();
  out.reserve(out.size() + n);
  for (size_t i = 0; i < n; ++i) {
    appendForwardDrawFromBucket(m_opaque, i, /*include_bone_palette=*/true, out);
  }
}

void RenderDrawTable::buildSortedTransparentDraws(
    const glm::vec3& camera_pos, eastl::vector<ForwardOpaqueDraw>& out,
    eastl::vector<TransparentSortEntry>& scratch,
    bool include_bone_palette) const {
  const size_t n = m_transparent.size();
  scratch.clear();
  if (n == 0) {
    return;
  }
  scratch.reserve(n);
  for (uint32_t i = 0; i < static_cast<uint32_t>(n); ++i) {
    const glm::vec3 world_pos = glm::vec3(m_transparent.models[i][3]);
    const glm::vec3 delta = world_pos - camera_pos;
    const float depth_sq = glm::dot(delta, delta);
    scratch.push_back(TransparentSortEntry{depth_sq, i});
  }
  std::sort(scratch.begin(), scratch.end(),
            [](const TransparentSortEntry& a, const TransparentSortEntry& b) {
              return a.depth_sq > b.depth_sq;
            });
  out.reserve(out.size() + n);
  for (const TransparentSortEntry& entry : scratch) {
    appendForwardDrawFromBucket(m_transparent, entry.index,
                                include_bone_palette, out);
  }
}

void RenderDrawTable::rebuildGpuDrivenCompatIfDirty() const {
  if (!m_gpu_driven_compat_dirty) {
    return;
  }
  const size_t n = m_gpu_driven.size();
  m_gpu_driven_compat.resize(n);
  for (size_t i = 0; i < n; ++i) {
    const RenderDrawKey& key = m_gpu_driven.draw_keys[i];
    const RenderDrawTextures& tex = m_gpu_driven.textures[i];
    GpuDrivenDraw& dst = m_gpu_driven_compat[i];
    dst.gpu_mesh = m_gpu_driven.gpu_meshes[i];
    dst.material = m_gpu_driven.materials[i];
    dst.base_color_texture = tex.base_color;
    dst.metallic_roughness_texture = tex.metallic_roughness;
    dst.normal_texture = tex.normal;
    dst.occlusion_texture = tex.occlusion;
    dst.model = m_gpu_driven.models[i];
    dst.receiver_id = m_gpu_driven.receiver_ids[i];
    dst.alpha_cutoff = key.alpha_cutoff;
    dst.alpha_mode = static_cast<cgltf_alpha_mode>(key.alpha_mode);
    dst.double_sided = (key.flags & k_draw_flag_double_sided) != 0u;
    dst.entity_id = m_gpu_driven.entity_ids[i];
  }
  m_gpu_driven_compat_dirty = false;
}

const GpuDrivenDraw* RenderDrawTable::gpuDrivenCompatData() const {
  rebuildGpuDrivenCompatIfDirty();
  return m_gpu_driven_compat.empty() ? nullptr : m_gpu_driven_compat.data();
}

}  // namespace Blunder
