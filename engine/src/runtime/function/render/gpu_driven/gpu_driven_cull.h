#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace Blunder {

BLUNDER_CORE_API void extractFrustumPlanes(const glm::mat4& view_projection, glm::vec4 out_planes[6]);

BLUNDER_CORE_API bool sphereInsideFrustum(const glm::vec3& center, float radius,
                         const glm::vec4 planes[6]);

/// Conservative positive-vertex test: returns false only when all 8 AABB
/// corners lie strictly outside at least one plane.
BLUNDER_CORE_API bool aabbInsideFrustum(const glm::vec3& min_pt, const glm::vec3& max_pt,
                       const glm::vec4 planes[6]);

/// MeshOptimizer sphere cone (RTR 4th 19.3): true when the Meshlet faces away.
BLUNDER_CORE_API bool meshletConeCulled(const glm::vec3& world_center, const glm::vec3& world_axis,
                       float cone_cutoff, float radius, const glm::vec3& camera);

BLUNDER_CORE_API bool meshletHiZOccluded(const glm::vec4& clip_center, float radius_ndc,
                        float sampled_min_depth);

/// Far meshlets stay in the Hi-Z test. Skipping past 8× radius drew the whole
/// frustum. Stale previous-frame rejects go to the late list and are retested
/// against the early-pass pyramid.
inline bool meshletSkipHiZWhenFar(float dist, float radius) {
  (void)dist;
  (void)radius;
  return false;
}

inline uint32_t uniqueMeshletLocal(uint32_t expanded_local, uint32_t unique_count) {
  return unique_count == 0u ? 0u : expanded_local % unique_count;
}

inline uint32_t uniqueMeshletIndex(uint32_t unique_first, uint32_t expanded_local,
                                   uint32_t unique_count) {
  return unique_first + uniqueMeshletLocal(expanded_local, unique_count);
}

/// Sum per-batch compact counters (early or late cull count buffer).
inline uint32_t sumCompactCountBuffer(const uint32_t* counts, uint32_t count) {
  uint32_t total = 0;
  if (counts == nullptr) {
    return 0;
  }
  for (uint32_t i = 0; i < count; ++i) {
    total += counts[i];
  }
  return total;
}

}  // namespace Blunder
