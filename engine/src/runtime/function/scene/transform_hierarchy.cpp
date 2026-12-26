#include "runtime/function/scene/transform_hierarchy.h"

#include "runtime/function/job/job_system.h"

namespace Blunder {

void TransformHierarchy::clear() {
  m_local_positions.clear();
  m_local_rotations.clear();
  m_local_scales.clear();
  m_world_matrices.clear();
  m_parent_slots.clear();
  m_depths.clear();
  m_enabled.clear();
  m_alive.clear();
  m_dirty.clear();
  m_depth_sorted_slots.clear();
  m_depth_offsets.clear();
  m_max_depth = 0u;
  m_dirty_min_depth = k_invalid_slot;
  m_topology_dirty = false;
  m_any_dirty = false;
  m_all_dirty = false;
  m_depth_state_scratch.clear();
  m_chain_scratch.clear();
  m_depth_cursor_scratch.clear();
  m_dirty_clear_scratch.clear();
  m_prev_world_scratch.clear();
  m_recomputed_flags_scratch.clear();
}

void TransformHierarchy::reserve(size_t slot_capacity) {
  m_local_positions.reserve(slot_capacity);
  m_local_rotations.reserve(slot_capacity);
  m_local_scales.reserve(slot_capacity);
  m_world_matrices.reserve(slot_capacity);
  m_parent_slots.reserve(slot_capacity);
  m_depths.reserve(slot_capacity);
  m_enabled.reserve(slot_capacity);
  m_alive.reserve(slot_capacity);
  m_dirty.reserve(slot_capacity);
  m_depth_sorted_slots.reserve(slot_capacity);
  m_prev_world_scratch.reserve(slot_capacity);
  m_recomputed_flags_scratch.reserve(slot_capacity);
}

void TransformHierarchy::ensureTopology() {
  if (m_topology_dirty) {
    rebuildDepthBuckets();
  }
}

void TransformHierarchy::createSlot(uint32_t slot, const Vec3& position,
                                    const Quat& rotation, const Vec3& scale,
                                    uint32_t parent_slot, bool enabled) {
  if (slot == k_invalid_slot) {
    return;
  }
  const bool valid_parent = parent_slot != k_invalid_slot &&
                            parent_slot < m_alive.size() &&
                            m_alive[parent_slot] != 0u &&
                            parent_slot != slot;
  const uint32_t resolved_parent = valid_parent ? parent_slot : k_invalid_slot;
  const uint32_t provisional_depth =
      valid_parent ? (m_depths[parent_slot] + 1u) : 0u;
  const uint8_t enabled_byte = enabled ? 1u : 0u;

  if (slot < m_alive.size()) {
    m_local_positions[slot] = position;
    m_local_rotations[slot] = rotation;
    m_local_scales[slot] = scale;
    m_world_matrices[slot] = Mat4(1.0f);
    m_parent_slots[slot] = resolved_parent;
    m_depths[slot] = provisional_depth;
    m_enabled[slot] = enabled_byte;
    m_alive[slot] = 1u;
    m_dirty[slot] = 1u;
  } else {
    if (slot > m_alive.size()) {
      const size_t new_size = static_cast<size_t>(slot) + 1u;
      m_local_positions.resize(new_size, Vec3(0.0f));
      m_local_rotations.resize(new_size, glm::identity<Quat>());
      m_local_scales.resize(new_size, Vec3(1.0f, 1.0f, 1.0f));
      m_world_matrices.resize(new_size, Mat4(1.0f));
      m_parent_slots.resize(new_size, k_invalid_slot);
      m_depths.resize(new_size, 0u);
      m_enabled.resize(new_size, 0u);
      m_alive.resize(new_size, 0u);
      m_dirty.resize(new_size, 0u);
      m_local_positions[slot] = position;
      m_local_rotations[slot] = rotation;
      m_local_scales[slot] = scale;
      m_world_matrices[slot] = Mat4(1.0f);
      m_parent_slots[slot] = resolved_parent;
      m_depths[slot] = provisional_depth;
      m_enabled[slot] = enabled_byte;
      m_alive[slot] = 1u;
      m_dirty[slot] = 1u;
    } else {
      m_local_positions.push_back(position);
      m_local_rotations.push_back(rotation);
      m_local_scales.push_back(scale);
      m_world_matrices.push_back(Mat4(1.0f));
      m_parent_slots.push_back(resolved_parent);
      m_depths.push_back(provisional_depth);
      m_enabled.push_back(enabled_byte);
      m_alive.push_back(1u);
      m_dirty.push_back(1u);
    }
  }

  m_topology_dirty = true;
  m_any_dirty = true;
}

void TransformHierarchy::destroySlot(uint32_t slot) {
  if (slot >= m_alive.size()) {
    return;
  }
  m_local_positions[slot] = Vec3(0.0f);
  m_local_rotations[slot] = glm::identity<Quat>();
  m_local_scales[slot] = Vec3(1.0f, 1.0f, 1.0f);
  m_world_matrices[slot] = Mat4(1.0f);
  m_parent_slots[slot] = k_invalid_slot;
  m_depths[slot] = 0u;
  m_enabled[slot] = 0u;
  m_alive[slot] = 0u;
  m_dirty[slot] = 0u;
  m_topology_dirty = true;
}

void TransformHierarchy::setLocalTransform(uint32_t slot, const Vec3& position,
                                           const Quat& rotation,
                                           const Vec3& scale) {
  if (slot >= m_alive.size() || m_alive[slot] == 0u) {
    return;
  }
  m_local_positions[slot] = position;
  m_local_rotations[slot] = rotation;
  m_local_scales[slot] = scale;
  markDirty(slot);
}

void TransformHierarchy::setLocalTransformImmediate(uint32_t slot,
                                                    const Vec3& position,
                                                    const Quat& rotation,
                                                    const Vec3& scale) {
  if (slot >= m_alive.size() || m_alive[slot] == 0u) {
    return;
  }
  m_local_positions[slot] = position;
  m_local_rotations[slot] = rotation;
  m_local_scales[slot] = scale;
}

void TransformHierarchy::setParentSlot(uint32_t slot, uint32_t new_parent_slot) {
  if (slot >= m_alive.size() || m_alive[slot] == 0u) {
    return;
  }
  const bool valid_parent = new_parent_slot != k_invalid_slot &&
                            new_parent_slot < m_alive.size() &&
                            m_alive[new_parent_slot] != 0u &&
                            new_parent_slot != slot;
  const uint32_t resolved_parent = valid_parent ? new_parent_slot : k_invalid_slot;
  if (m_parent_slots[slot] == resolved_parent) {
    return;
  }
  m_parent_slots[slot] = resolved_parent;
  m_topology_dirty = true;
  m_dirty[slot] = 1u;
  m_any_dirty = true;
}

void TransformHierarchy::setEnabled(uint32_t slot, bool enabled) {
  if (slot >= m_alive.size() || m_alive[slot] == 0u) {
    return;
  }
  const uint8_t next = enabled ? 1u : 0u;
  if (m_enabled[slot] == next) {
    return;
  }
  m_enabled[slot] = next;
  markDirty(slot);
}

void TransformHierarchy::markDirty(uint32_t slot) {
  if (slot >= m_alive.size() || m_alive[slot] == 0u) {
    return;
  }
  m_dirty[slot] = 1u;
  m_any_dirty = true;
  if (!m_topology_dirty) {
    const uint32_t d = m_depths[slot];
    if (d < m_dirty_min_depth) {
      m_dirty_min_depth = d;
    }
  }
}

void TransformHierarchy::markAllDirty() {
  m_all_dirty = true;
  m_any_dirty = true;
  m_dirty_min_depth = 0u;
}

void TransformHierarchy::clearSlotDirty(uint32_t slot) {
  if (slot >= m_dirty.size()) {
    return;
  }
  m_dirty[slot] = 0u;
}

const Mat4& TransformHierarchy::updateSlotWorldFromParent(
    uint32_t slot, const Mat4& parent_world, const Mat4& scene_to_world,
    bool scene_to_world_is_identity, Mat4& out_previous) {
  out_previous = m_world_matrices[slot];
  if (m_enabled[slot] == 0u) {
    m_world_matrices[slot] = scene_to_world;
  } else {
    const Mat4 local = composeLocalMatrix(m_local_positions[slot],
                                          m_local_rotations[slot],
                                          m_local_scales[slot]);
    if (m_parent_slots[slot] == k_invalid_slot && scene_to_world_is_identity) {
      m_world_matrices[slot] = local;
    } else {
      m_world_matrices[slot] = multiplyMat4Simd(parent_world, local);
    }
  }
  return m_world_matrices[slot];
}

void TransformHierarchy::rebuildDepthBuckets() {
  const uint32_t slot_count = static_cast<uint32_t>(m_alive.size());
  m_depth_state_scratch.assign(slot_count, 0u);
  m_chain_scratch.clear();

  uint32_t live_count = 0u;
  uint32_t max_depth = 0u;
  uint32_t dirty_min_depth = k_invalid_slot;
  bool any_dirty = false;

  // Iterative memoized depth calculation: zero recursion, cycle-safe.
  for (uint32_t start = 0u; start < slot_count; ++start) {
    if (m_alive[start] == 0u) {
      m_depths[start] = 0u;
      continue;
    }
    ++live_count;

    if (m_depth_state_scratch[start] != 2u) {
      m_chain_scratch.clear();
      uint32_t cur = start;
      uint32_t base_depth = 0u;
      while (cur != k_invalid_slot && cur < slot_count &&
             m_alive[cur] != 0u) {
        const uint8_t state = m_depth_state_scratch[cur];
        if (state == 2u) {
          base_depth = m_depths[cur] + 1u;
          break;
        }
        if (state == 1u) {
          // Defense-in-depth: break cycles at depth 0.
          base_depth = 0u;
          break;
        }
        m_depth_state_scratch[cur] = 1u;
        m_chain_scratch.push_back(cur);
        const uint32_t parent = m_parent_slots[cur];
        if (parent == k_invalid_slot || parent >= slot_count ||
            m_alive[parent] == 0u) {
          if (parent != k_invalid_slot) {
            m_parent_slots[cur] = k_invalid_slot;
            m_dirty[cur] = 1u;
          }
          base_depth = 0u;
          break;
        }
        cur = parent;
      }

      uint32_t d = base_depth;
      for (size_t i = m_chain_scratch.size(); i > 0u; --i) {
        const uint32_t s = m_chain_scratch[i - 1u];
        m_depths[s] = d;
        m_depth_state_scratch[s] = 2u;
        ++d;
      }
      m_chain_scratch.clear();
    }

    const uint32_t d = m_depths[start];
    if (d > max_depth) {
      max_depth = d;
    }
    if (m_dirty[start] != 0u) {
      any_dirty = true;
      if (d < dirty_min_depth) {
        dirty_min_depth = d;
      }
    }
  }

  m_max_depth = max_depth;
  m_any_dirty = any_dirty || m_all_dirty;
  m_dirty_min_depth = m_all_dirty ? 0u : dirty_min_depth;

  if (live_count == 0u) {
    m_depth_sorted_slots.clear();
    m_depth_offsets.clear();
    m_max_depth = 0u;
    m_topology_dirty = false;
    m_any_dirty = false;
    m_all_dirty = false;
    m_dirty_min_depth = k_invalid_slot;
    return;
  }

  const size_t bucket_count = static_cast<size_t>(max_depth) + 1u;
  m_depth_offsets.assign(bucket_count + 1u, 0u);
  for (uint32_t slot = 0u; slot < slot_count; ++slot) {
    if (m_alive[slot] != 0u) {
      ++m_depth_offsets[m_depths[slot] + 1u];
    }
  }
  for (size_t d = 0u; d < bucket_count; ++d) {
    m_depth_offsets[d + 1u] += m_depth_offsets[d];
  }

  m_depth_sorted_slots.resize(live_count);
  m_depth_cursor_scratch.assign(m_depth_offsets.begin(),
                                m_depth_offsets.begin() + bucket_count);
  for (uint32_t slot = 0u; slot < slot_count; ++slot) {
    if (m_alive[slot] != 0u) {
      const uint32_t d = m_depths[slot];
      m_depth_sorted_slots[m_depth_cursor_scratch[d]++] = slot;
    }
  }

  m_topology_dirty = false;
}

bool TransformHierarchy::canPropagateLevelParallel(
    uint32_t level_count, JobSystem* job_system) const {
  return job_system != nullptr &&
         job_system->canDispatchParallel(level_count, k_parallel_min_grain);
}

void TransformHierarchy::propagateLevelParallel(
    uint32_t begin, uint32_t end, uint32_t depth, bool full_recompute,
    const Mat4& scene_to_world, bool scene_to_world_is_identity,
    JobSystem* job_system) {
  const uint32_t slot_count = static_cast<uint32_t>(m_alive.size());
  const uint32_t* sorted_slots = m_depth_sorted_slots.data();
  const uint32_t* parent_slots = m_parent_slots.data();
  const uint32_t* depths = m_depths.data();
  const uint8_t* alive = m_alive.data();
  const uint8_t* enabled = m_enabled.data();
  const Vec3* local_positions = m_local_positions.data();
  const Quat* local_rotations = m_local_rotations.data();
  const Vec3* local_scales = m_local_scales.data();
  uint8_t* dirty = m_dirty.data();
  Mat4* world_matrices = m_world_matrices.data();
  Mat4* prev_world = m_prev_world_scratch.data();
  uint8_t* recomputed_flags = m_recomputed_flags_scratch.data();

  parallelForRange(
      job_system, begin, end, k_parallel_min_grain,
      [=](uint32_t c_begin, uint32_t c_end) {
        for (uint32_t i = c_begin; i < c_end; ++i) {
          const uint32_t slot = sorted_slots[i];
          const uint32_t parent_slot = parent_slots[slot];
          const bool has_valid_parent =
              (depth > 0u) && (parent_slot != k_invalid_slot) &&
              (parent_slot < slot_count) && (alive[parent_slot] != 0u) &&
              (depths[parent_slot] < depth);

          bool need_recompute = full_recompute || (dirty[slot] != 0u);
          if (!need_recompute && has_valid_parent &&
              dirty[parent_slot] != 0u) {
            dirty[slot] = 1u;
            need_recompute = true;
          }
          if (!need_recompute) {
            recomputed_flags[i] = 0u;
            continue;
          }

          prev_world[i] = world_matrices[slot];
          Mat4 next;
          if (enabled[slot] == 0u) {
            next = scene_to_world;
          } else {
            const Mat4 local = composeLocalMatrix(
                local_positions[slot], local_rotations[slot],
                local_scales[slot]);
            if (has_valid_parent) {
              next = multiplyMat4Simd(world_matrices[parent_slot], local);
            } else if (scene_to_world_is_identity) {
              next = local;
            } else {
              next = multiplyMat4Simd(scene_to_world, local);
            }
          }
          world_matrices[slot] = next;
          recomputed_flags[i] = 1u;
        }
      });
}

}  // namespace Blunder
