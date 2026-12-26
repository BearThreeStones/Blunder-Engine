#pragma once

#include <cmath>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "runtime/core/math/geometry.h"

namespace Blunder {

/// Conservative world-space AABB from a local-space AABB and affine matrix.
/// Uses the center + |M3x3| * extents formula (exact match to the AABB of all
/// 8 transformed corners for affine transforms, including negative/non-uniform
/// scales and rotations).
inline AABB computeConservativeWorldAabb(const AABB& local,
                                         const glm::mat4& world) {
  const glm::vec3 local_center = (local.min + local.max) * 0.5f;
  const glm::vec3 local_extents = (local.max - local.min) * 0.5f;
  const glm::vec3 world_center =
      glm::vec3(world * glm::vec4(local_center, 1.0f));
  const glm::vec3 world_extents(
      std::fabs(world[0][0]) * local_extents.x +
          std::fabs(world[1][0]) * local_extents.y +
          std::fabs(world[2][0]) * local_extents.z,
      std::fabs(world[0][1]) * local_extents.x +
          std::fabs(world[1][1]) * local_extents.y +
          std::fabs(world[2][1]) * local_extents.z,
      std::fabs(world[0][2]) * local_extents.x +
          std::fabs(world[1][2]) * local_extents.y +
          std::fabs(world[2][2]) * local_extents.z);
  return AABB{world_center - world_extents, world_center + world_extents};
}

}  // namespace Blunder
