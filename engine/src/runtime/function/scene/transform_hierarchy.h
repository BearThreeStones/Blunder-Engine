#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"

#include <cstddef>
#include <cstdint>

#if defined(__SSE2__) || defined(_M_X64) || \
    (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define BLUNDER_TRANSFORM_SSE2 1
#include <emmintrin.h>
#else
#define BLUNDER_TRANSFORM_SSE2 0
#endif

namespace Blunder {

class JobSystem;

/// Direct affine TRS composition without intermediate 4x4 matrix multiplies.
/// Matches `glm::translate(I, p) * glm::mat4_cast(q) * glm::scale(I, s)`.
inline Mat4 composeLocalMatrix(const Vec3& p, const Quat& q, const Vec3& s) {
  const float xx = q.x * q.x;
  const float yy = q.y * q.y;
  const float zz = q.z * q.z;
  const float xy = q.x * q.y;
  const float xz = q.x * q.z;
  const float yz = q.y * q.z;
  const float wx = q.w * q.x;
  const float wy = q.w * q.y;
  const float wz = q.w * q.z;

  Mat4 m;
  m[0][0] = (1.0f - 2.0f * (yy + zz)) * s.x;
  m[0][1] = (2.0f * (xy + wz)) * s.x;
  m[0][2] = (2.0f * (xz - wy)) * s.x;
  m[0][3] = 0.0f;

  m[1][0] = (2.0f * (xy - wz)) * s.y;
  m[1][1] = (1.0f - 2.0f * (xx + zz)) * s.y;
  m[1][2] = (2.0f * (yz + wx)) * s.y;
  m[1][3] = 0.0f;

  m[2][0] = (2.0f * (xz + wy)) * s.z;
  m[2][1] = (2.0f * (yz - wx)) * s.z;
  m[2][2] = (1.0f - 2.0f * (xx + yy)) * s.z;
  m[2][3] = 0.0f;

  m[3][0] = p.x;
  m[3][1] = p.y;
  m[3][2] = p.z;
  m[3][3] = 1.0f;
  return m;
}

/// Column-major 4x4 matrix multiply using SSE2 on x86/x64 with scalar fallback.
inline Mat4 multiplyMat4Simd(const Mat4& a, const Mat4& b) {
#if BLUNDER_TRANSFORM_SSE2
  const __m128 a0 = _mm_loadu_ps(&a[0][0]);
  const __m128 a1 = _mm_loadu_ps(&a[1][0]);
  const __m128 a2 = _mm_loadu_ps(&a[2][0]);
  const __m128 a3 = _mm_loadu_ps(&a[3][0]);

  Mat4 out;
  for (int col = 0; col < 4; ++col) {
    const __m128 b0 = _mm_set1_ps(b[col][0]);
    const __m128 b1 = _mm_set1_ps(b[col][1]);
    const __m128 b2 = _mm_set1_ps(b[col][2]);
    const __m128 b3 = _mm_set1_ps(b[col][3]);
    __m128 r = _mm_mul_ps(a0, b0);
    r = _mm_add_ps(r, _mm_mul_ps(a1, b1));
    r = _mm_add_ps(r, _mm_mul_ps(a2, b2));
    r = _mm_add_ps(r, _mm_mul_ps(a3, b3));
    _mm_storeu_ps(&out[col][0], r);
  }
  return out;
#else
  return a * b;
#endif
}

/// Slot-indexed Structure-of-Arrays transform hierarchy with lazy CSR depth
/// buckets and iterative depth-sorted world-matrix propagation.
class BLUNDER_CORE_API TransformHierarchy final {
 public:
  static constexpr uint32_t k_invalid_slot = ~0u;
  static constexpr uint32_t k_parallel_min_grain = 128u;

  TransformHierarchy() = default;

  void clear();
  void reserve(size_t slot_capacity);

  size_t slotCount() const { return m_alive.size(); }
  uint32_t maxDepth() const { return m_max_depth; }
  bool isAnyDirty() const { return m_any_dirty || m_all_dirty; }
  bool isAllDirty() const { return m_all_dirty; }
  bool isTopologyDirty() const { return m_topology_dirty; }

  /// Ensures CSR depth buckets (`m_depth_sorted_slots`, `m_depth_offsets`)
  /// and `m_depths` reflect the current parent links and alive mask.
  void ensureTopology();

  void createSlot(uint32_t slot, const Vec3& position, const Quat& rotation,
                  const Vec3& scale, uint32_t parent_slot, bool enabled = true);
  /// Marks `slot` dead and resets its data. Callers that recycle `slot` before
  /// the next topology rebuild (`ensureTopology()` / `propagate()`) must detach
  /// children via `setParentSlot(child, k_invalid_slot)` first (as
  /// `SceneInstance::destroyEntity()` does) so the recycled slot does not
  /// re-adopt them; otherwise the next `rebuildDepthBuckets()` clears dangling
  /// parent links and marks detached children dirty.
  void destroySlot(uint32_t slot);

  /// Updates local TRS and marks `slot` dirty for depth-sorted propagation.
  void setLocalTransform(uint32_t slot, const Vec3& position,
                         const Quat& rotation, const Vec3& scale);
  /// Updates local TRS without setting dirty flags (used by clean-scene
  /// immediate subtree propagation).
  void setLocalTransformImmediate(uint32_t slot, const Vec3& position,
                                  const Quat& rotation, const Vec3& scale);
  void setParentSlot(uint32_t slot, uint32_t new_parent_slot);
  void setEnabled(uint32_t slot, bool enabled);

  void markDirty(uint32_t slot);
  void markAllDirty();
  void clearSlotDirty(uint32_t slot);

  /// Recomputes a single slot's world matrix from the supplied `parent_world`
  /// (or `scene_to_world` when disabled). Writes the prior matrix to
  /// `out_previous` and returns the new world matrix.
  const Mat4& updateSlotWorldFromParent(uint32_t slot, const Mat4& parent_world,
                                        const Mat4& scene_to_world,
                                        bool scene_to_world_is_identity,
                                        Mat4& out_previous);

  bool localEquals(uint32_t slot, const Vec3& position, const Quat& rotation,
                   const Vec3& scale) const {
    return m_local_positions[slot] == position &&
           m_local_rotations[slot] == rotation &&
           m_local_scales[slot] == scale;
  }

  const Vec3& localPosition(uint32_t slot) const {
    return m_local_positions[slot];
  }
  const Quat& localRotation(uint32_t slot) const {
    return m_local_rotations[slot];
  }
  const Vec3& localScale(uint32_t slot) const { return m_local_scales[slot]; }
  const Mat4& worldMatrix(uint32_t slot) const { return m_world_matrices[slot]; }
  uint32_t parentSlot(uint32_t slot) const { return m_parent_slots[slot]; }
  uint32_t depth(uint32_t slot) const { return m_depths[slot]; }
  bool isEnabled(uint32_t slot) const { return m_enabled[slot] != 0u; }
  bool isAlive(uint32_t slot) const { return m_alive[slot] != 0u; }
  bool isDirty(uint32_t slot) const { return m_dirty[slot] != 0u; }

  const eastl::vector<uint32_t>& depthSortedSlots() const {
    return m_depth_sorted_slots;
  }
  const eastl::vector<uint32_t>& depthOffsets() const {
    return m_depth_offsets;
  }

  /// Iterative, depth-sorted, zero-recursion world-matrix propagation.
  /// `on_world_changed(uint32_t slot, const Mat4& previous, const Mat4& next)`
  /// is invoked for every recomputed slot in deterministic CSR order on the
  /// owner thread. When `job_system` is non-null and a depth level has at
  /// least `2 * k_parallel_min_grain` slots, that level executes in parallel.
  template <typename OnWorldChanged>
  void propagate(const Mat4& scene_to_world, bool scene_to_world_is_identity,
                 OnWorldChanged&& on_world_changed,
                 JobSystem* job_system = nullptr) {
    if (m_topology_dirty) {
      rebuildDepthBuckets();
    }
    if (!m_any_dirty && !m_all_dirty) {
      return;
    }
    if (m_depth_offsets.size() < 2u) {
      m_any_dirty = false;
      m_all_dirty = false;
      m_dirty_min_depth = k_invalid_slot;
      return;
    }

    const bool full_recompute = m_all_dirty;
    uint32_t start_depth = 0u;
    if (!full_recompute) {
      if (m_dirty_min_depth == k_invalid_slot ||
          m_dirty_min_depth > m_max_depth) {
        m_any_dirty = false;
        m_dirty_min_depth = k_invalid_slot;
        return;
      }
      start_depth = m_dirty_min_depth;
    }

    m_dirty_clear_scratch.clear();
    const uint32_t slot_count = static_cast<uint32_t>(m_alive.size());
    const uint32_t max_depth = m_max_depth;
    for (uint32_t d = start_depth; d <= max_depth; ++d) {
      const uint32_t begin = m_depth_offsets[d];
      const uint32_t end = m_depth_offsets[d + 1u];
      const uint32_t level_count = end - begin;
      if (canPropagateLevelParallel(level_count, job_system)) {
        const size_t total_sorted = m_depth_sorted_slots.size();
        if (m_prev_world_scratch.size() < total_sorted) {
          m_prev_world_scratch.resize(total_sorted);
        }
        if (m_recomputed_flags_scratch.size() < total_sorted) {
          m_recomputed_flags_scratch.resize(total_sorted);
        }
        propagateLevelParallel(begin, end, d, full_recompute, scene_to_world,
                               scene_to_world_is_identity, job_system);
        for (uint32_t i = begin; i < end; ++i) {
          if (m_recomputed_flags_scratch[i] == 0u) {
            continue;
          }
          const uint32_t slot = m_depth_sorted_slots[i];
          if (m_dirty[slot] != 0u) {
            m_dirty_clear_scratch.push_back(slot);
          }
          on_world_changed(slot, m_prev_world_scratch[i],
                           m_world_matrices[slot]);
        }
        continue;
      }

      for (uint32_t i = begin; i < end; ++i) {
        const uint32_t slot = m_depth_sorted_slots[i];
        const uint32_t parent_slot = m_parent_slots[slot];
        const bool has_valid_parent =
            (d > 0u) && (parent_slot != k_invalid_slot) &&
            (parent_slot < slot_count) && (m_alive[parent_slot] != 0u) &&
            (m_depths[parent_slot] < d);

        bool need_recompute = full_recompute || (m_dirty[slot] != 0u);
        if (!need_recompute && has_valid_parent &&
            m_dirty[parent_slot] != 0u) {
          m_dirty[slot] = 1u;
          need_recompute = true;
        }
        if (!need_recompute) {
          continue;
        }

        if (m_dirty[slot] != 0u) {
          m_dirty_clear_scratch.push_back(slot);
        }

        const Mat4 previous = m_world_matrices[slot];
        Mat4 next;
        if (m_enabled[slot] == 0u) {
          next = scene_to_world;
        } else {
          const Mat4 local = composeLocalMatrix(m_local_positions[slot],
                                                m_local_rotations[slot],
                                                m_local_scales[slot]);
          if (has_valid_parent) {
            next = multiplyMat4Simd(m_world_matrices[parent_slot], local);
          } else if (scene_to_world_is_identity) {
            next = local;
          } else {
            next = multiplyMat4Simd(scene_to_world, local);
          }
        }
        m_world_matrices[slot] = next;
        on_world_changed(slot, previous, next);
      }
    }

    for (uint32_t slot : m_dirty_clear_scratch) {
      m_dirty[slot] = 0u;
    }
    m_dirty_clear_scratch.clear();
    m_any_dirty = false;
    m_all_dirty = false;
    m_dirty_min_depth = k_invalid_slot;
  }

 private:
  void rebuildDepthBuckets();
  bool canPropagateLevelParallel(uint32_t level_count,
                                 JobSystem* job_system) const;
  void propagateLevelParallel(uint32_t begin, uint32_t end, uint32_t depth,
                              bool full_recompute, const Mat4& scene_to_world,
                              bool scene_to_world_is_identity,
                              JobSystem* job_system);

  // Hot slot-indexed SoA arrays (length == slotCount()).
  eastl::vector<Vec3> m_local_positions;
  eastl::vector<Quat> m_local_rotations;
  eastl::vector<Vec3> m_local_scales;
  eastl::vector<Mat4> m_world_matrices;
  eastl::vector<uint32_t> m_parent_slots;
  eastl::vector<uint32_t> m_depths;
  eastl::vector<uint8_t> m_enabled;
  eastl::vector<uint8_t> m_alive;
  eastl::vector<uint8_t> m_dirty;

  // Lazy CSR depth buckets (rebuilt when m_topology_dirty is true).
  eastl::vector<uint32_t> m_depth_sorted_slots;
  eastl::vector<uint32_t> m_depth_offsets;
  uint32_t m_max_depth{0u};
  uint32_t m_dirty_min_depth{k_invalid_slot};
  bool m_topology_dirty{false};
  bool m_any_dirty{false};
  bool m_all_dirty{false};

  // Reusable scratch buffers (zero heap allocations after warmup).
  eastl::vector<uint8_t> m_depth_state_scratch;
  eastl::vector<uint32_t> m_chain_scratch;
  eastl::vector<uint32_t> m_depth_cursor_scratch;
  eastl::vector<uint32_t> m_dirty_clear_scratch;
  eastl::vector<Mat4> m_prev_world_scratch;
  eastl::vector<uint8_t> m_recomputed_flags_scratch;
};

}  // namespace Blunder
