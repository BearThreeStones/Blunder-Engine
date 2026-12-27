#pragma once

#include "function/physics/physics_types.h"

#include <cstdint>
#include <vector>

namespace Blunder {

struct ContactManifold {
  FixedVec3 normal{};
  Fixed penetration = Fixed::zero();
  FixedVec3 point_on_a{};
  bool valid = false;
};

struct FixedAabb {
  FixedVec3 min{};
  FixedVec3 max{};
};

struct TriangleBvhNode {
  FixedAabb bounds{};
  uint32_t left = UINT32_MAX;
  uint32_t right = UINT32_MAX;
  uint32_t tri_begin = 0;
  uint32_t tri_count = 0;
};

struct TriangleBvh {
  std::vector<TriangleBvhNode> nodes;
  std::vector<uint32_t> indices;
};

struct ColliderWorldShape {
  ColliderShape shape = ColliderShape::Box;
  PhysicsTransform pose{};
  FixedVec3 box_half_extents{};
  Fixed sphere_radius = Fixed::zero();
  Fixed capsule_radius = Fixed::zero();
  Fixed capsule_half_height = Fixed::zero();
  Fixed cylinder_radius = Fixed::zero();
  Fixed cylinder_half_height = Fixed::zero();
  const PhysicsTriangle* triangles = nullptr;
  uint32_t triangle_count = 0;
  const TriangleBvh* bvh = nullptr;
};

void buildTriangleBvh(const PhysicsTriangle* triangles, uint32_t triangle_count, TriangleBvh& out);

[[nodiscard]] bool aabbOverlaps(const FixedAabb& a, const FixedAabb& b);
[[nodiscard]] FixedAabb aabbUnion(const FixedAabb& a, const FixedAabb& b);
[[nodiscard]] FixedAabb shapeWorldAabb(const ColliderWorldShape& shape);

[[nodiscard]] ContactManifold collide(const ColliderWorldShape& a, const ColliderWorldShape& b);

[[nodiscard]] bool raycastShape(const ColliderWorldShape& shape, FixedVec3 origin,
                                FixedVec3 direction, Fixed max_distance, Fixed& out_t,
                                FixedVec3& out_point, FixedVec3& out_normal);

/// Sweep-mode entry-only shape cast for expanded primitive Minkowski checks.
/// When starting inside the shape: returns true (t=0, outward normal) only if
/// moving deeper (dot(dir, outward_n) < 0); sets *out_escaping=true and returns
/// false when moving away/tangentially so callers skip post-move overlap fallback.
[[nodiscard]] bool raycastShapeSweep(const ColliderWorldShape& shape, FixedVec3 origin,
                                     FixedVec3 direction, Fixed max_distance, Fixed& out_t,
                                     FixedVec3& out_point, FixedVec3& out_normal,
                                     bool& out_escaping);

/// Sphere-swept mesh: offset faces plus edge capsules of `radius`. One triangle walk.
[[nodiscard]] bool raycastInflatedTriangleMesh(const ColliderWorldShape& shape, FixedVec3 origin,
                                               FixedVec3 direction, Fixed max_distance, Fixed radius,
                                               Fixed& out_t, FixedVec3& out_point,
                                               FixedVec3& out_normal);

/// Capsule-swept mesh: one triangle walk (both endpoints and shaft). A miss does not
/// walk the mesh again in collideAgainstMesh.
[[nodiscard]] bool raycastInflatedTriangleMeshCapsule(
    const ColliderWorldShape& shape, PhysicsTransform capsule_pose, Fixed radius,
    Fixed half_height, FixedVec3 direction, Fixed max_distance, Fixed& out_t,
    FixedVec3& out_point, FixedVec3& out_normal);

}  // namespace Blunder
