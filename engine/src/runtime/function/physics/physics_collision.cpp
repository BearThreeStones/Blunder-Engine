#include "function/physics/physics_collision.h"

#include "function/physics/physics_shapecast_trace.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace Blunder {
namespace {

constexpr int kMaxBoxAxes = 15;
// ~1e-6 in 32.32. Rays closer to parallel than this are treated as misses so
// reciprocals stay far inside the representable range (|1/x| < 2^31).
constexpr int64_t kRayParallelEpsilonRaw = int64_t{1} << 12;
// ~6e-5 in 32.32. When starting slightly inside a collider, a direction within
// this margin of the tangent plane (e.g. immediately after slideAlong + fixed
// normalization) must not re-trigger a zero-distance blocking hit and freeze
// the character for the remaining moveAndSlide iterations.
constexpr int64_t kStartInsideDotEpsilonRaw = int64_t{1} << 18;

FixedVec3 cross(FixedVec3 a, FixedVec3 b) {
  return FixedVec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

FixedVec3 rotateVec(FixedQuat q, FixedVec3 v) {
  const FixedVec3 u(q.x, q.y, q.z);
  const Fixed s = q.w;
  const Fixed two = Fixed::from_int(2);
  return u * (two * dot(u, v)) + v * (s * s - dot(u, u)) + cross(u, v) * (two * s);
}

FixedVec3 transformPoint(const PhysicsTransform& pose, FixedVec3 local) {
  return pose.position + rotateVec(pose.rotation, local);
}

FixedVec3 transformDirection(const PhysicsTransform& pose, FixedVec3 local) {
  return rotateVec(pose.rotation, local);
}

Fixed absFixed(Fixed value) {
  return value.raw() < 0 ? -value : value;
}

Fixed minFixed(Fixed a, Fixed b) { return a.raw() < b.raw() ? a : b; }
Fixed maxFixed(Fixed a, Fixed b) { return a.raw() > b.raw() ? a : b; }

struct Interval {
  Fixed min = Fixed::zero();
  Fixed max = Fixed::zero();
};

Interval projectBoxOntoAxis(const ColliderWorldShape& box, FixedVec3 axis) {
  const FixedVec3 axes[3] = {transformDirection(box.pose, FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero())),
                             transformDirection(box.pose, FixedVec3(Fixed::zero(), Fixed::from_int(1), Fixed::zero())),
                             transformDirection(box.pose, FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1)))};
  const Fixed extents[3] = {box.box_half_extents.x, box.box_half_extents.y, box.box_half_extents.z};

  Fixed min_proj = dot(transformPoint(box.pose, FixedVec3{}), axis);
  Fixed max_proj = min_proj;
  for (int i = 0; i < 3; ++i) {
    const Fixed extent = absFixed(dot(axes[i], axis)) * extents[i];
    min_proj = min_proj - extent;
    max_proj = max_proj + extent;
  }
  return Interval{min_proj, max_proj};
}

bool intervalsOverlap(Interval a, Interval b, Fixed& overlap) {
  const Fixed min_overlap = minFixed(a.max, b.max) - maxFixed(a.min, b.min);
  overlap = min_overlap;
  return min_overlap.raw() > 0;
}

ContactManifold collideBoxBox(const ColliderWorldShape& a, const ColliderWorldShape& b) {
  ContactManifold result{};
  Fixed best_overlap = Fixed::from_int(1000000);
  FixedVec3 best_axis{};

  const FixedVec3 axes_a[3] = {transformDirection(a.pose, FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero())),
                               transformDirection(a.pose, FixedVec3(Fixed::zero(), Fixed::from_int(1), Fixed::zero())),
                               transformDirection(a.pose, FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1)))};
  const FixedVec3 axes_b[3] = {transformDirection(b.pose, FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero())),
                               transformDirection(b.pose, FixedVec3(Fixed::zero(), Fixed::from_int(1), Fixed::zero())),
                               transformDirection(b.pose, FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1)))};

  FixedVec3 test_axes[kMaxBoxAxes];
  int axis_count = 0;
  for (int i = 0; i < 3; ++i) {
    test_axes[axis_count++] = axes_a[i];
    test_axes[axis_count++] = axes_b[i];
  }
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      const FixedVec3 cross_axis = cross(axes_a[i], axes_b[j]);
      if (cross_axis.x.raw() != 0 || cross_axis.y.raw() != 0 || cross_axis.z.raw() != 0) {
        test_axes[axis_count++] = normalize(cross_axis);
      }
    }
  }

  const FixedVec3 center_delta = transformPoint(b.pose, FixedVec3{}) - transformPoint(a.pose, FixedVec3{});

  for (int i = 0; i < axis_count; ++i) {
    FixedVec3 axis = test_axes[i];
    if (axis.x.raw() == 0 && axis.y.raw() == 0 && axis.z.raw() == 0) {
      continue;
    }

    const Interval proj_a = projectBoxOntoAxis(a, axis);
    const Interval proj_b = projectBoxOntoAxis(b, axis);
    Fixed overlap = Fixed::zero();
    if (!intervalsOverlap(proj_a, proj_b, overlap)) {
      return result;
    }

    if (dot(center_delta, axis).raw() < 0) {
      axis = axis * Fixed::from_int(-1);
    }

    if (overlap.raw() < best_overlap.raw()) {
      best_overlap = overlap;
      best_axis = axis;
    }
  }

  if (best_overlap.raw() >= Fixed::from_int(1000000).raw()) {
    return result;
  }

  if (center_delta.x.raw() == 0 && center_delta.y.raw() == 0 && center_delta.z.raw() == 0) {
    if (best_axis.z.raw() < 0) {
      best_axis = best_axis * Fixed::from_int(-1);
    }
    if (best_axis.z.raw() == 0) {
      best_axis = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1));
    }
  }

  result.valid = true;
  result.penetration = best_overlap;
  result.normal = best_axis;
  result.point_on_a = transformPoint(a.pose, FixedVec3{}) + best_axis * a.box_half_extents.z;
  return result;
}

ContactManifold collideSphereSphere(const ColliderWorldShape& a, const ColliderWorldShape& b) {
  ContactManifold result{};
  const FixedVec3 center_a = transformPoint(a.pose, FixedVec3{});
  const FixedVec3 center_b = transformPoint(b.pose, FixedVec3{});
  const FixedVec3 delta = center_b - center_a;
  const Fixed dist_sq = dot(delta, delta);
  const Fixed radius_sum = a.sphere_radius + b.sphere_radius;
  const Fixed radius_sum_sq = radius_sum * radius_sum;

  if (dist_sq.raw() >= radius_sum_sq.raw()) {
    return result;
  }

  Fixed dist = sqrt(dist_sq);
  FixedVec3 normal = FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero());
  if (dist.raw() > 0) {
    normal = delta / dist;
  } else {
    normal = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1));
    dist = Fixed::zero();
  }

  result.valid = true;
  result.normal = normal;
  result.penetration = radius_sum - dist;
  result.point_on_a = center_a + normal * a.sphere_radius;
  return result;
}

FixedVec3 closestPointOnSegment(FixedVec3 a, FixedVec3 b, FixedVec3 point) {
  const FixedVec3 ab = b - a;
  const Fixed ab_len_sq = dot(ab, ab);
  if (ab_len_sq.raw() == 0) {
    return a;
  }
  Fixed t = dot(point - a, ab) / ab_len_sq;
  if (t.raw() < 0) {
    t = Fixed::zero();
  }
  if (t.raw() > Fixed::from_int(1).raw()) {
    t = Fixed::from_int(1);
  }
  return a + ab * t;
}

void getCapsuleSegment(const ColliderWorldShape& capsule, FixedVec3& out_a, FixedVec3& out_b) {
  const FixedVec3 local_a( Fixed::zero(), Fixed::zero(), -capsule.capsule_half_height);
  const FixedVec3 local_b( Fixed::zero(), Fixed::zero(), capsule.capsule_half_height);
  out_a = transformPoint(capsule.pose, local_a);
  out_b = transformPoint(capsule.pose, local_b);
}

ContactManifold collideSphereBox(const ColliderWorldShape& sphere, const ColliderWorldShape& box) {
  ContactManifold result{};
  const FixedVec3 sphere_center = transformPoint(sphere.pose, FixedVec3{});
  const FixedVec3 box_center = transformPoint(box.pose, FixedVec3{});
  const FixedVec3 local = rotateVec(
      FixedQuat(-box.pose.rotation.x, -box.pose.rotation.y, -box.pose.rotation.z, box.pose.rotation.w),
      sphere_center - box_center);

  const FixedVec3 clamped(minFixed(maxFixed(local.x, -box.box_half_extents.x), box.box_half_extents.x),
                          minFixed(maxFixed(local.y, -box.box_half_extents.y), box.box_half_extents.y),
                          minFixed(maxFixed(local.z, -box.box_half_extents.z), box.box_half_extents.z));

  const FixedVec3 delta_local = local - clamped;
  const Fixed dist_sq = dot(delta_local, delta_local);
  const Fixed radius = sphere.sphere_radius;

  const Fixed radius_sq = radius * radius;

  if (dist_sq.raw() > radius_sq.raw()) {
    return result;
  }

  Fixed dist = sqrt(dist_sq);
  FixedVec3 normal_local = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1));
  if (dist.raw() > 0) {
    normal_local = delta_local / dist;
  }

  const FixedVec3 normal = transformDirection(box.pose, normal_local);
  result.valid = true;
  result.normal = normal;
  result.penetration = radius - dist;
  result.point_on_a = sphere_center - normal * sphere.sphere_radius;
  return result;
}

ContactManifold collideCapsuleCapsule(const ColliderWorldShape& a, const ColliderWorldShape& b) {
  ContactManifold result{};
  FixedVec3 seg_a0{};
  FixedVec3 seg_a1{};
  FixedVec3 seg_b0{};
  FixedVec3 seg_b1{};
  getCapsuleSegment(a, seg_a0, seg_a1);
  getCapsuleSegment(b, seg_b0, seg_b1);

  const FixedVec3 mid_a = (seg_a0 + seg_a1) * Fixed::from_raw(Fixed::kOne / 2);
  const FixedVec3 mid_b = (seg_b0 + seg_b1) * Fixed::from_raw(Fixed::kOne / 2);
  const FixedVec3 closest_on_b = closestPointOnSegment(seg_b0, seg_b1, mid_a);
  const FixedVec3 closest_on_a = closestPointOnSegment(seg_a0, seg_a1, closest_on_b);

  const FixedVec3 delta = closest_on_b - closest_on_a;
  const Fixed dist_sq = dot(delta, delta);
  const Fixed radius_sum = a.capsule_radius + b.capsule_radius;

  const Fixed radius_sum_sq = radius_sum * radius_sum;

  if (dist_sq.raw() >= radius_sum_sq.raw()) {
    return result;
  }

  Fixed dist = sqrt(dist_sq);
  FixedVec3 normal = FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero());
  if (dist.raw() > 0) {
    normal = delta / dist;
  } else {
    normal = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1));
    dist = Fixed::zero();
  }

  result.valid = true;
  result.normal = normal;
  result.penetration = radius_sum - dist;
  result.point_on_a = closest_on_a + normal * a.capsule_radius;
  return result;
}

ContactManifold collideCapsuleSphere(const ColliderWorldShape& capsule, const ColliderWorldShape& sphere) {
  ContactManifold result{};
  FixedVec3 seg_a{};
  FixedVec3 seg_b{};
  getCapsuleSegment(capsule, seg_a, seg_b);
  const FixedVec3 sphere_center = transformPoint(sphere.pose, FixedVec3{});
  const FixedVec3 closest = closestPointOnSegment(seg_a, seg_b, sphere_center);
  const FixedVec3 delta = sphere_center - closest;
  const Fixed dist_sq = dot(delta, delta);
  const Fixed radius_sum = capsule.capsule_radius + sphere.sphere_radius;
  const Fixed radius_sum_sq_capsule = radius_sum * radius_sum;

  if (dist_sq.raw() >= radius_sum_sq_capsule.raw()) {
    return result;
  }

  Fixed dist = sqrt(dist_sq);
  FixedVec3 normal = FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero());
  if (dist.raw() > 0) {
    normal = delta / dist;
  } else {
    normal = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1));
    dist = Fixed::zero();
  }

  result.valid = true;
  result.normal = normal;
  result.penetration = radius_sum - dist;
  result.point_on_a = closest + normal * capsule.capsule_radius;
  return result;
}

ContactManifold collideCapsuleBox(const ColliderWorldShape& capsule, const ColliderWorldShape& box) {
  ColliderWorldShape proxy_sphere{};
  proxy_sphere.shape = ColliderShape::Sphere;
  FixedVec3 seg_a{};
  FixedVec3 seg_b{};
  getCapsuleSegment(capsule, seg_a, seg_b);
  proxy_sphere.pose.position = (seg_a + seg_b) * Fixed::from_raw(Fixed::kOne / 2);
  proxy_sphere.pose.rotation = FixedQuat{};
  proxy_sphere.sphere_radius = capsule.capsule_radius + capsule.capsule_half_height;
  return collideSphereBox(proxy_sphere, box);
}

FixedVec3 toLocalPointEarly(const PhysicsTransform& pose, FixedVec3 world) {
  const FixedQuat inv(Fixed::zero() - pose.rotation.x, Fixed::zero() - pose.rotation.y,
                      Fixed::zero() - pose.rotation.z, pose.rotation.w);
  return rotateVec(inv, world - pose.position);
}

FixedVec3 toLocalDirEarly(const PhysicsTransform& pose, FixedVec3 world_dir) {
  const FixedQuat inv(Fixed::zero() - pose.rotation.x, Fixed::zero() - pose.rotation.y,
                      Fixed::zero() - pose.rotation.z, pose.rotation.w);
  return rotateVec(inv, world_dir);
}

bool tryNormalizeAxis(FixedVec3 v, FixedVec3& out) {
  const Fixed max_comp = maxFixed(absFixed(v.x), maxFixed(absFixed(v.y), absFixed(v.z)));
  if (max_comp.raw() <= kRayParallelEpsilonRaw) {
    return false;
  }
  if (max_comp.raw() > Fixed::from_int(1024).raw()) {
    v = v / max_comp;
  }
  const Fixed len_sq = dot(v, v);
  if (len_sq.raw() <= 0) {
    return false;
  }
  const Fixed len = sqrt(len_sq);
  if (len.raw() <= kRayParallelEpsilonRaw) {
    return false;
  }
  out = v / len;
  return true;
}

Fixed cylinderSupportExtent(FixedVec3 unit_axis, Fixed radius, Fixed half_height) {
  const Fixed radial_sq = unit_axis.x * unit_axis.x + unit_axis.y * unit_axis.y;
  const Fixed radial = radial_sq.raw() > 0 ? sqrt(radial_sq) : Fixed::zero();
  return absFixed(unit_axis.z) * half_height + radial * radius;
}

FixedVec3 cylinderSurfacePointAlong(FixedVec3 unit_dir, FixedVec3 fallback_ref, Fixed radius,
                                    Fixed half_height) {
  const Fixed radial_sq = unit_dir.x * unit_dir.x + unit_dir.y * unit_dir.y;
  const Fixed z = absFixed(unit_dir.z).raw() > kRayParallelEpsilonRaw
                      ? (unit_dir.z.raw() >= 0 ? half_height : -half_height)
                      : minFixed(maxFixed(fallback_ref.z, -half_height), half_height);
  if (radial_sq.raw() > kRayParallelEpsilonRaw) {
    const Fixed radial = sqrt(radial_sq);
    return FixedVec3(unit_dir.x * radius / radial, unit_dir.y * radius / radial, z);
  }
  const Fixed ref_r_sq = fallback_ref.x * fallback_ref.x + fallback_ref.y * fallback_ref.y;
  const Fixed r_sq = radius * radius;
  if (ref_r_sq.raw() <= r_sq.raw()) {
    return FixedVec3(fallback_ref.x, fallback_ref.y, z);
  }
  const Fixed ref_r = sqrt(ref_r_sq);
  if (ref_r.raw() <= 0) {
    return FixedVec3(Fixed::zero(), Fixed::zero(), z);
  }
  const Fixed scale = radius / ref_r;
  return FixedVec3(fallback_ref.x * scale, fallback_ref.y * scale, z);
}

FixedVec3 closestPointOnLocalCylinder(FixedVec3 p, Fixed radius, Fixed half_height) {
  const Fixed clamped_z = minFixed(maxFixed(p.z, -half_height), half_height);
  const Fixed radial_sq = p.x * p.x + p.y * p.y;
  const Fixed r_sq = radius * radius;
  if (radial_sq.raw() <= r_sq.raw()) {
    return FixedVec3(p.x, p.y, clamped_z);
  }
  const Fixed radial = sqrt(radial_sq);
  if (radial.raw() <= 0) {
    return FixedVec3(radius, Fixed::zero(), clamped_z);
  }
  const Fixed scale = radius / radial;
  return FixedVec3(p.x * scale, p.y * scale, clamped_z);
}

FixedVec3 segmentCylinderRimAxis(FixedVec3 a, FixedVec3 b, Fixed radius, Fixed half_height,
                                 Fixed cap_sign) {
  const FixedVec3 cap_center(Fixed::zero(), Fixed::zero(), cap_sign * half_height);
  FixedVec3 p = closestPointOnSegment(a, b, cap_center);
  const Fixed r_sq = p.x * p.x + p.y * p.y;
  if (r_sq.raw() > kRayParallelEpsilonRaw) {
    const Fixed r_len = sqrt(r_sq);
    const FixedVec3 rim_guess(p.x * radius / r_len, p.y * radius / r_len, cap_center.z);
    p = closestPointOnSegment(a, b, rim_guess);
  }
  FixedVec3 c_pt = closestPointOnLocalCylinder(p, radius, half_height);
  for (int iter = 0; iter < 3; ++iter) {
    p = closestPointOnSegment(a, b, c_pt);
    c_pt = closestPointOnLocalCylinder(p, radius, half_height);
  }
  return p - c_pt;
}

// Collide cylinder (A) with sphere (B). Normal points from A to B.
ContactManifold collideCylinderSphere(const ColliderWorldShape& cyl,
                                      const ColliderWorldShape& sphere) {
  ContactManifold result{};
  const Fixed r = cyl.cylinder_radius;
  const Fixed hh = cyl.cylinder_half_height;
  if (r.raw() <= 0 || hh.raw() <= 0) {
    return result;
  }
  const FixedVec3 sphere_center = transformPoint(sphere.pose, FixedVec3{});
  const FixedVec3 local = toLocalPointEarly(cyl.pose, sphere_center);
  const FixedVec3 closest = closestPointOnLocalCylinder(local, r, hh);
  const FixedVec3 delta_local = local - closest;
  const Fixed dist_sq = dot(delta_local, delta_local);
  const Fixed s_rad = sphere.sphere_radius;
  const Fixed s_rad_sq = s_rad * s_rad;
  if (dist_sq.raw() >= s_rad_sq.raw()) {
    return result;
  }
  FixedVec3 normal_local{};
  Fixed penetration = Fixed::zero();
  if (dist_sq.raw() > 0) {
    const Fixed dist = sqrt(dist_sq);
    normal_local = delta_local / dist;
    penetration = s_rad - dist;
  } else {
    // Sphere center is inside the cylinder: exit via nearest face (side wall or flat cap).
    const Fixed radial_sq = local.x * local.x + local.y * local.y;
    const Fixed radial = radial_sq.raw() > 0 ? sqrt(radial_sq) : Fixed::zero();
    const Fixed dist_side = r - radial;
    const Fixed dist_cap = hh - absFixed(local.z);
    if (dist_cap.raw() < dist_side.raw()) {
      normal_local = FixedVec3(Fixed::zero(), Fixed::zero(),
                               local.z.raw() >= 0 ? Fixed::from_int(1) : Fixed::from_int(-1));
      penetration = dist_cap + s_rad;
    } else {
      if (radial.raw() > 0) {
        normal_local = FixedVec3(local.x / radial, local.y / radial, Fixed::zero());
      } else {
        normal_local = FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero());
      }
      penetration = dist_side + s_rad;
    }
  }
  const FixedVec3 normal = transformDirection(cyl.pose, normal_local);
  result.valid = true;
  result.normal = normal;
  result.penetration = penetration;
  result.point_on_a = transformPoint(cyl.pose, closest);
  return result;
}

// Collide cylinder (A) with capsule (B). Normal points from A to B.
ContactManifold collideCylinderCapsule(const ColliderWorldShape& cyl,
                                       const ColliderWorldShape& cap) {
  FixedVec3 seg_a{};
  FixedVec3 seg_b{};
  getCapsuleSegment(cap, seg_a, seg_b);
  const FixedVec3 la = toLocalPointEarly(cyl.pose, seg_a);
  const FixedVec3 lb = toLocalPointEarly(cyl.pose, seg_b);
  const FixedVec3 d = lb - la;

  // Evaluate candidate parameters t in [0, 1] along capsule segment: endpoints,
  // radial closest approach to Z axis, cap crossings z = +/-hh, and midpoint.
  Fixed ts[7];
  int t_count = 0;
  ts[t_count++] = Fixed::zero();
  ts[t_count++] = Fixed::from_int(1);
  ts[t_count++] = Fixed::from_raw(Fixed::kOne / 2);
  const Fixed dxy_sq = d.x * d.x + d.y * d.y;
  if (dxy_sq.raw() > 0) {
    Fixed t_rad = -(la.x * d.x + la.y * d.y) / dxy_sq;
    t_rad = minFixed(maxFixed(t_rad, Fixed::zero()), Fixed::from_int(1));
    ts[t_count++] = t_rad;
  }
  if (absFixed(d.z).raw() > kRayParallelEpsilonRaw) {
    const Fixed t_top = (cyl.cylinder_half_height - la.z) / d.z;
    if (t_top.raw() > 0 && t_top.raw() < Fixed::from_int(1).raw()) {
      ts[t_count++] = t_top;
    }
    const Fixed t_bot = (-cyl.cylinder_half_height - la.z) / d.z;
    if (t_bot.raw() > 0 && t_bot.raw() < Fixed::from_int(1).raw()) {
      ts[t_count++] = t_bot;
    }
  }

  ContactManifold best{};
  for (int i = 0; i < t_count; ++i) {
    ColliderWorldShape probe{};
    probe.shape = ColliderShape::Sphere;
    probe.pose.position = seg_a + (seg_b - seg_a) * ts[i];
    probe.pose.rotation = FixedQuat{};
    probe.sphere_radius = cap.capsule_radius;
    const ContactManifold hit = collideCylinderSphere(cyl, probe);
    if (hit.valid && (!best.valid || hit.penetration.raw() > best.penetration.raw())) {
      best = hit;
    }
  }
  return best;
}

// Collide cylinder (A) with box (B) using SAT against the actual cylinder
// surface (flat caps + side wall + rim). Normal points from A to B.
ContactManifold collideCylinderBox(const ColliderWorldShape& cyl,
                                   const ColliderWorldShape& box) {
  ContactManifold result{};
  const Fixed r = cyl.cylinder_radius;
  const Fixed hh = cyl.cylinder_half_height;
  const FixedVec3 he = box.box_half_extents;
  if (r.raw() <= 0 || hh.raw() <= 0 || he.x.raw() <= 0 || he.y.raw() <= 0 || he.z.raw() <= 0) {
    return result;
  }

  const FixedVec3 box_center_world = transformPoint(box.pose, FixedVec3{});
  const FixedVec3 c = toLocalPointEarly(cyl.pose, box_center_world);
  const FixedVec3 u[3] = {
      toLocalDirEarly(cyl.pose,
                      transformDirection(box.pose, FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero()))),
      toLocalDirEarly(cyl.pose,
                      transformDirection(box.pose, FixedVec3(Fixed::zero(), Fixed::from_int(1), Fixed::zero()))),
      toLocalDirEarly(cyl.pose,
                      transformDirection(box.pose, FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1))))};
  const Fixed e[3] = {he.x, he.y, he.z};

  Fixed best_overlap = Fixed::from_int(1000000);
  FixedVec3 best_normal_local{};
  const FixedVec3 cyl_axis(Fixed::zero(), Fixed::zero(), Fixed::from_int(1));

  auto testAxis = [&](FixedVec3 raw_axis) -> bool {
    FixedVec3 axis{};
    if (!tryNormalizeAxis(raw_axis, axis)) {
      return true;
    }
    const Fixed h_cyl = cylinderSupportExtent(axis, r, hh);
    const Fixed h_box = absFixed(dot(u[0], axis)) * e[0] +
                        absFixed(dot(u[1], axis)) * e[1] +
                        absFixed(dot(u[2], axis)) * e[2];
    const Fixed center_proj = dot(c, axis);
    const Fixed overlap = h_cyl + h_box - absFixed(center_proj);
    if (overlap.raw() <= 0) {
      return false;
    }
    FixedVec3 directed = axis;
    if (center_proj.raw() < 0) {
      directed = directed * Fixed::from_int(-1);
    } else if (center_proj.raw() == 0 && directed.z.raw() < 0) {
      directed = directed * Fixed::from_int(-1);
    }
    if (overlap.raw() < best_overlap.raw()) {
      best_overlap = overlap;
      best_normal_local = directed;
    }
    return true;
  };

  // 1) Cylinder flat cap axis and box face normals.
  if (!testAxis(cyl_axis)) {
    return result;
  }
  for (int i = 0; i < 3; ++i) {
    if (!testAxis(u[i])) {
      return result;
    }
  }

  // 2) Cylinder axis x box edges (side wall vs box edges).
  for (int i = 0; i < 3; ++i) {
    if (!testAxis(cross(cyl_axis, u[i]))) {
      return result;
    }
  }

  // 3) Closest points on box to cylinder center and cap centers.
  const FixedVec3 cyl_refs[3] = {
      FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()),
      FixedVec3(Fixed::zero(), Fixed::zero(), hh),
      FixedVec3(Fixed::zero(), Fixed::zero(), -hh),
  };
  for (const FixedVec3& ref : cyl_refs) {
    const FixedVec3 d = ref - c;
    const Fixed px = minFixed(maxFixed(dot(d, u[0]), -e[0]), e[0]);
    const Fixed py = minFixed(maxFixed(dot(d, u[1]), -e[1]), e[1]);
    const Fixed pz = minFixed(maxFixed(dot(d, u[2]), -e[2]), e[2]);
    const FixedVec3 closest_box = c + u[0] * px + u[1] * py + u[2] * pz;
    if (!testAxis(FixedVec3(closest_box.x, closest_box.y, Fixed::zero()))) {
      return result;
    }
    const FixedVec3 closest_cyl = closestPointOnLocalCylinder(closest_box, r, hh);
    if (!testAxis(closest_box - closest_cyl)) {
      return result;
    }
  }

  // 4) Box vertices against cylinder side wall and caps.
  FixedVec3 corners[8];
  const FixedVec3 ex = u[0] * e[0];
  const FixedVec3 ey = u[1] * e[1];
  const FixedVec3 ez = u[2] * e[2];
  for (int idx = 0; idx < 8; ++idx) {
    const FixedVec3 sx = (idx & 1) ? ex : (ex * Fixed::from_int(-1));
    const FixedVec3 sy = (idx & 2) ? ey : (ey * Fixed::from_int(-1));
    const FixedVec3 sz = (idx & 4) ? ez : (ez * Fixed::from_int(-1));
    corners[idx] = c + sx + sy + sz;
    if (!testAxis(FixedVec3(corners[idx].x, corners[idx].y, Fixed::zero()))) {
      return result;
    }
    const FixedVec3 closest_cyl = closestPointOnLocalCylinder(corners[idx], r, hh);
    if (!testAxis(corners[idx] - closest_cyl)) {
      return result;
    }
  }

  // 5) Box edges against cylinder circular cap rims.
  static constexpr int kBoxEdges[12][2] = {
      {0, 1}, {2, 3}, {4, 5}, {6, 7},
      {0, 2}, {1, 3}, {4, 6}, {5, 7},
      {0, 4}, {1, 5}, {2, 6}, {3, 7},
  };
  for (int i = 0; i < 12; ++i) {
    const FixedVec3 pa = corners[kBoxEdges[i][0]];
    const FixedVec3 pb = corners[kBoxEdges[i][1]];
    if (!testAxis(segmentCylinderRimAxis(pa, pb, r, hh, Fixed::from_int(1)))) {
      return result;
    }
    if (!testAxis(segmentCylinderRimAxis(pa, pb, r, hh, Fixed::from_int(-1)))) {
      return result;
    }
  }

  if (best_overlap.raw() >= Fixed::from_int(1000000).raw()) {
    return result;
  }

  result.valid = true;
  result.penetration = best_overlap;
  result.normal = transformDirection(cyl.pose, best_normal_local);
  result.point_on_a =
      transformPoint(cyl.pose, cylinderSurfacePointAlong(best_normal_local, c, r, hh));
  return result;
}

// Collide cylinder (A) with cylinder (B). Normal points from A to B.
ContactManifold collideCylinderCylinder(const ColliderWorldShape& a,
                                        const ColliderWorldShape& b) {
  const FixedVec3 b_in_a = toLocalPointEarly(a.pose, transformPoint(b.pose, FixedVec3{}));
  const Fixed clamped_z =
      minFixed(maxFixed(b_in_a.z, -b.cylinder_half_height), b.cylinder_half_height);
  ColliderWorldShape probe{};
  probe.shape = ColliderShape::Sphere;
  probe.pose.position = transformPoint(b.pose, FixedVec3(Fixed::zero(), Fixed::zero(), -clamped_z));
  probe.pose.rotation = FixedQuat{};
  probe.sphere_radius = b.cylinder_radius;
  return collideCylinderSphere(a, probe);
}

FixedVec3 closestPointOnTriangle(FixedVec3 a, FixedVec3 b, FixedVec3 c, FixedVec3 p) {
  const FixedVec3 ab = b - a;
  const FixedVec3 ac = c - a;
  const FixedVec3 ap = p - a;
  const Fixed d1 = dot(ab, ap);
  const Fixed d2 = dot(ac, ap);
  if (d1.raw() <= 0 && d2.raw() <= 0) {
    return a;
  }

  const FixedVec3 bp = p - b;
  const Fixed d3 = dot(ab, bp);
  const Fixed d4 = dot(ac, bp);
  if (d3.raw() >= 0 && d4.raw() <= d3.raw()) {
    return b;
  }

  const Fixed vc = d1 * d4 - d3 * d2;
  if (vc.raw() <= 0 && d1.raw() >= 0 && d3.raw() <= 0) {
    const Fixed denom = d1 - d3;
    if (denom.raw() == 0) {
      return a;
    }
    const Fixed v = d1 / denom;
    return a + ab * v;
  }

  const FixedVec3 cp = p - c;
  const Fixed d5 = dot(ab, cp);
  const Fixed d6 = dot(ac, cp);
  if (d6.raw() >= 0 && d5.raw() <= d6.raw()) {
    return c;
  }

  const Fixed vb = d5 * d2 - d1 * d6;
  if (vb.raw() <= 0 && d2.raw() >= 0 && d6.raw() <= 0) {
    const Fixed denom = d2 - d6;
    if (denom.raw() == 0) {
      return a;
    }
    const Fixed w = d2 / denom;
    return a + ac * w;
  }

  const Fixed va = d3 * d6 - d5 * d4;
  if (va.raw() <= 0 && (d4 - d3).raw() >= 0 && (d5 - d6).raw() >= 0) {
    const Fixed denom = (d4 - d3) + (d5 - d6);
    if (denom.raw() == 0) {
      return b;
    }
    const Fixed w = (d4 - d3) / denom;
    return b + (c - b) * w;
  }

  const Fixed denom = va + vb + vc;
  if (denom.raw() == 0) {
    return a;
  }
  const Fixed v = vb / denom;
  const Fixed w = vc / denom;
  return a + ab * v + ac * w;
}

FixedVec3 triangleNormal(const PhysicsTriangle& tri) {
  const FixedVec3 n = cross(tri.v1 - tri.v0, tri.v2 - tri.v0);
  const Fixed len_sq = dot(n, n);
  if (len_sq.raw() == 0) {
    return FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1));
  }
  return n / sqrt(len_sq);
}

ContactManifold collideSphereTriangle(const ColliderWorldShape& sphere, const PhysicsTriangle& tri) {
  ContactManifold result{};
  const FixedVec3 center = transformPoint(sphere.pose, FixedVec3{});
  const FixedVec3 closest = closestPointOnTriangle(tri.v0, tri.v1, tri.v2, center);
  const FixedVec3 delta = center - closest;
  const Fixed dist_sq = dot(delta, delta);
  const Fixed radius = sphere.sphere_radius;
  const Fixed radius_sq = radius * radius;
  if (dist_sq.raw() >= radius_sq.raw()) {
    return result;
  }
  Fixed dist = sqrt(dist_sq);
  FixedVec3 normal = triangleNormal(tri);
  if (dist.raw() > 0) {
    normal = delta / dist;
  }
  result.valid = true;
  result.normal = normal;
  result.penetration = radius - dist;
  result.point_on_a = center - normal * radius;
  return result;
}

ContactManifold collideCapsuleTriangle(const ColliderWorldShape& capsule, const PhysicsTriangle& tri) {
  ContactManifold result{};
  FixedVec3 seg_a{};
  FixedVec3 seg_b{};
  getCapsuleSegment(capsule, seg_a, seg_b);
  const FixedVec3 mid = (seg_a + seg_b) * Fixed::from_raw(Fixed::kOne / 2);
  const FixedVec3 closest_tri = closestPointOnTriangle(tri.v0, tri.v1, tri.v2, mid);
  const FixedVec3 closest_seg = closestPointOnSegment(seg_a, seg_b, closest_tri);
  const FixedVec3 closest = closestPointOnTriangle(tri.v0, tri.v1, tri.v2, closest_seg);
  const FixedVec3 delta = closest_seg - closest;
  const Fixed dist_sq = dot(delta, delta);
  const Fixed radius = capsule.capsule_radius;
  const Fixed radius_sq = radius * radius;
  if (dist_sq.raw() >= radius_sq.raw()) {
    return result;
  }
  Fixed dist = sqrt(dist_sq);
  FixedVec3 normal = triangleNormal(tri);
  if (dist.raw() > 0) {
    normal = delta / dist;
  }
  result.valid = true;
  result.normal = normal;
  result.penetration = radius - dist;
  result.point_on_a = closest_seg - normal * radius;
  return result;
}

ContactManifold collideBoxTriangle(const ColliderWorldShape& box, const PhysicsTriangle& tri) {
  ColliderWorldShape sphere{};
  sphere.shape = ColliderShape::Sphere;
  sphere.pose = box.pose;
  Fixed max_extent = box.box_half_extents.x;
  if (box.box_half_extents.y.raw() > max_extent.raw()) {
    max_extent = box.box_half_extents.y;
  }
  if (box.box_half_extents.z.raw() > max_extent.raw()) {
    max_extent = box.box_half_extents.z;
  }
  sphere.sphere_radius = max_extent;
  return collideSphereTriangle(sphere, tri);
}

// Collide cylinder (other) with triangle (mesh) using SAT against the actual
// cylinder surface (flat caps + side wall + rim). Normal points from cylinder
// toward triangle (other -> mesh), matching collideAgainstMesh's sign flip.
ContactManifold collideCylinderTriangle(const ColliderWorldShape& cyl, const PhysicsTriangle& tri) {
  ContactManifold result{};
  const Fixed r = cyl.cylinder_radius;
  const Fixed hh = cyl.cylinder_half_height;
  if (r.raw() <= 0 || hh.raw() <= 0) {
    return result;
  }

  const FixedVec3 v[3] = {
      toLocalPointEarly(cyl.pose, tri.v0),
      toLocalPointEarly(cyl.pose, tri.v1),
      toLocalPointEarly(cyl.pose, tri.v2),
  };
  const FixedVec3 edges[3] = {v[1] - v[0], v[2] - v[1], v[0] - v[2]};

  FixedVec3 u_e0{};
  FixedVec3 u_e2{};
  FixedVec3 tn{};
  if (!tryNormalizeAxis(edges[0], u_e0) || !tryNormalizeAxis(v[2] - v[0], u_e2) ||
      !tryNormalizeAxis(cross(u_e0, u_e2), tn)) {
    return result;
  }

  Fixed best_overlap = Fixed::from_int(1000000);
  FixedVec3 best_normal_local{};
  const FixedVec3 cyl_axis(Fixed::zero(), Fixed::zero(), Fixed::from_int(1));

  auto testAxis = [&](FixedVec3 raw_axis) -> bool {
    FixedVec3 axis{};
    if (!tryNormalizeAxis(raw_axis, axis)) {
      return true;
    }
    const Fixed h_cyl = cylinderSupportExtent(axis, r, hh);
    const Fixed p0 = dot(v[0], axis);
    const Fixed p1 = dot(v[1], axis);
    const Fixed p2 = dot(v[2], axis);
    const Fixed t_min = minFixed(p0, minFixed(p1, p2));
    const Fixed t_max = maxFixed(p0, maxFixed(p1, p2));
    const Fixed overlap_pos = h_cyl - t_min;
    const Fixed overlap_neg = t_max + h_cyl;
    if (overlap_pos.raw() <= 0 || overlap_neg.raw() <= 0) {
      return false;
    }
    Fixed overlap = overlap_pos;
    FixedVec3 directed = axis;
    if (overlap_neg.raw() < overlap_pos.raw()) {
      overlap = overlap_neg;
      directed = axis * Fixed::from_int(-1);
    } else if (overlap_neg.raw() == overlap_pos.raw() && dot(axis, tn).raw() >= 0) {
      directed = axis * Fixed::from_int(-1);
    }
    if (overlap.raw() < best_overlap.raw()) {
      best_overlap = overlap;
      best_normal_local = directed;
    }
    return true;
  };

  // 1) Triangle face normal and cylinder cap normal.
  if (!testAxis(tn) || !testAxis(cyl_axis)) {
    return result;
  }

  // 2) Cylinder axis x triangle edges and in-plane triangle edge normals.
  for (int i = 0; i < 3; ++i) {
    if (!testAxis(cross(cyl_axis, edges[i]))) {
      return result;
    }
    if (!testAxis(cross(tn, edges[i]))) {
      return result;
    }
  }

  // 3) Closest points on triangle to cylinder center and cap centers.
  const FixedVec3 cyl_refs[3] = {
      FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()),
      FixedVec3(Fixed::zero(), Fixed::zero(), hh),
      FixedVec3(Fixed::zero(), Fixed::zero(), -hh),
  };
  for (const FixedVec3& ref : cyl_refs) {
    const FixedVec3 q = closestPointOnTriangle(v[0], v[1], v[2], ref);
    if (!testAxis(FixedVec3(q.x, q.y, Fixed::zero()))) {
      return result;
    }
    const FixedVec3 closest_cyl = closestPointOnLocalCylinder(q, r, hh);
    if (!testAxis(q - closest_cyl)) {
      return result;
    }
  }

  // 4) Triangle vertices against cylinder side wall and caps.
  for (int i = 0; i < 3; ++i) {
    if (!testAxis(FixedVec3(v[i].x, v[i].y, Fixed::zero()))) {
      return result;
    }
    const FixedVec3 closest_cyl = closestPointOnLocalCylinder(v[i], r, hh);
    if (!testAxis(v[i] - closest_cyl)) {
      return result;
    }
  }

  // 5) Triangle edges against cylinder axis and circular cap rims.
  for (int i = 0; i < 3; ++i) {
    const FixedVec3 pa = v[i];
    const FixedVec3 pb = v[(i + 1) % 3];
    const FixedVec3 d = pb - pa;
    const Fixed dxy_sq = d.x * d.x + d.y * d.y;
    if (dxy_sq.raw() > kRayParallelEpsilonRaw) {
      Fixed t = -(pa.x * d.x + pa.y * d.y) / dxy_sq;
      t = minFixed(maxFixed(t, Fixed::zero()), Fixed::from_int(1));
      const FixedVec3 q = pa + d * t;
      if (!testAxis(FixedVec3(q.x, q.y, Fixed::zero()))) {
        return result;
      }
      const FixedVec3 closest_cyl = closestPointOnLocalCylinder(q, r, hh);
      if (!testAxis(q - closest_cyl)) {
        return result;
      }
    }
    if (!testAxis(segmentCylinderRimAxis(pa, pb, r, hh, Fixed::from_int(1)))) {
      return result;
    }
    if (!testAxis(segmentCylinderRimAxis(pa, pb, r, hh, Fixed::from_int(-1)))) {
      return result;
    }
  }

  if (best_overlap.raw() >= Fixed::from_int(1000000).raw()) {
    return result;
  }

  const FixedVec3 tri_ref = closestPointOnTriangle(v[0], v[1], v[2], FixedVec3{});
  result.valid = true;
  result.penetration = best_overlap;
  result.normal = transformDirection(cyl.pose, best_normal_local);
  result.point_on_a =
      transformPoint(cyl.pose, cylinderSurfacePointAlong(best_normal_local, tri_ref, r, hh));
  return result;
}

PhysicsTriangle triangleInWorld(const PhysicsTransform& pose, const PhysicsTriangle& local) {
  PhysicsTriangle world{};
  world.v0 = transformPoint(pose, local.v0);
  world.v1 = transformPoint(pose, local.v1);
  world.v2 = transformPoint(pose, local.v2);
  return world;
}

FixedVec3 minVec(FixedVec3 a, FixedVec3 b) {
  return FixedVec3(minFixed(a.x, b.x), minFixed(a.y, b.y), minFixed(a.z, b.z));
}

FixedVec3 maxVec(FixedVec3 a, FixedVec3 b) {
  return FixedVec3(maxFixed(a.x, b.x), maxFixed(a.y, b.y), maxFixed(a.z, b.z));
}

bool rotationIsIdentity(FixedQuat q) {
  return q.x.raw() == 0 && q.y.raw() == 0 && q.z.raw() == 0 && q.w.raw() == Fixed::kOne;
}

FixedAabb makeEmptyAabb() {
  const Fixed big = Fixed::from_int(1000000);
  return FixedAabb{FixedVec3(big, big, big), FixedVec3(-big, -big, -big)};
}

FixedAabb unionAabb(const FixedAabb& a, const FixedAabb& b) {
  return FixedAabb{minVec(a.min, b.min), maxVec(a.max, b.max)};
}

bool overlapsAabb(const FixedAabb& a, const FixedAabb& b) {
  return a.min.x.raw() <= b.max.x.raw() && a.max.x.raw() >= b.min.x.raw() &&
         a.min.y.raw() <= b.max.y.raw() && a.max.y.raw() >= b.min.y.raw() &&
         a.min.z.raw() <= b.max.z.raw() && a.max.z.raw() >= b.min.z.raw();
}

void expandAabb(FixedAabb& box, FixedVec3 p) {
  box.min = minVec(box.min, p);
  box.max = maxVec(box.max, p);
}

FixedAabb aabbFromTriangle(const PhysicsTriangle& tri) {
  return FixedAabb{minVec(minVec(tri.v0, tri.v1), tri.v2), maxVec(maxVec(tri.v0, tri.v1), tri.v2)};
}

FixedAabb transformAabbByPose(const PhysicsTransform& pose, const FixedAabb& local) {
  if (rotationIsIdentity(pose.rotation)) {
    if (pose.position.x.raw() == 0 && pose.position.y.raw() == 0 && pose.position.z.raw() == 0) {
      return local;
    }
    return FixedAabb{local.min + pose.position, local.max + pose.position};
  }
  FixedAabb out = makeEmptyAabb();
  const Fixed xs[2] = {local.min.x, local.max.x};
  const Fixed ys[2] = {local.min.y, local.max.y};
  const Fixed zs[2] = {local.min.z, local.max.z};
  for (int i = 0; i < 2; ++i) {
    for (int j = 0; j < 2; ++j) {
      for (int k = 0; k < 2; ++k) {
        expandAabb(out, transformPoint(pose, FixedVec3(xs[i], ys[j], zs[k])));
      }
    }
  }
  return out;
}

FixedAabb worldAabbToLocal(const PhysicsTransform& pose, const FixedAabb& world) {
  if (rotationIsIdentity(pose.rotation)) {
    if (pose.position.x.raw() == 0 && pose.position.y.raw() == 0 && pose.position.z.raw() == 0) {
      return world;
    }
    return FixedAabb{world.min - pose.position, world.max - pose.position};
  }
  const FixedQuat inv(Fixed::from_int(0) - pose.rotation.x, Fixed::from_int(0) - pose.rotation.y,
                      Fixed::from_int(0) - pose.rotation.z, pose.rotation.w);
  FixedAabb out = makeEmptyAabb();
  const Fixed xs[2] = {world.min.x, world.max.x};
  const Fixed ys[2] = {world.min.y, world.max.y};
  const Fixed zs[2] = {world.min.z, world.max.z};
  for (int i = 0; i < 2; ++i) {
    for (int j = 0; j < 2; ++j) {
      for (int k = 0; k < 2; ++k) {
        const FixedVec3 corner(xs[i], ys[j], zs[k]);
        expandAabb(out, rotateVec(inv, corner - pose.position));
      }
    }
  }
  return out;
}

FixedAabb computeShapeWorldAabb(const ColliderWorldShape& shape) {
  if (shape.shape == ColliderShape::Sphere) {
    const FixedVec3 center = transformPoint(shape.pose, FixedVec3{});
    const FixedVec3 extent(shape.sphere_radius, shape.sphere_radius, shape.sphere_radius);
    return FixedAabb{center - extent, center + extent};
  }
  if (shape.shape == ColliderShape::Capsule) {
    FixedVec3 seg_a{};
    FixedVec3 seg_b{};
    getCapsuleSegment(shape, seg_a, seg_b);
    const FixedVec3 extent(shape.capsule_radius, shape.capsule_radius, shape.capsule_radius);
    return FixedAabb{minVec(seg_a, seg_b) - extent, maxVec(seg_a, seg_b) + extent};
  }
  if (shape.shape == ColliderShape::Cylinder) {
    const Fixed r = shape.cylinder_radius;
    const Fixed hh = shape.cylinder_half_height;
    const FixedAabb local{FixedVec3(-r, -r, -hh), FixedVec3(r, r, hh)};
    return transformAabbByPose(shape.pose, local);
  }
  if (shape.shape == ColliderShape::Box) {
    const FixedVec3 he = shape.box_half_extents;
    const FixedAabb local{FixedVec3(-he.x, -he.y, -he.z), FixedVec3(he.x, he.y, he.z)};
    return transformAabbByPose(shape.pose, local);
  }
  if (shape.shape == ColliderShape::TriangleMesh) {
    if (shape.bvh != nullptr && !shape.bvh->nodes.empty()) {
      return transformAabbByPose(shape.pose, shape.bvh->nodes[0].bounds);
    }
    if (shape.triangles == nullptr || shape.triangle_count == 0) {
      return makeEmptyAabb();
    }
    FixedAabb local = aabbFromTriangle(shape.triangles[0]);
    for (uint32_t i = 1; i < shape.triangle_count; ++i) {
      local = unionAabb(local, aabbFromTriangle(shape.triangles[i]));
    }
    return transformAabbByPose(shape.pose, local);
  }
  return makeEmptyAabb();
}

bool rayHitsAabb(FixedVec3 origin, FixedVec3 dir, Fixed max_distance, const FixedAabb& box,
                 Fixed inflate) {
  const FixedVec3 bmin(box.min.x - inflate, box.min.y - inflate, box.min.z - inflate);
  const FixedVec3 bmax(box.max.x + inflate, box.max.y + inflate, box.max.z + inflate);
  Fixed tmin = Fixed::zero();
  Fixed tmax = max_distance;
  const Fixed comps[3] = {origin.x, origin.y, origin.z};
  const Fixed dirs[3] = {dir.x, dir.y, dir.z};
  const Fixed mn[3] = {bmin.x, bmin.y, bmin.z};
  const Fixed mx[3] = {bmax.x, bmax.y, bmax.z};
  for (int i = 0; i < 3; ++i) {
    if (absFixed(dirs[i]).raw() < kRayParallelEpsilonRaw) {
      if (comps[i].raw() < mn[i].raw() || comps[i].raw() > mx[i].raw()) {
        return false;
      }
      continue;
    }
    const Fixed inv_d = Fixed::from_int(1) / dirs[i];
    Fixed t1 = (mn[i] - comps[i]) * inv_d;
    Fixed t2 = (mx[i] - comps[i]) * inv_d;
    if (t1.raw() > t2.raw()) {
      const Fixed tmp = t1;
      t1 = t2;
      t2 = tmp;
    }
    if (t1.raw() > tmin.raw()) {
      tmin = t1;
    }
    if (t2.raw() < tmax.raw()) {
      tmax = t2;
    }
    if (tmin.raw() > tmax.raw()) {
      return false;
    }
  }
  return tmax.raw() >= 0;
}

FixedVec3 triangleCentroid(const PhysicsTriangle& tri) {
  const Fixed third = Fixed::from_int(1) / Fixed::from_int(3);
  return (tri.v0 + tri.v1 + tri.v2) * third;
}

int longestAabbAxis(const FixedAabb& box) {
  const Fixed ex = box.max.x - box.min.x;
  const Fixed ey = box.max.y - box.min.y;
  const Fixed ez = box.max.z - box.min.z;
  if (ex.raw() >= ey.raw() && ex.raw() >= ez.raw()) {
    return 0;
  }
  if (ey.raw() >= ez.raw()) {
    return 1;
  }
  return 2;
}

constexpr uint32_t kBvhLeafTris = 4;
constexpr int kBvhStack = 64;

uint32_t buildBvhNode(TriangleBvh& out, const PhysicsTriangle* triangles,
                      const std::vector<FixedVec3>& centroids, uint32_t begin, uint32_t count) {
  TriangleBvhNode node{};
  node.tri_begin = begin;
  node.tri_count = count;
  node.bounds = aabbFromTriangle(triangles[out.indices[begin]]);
  for (uint32_t i = 1; i < count; ++i) {
    node.bounds = unionAabb(node.bounds, aabbFromTriangle(triangles[out.indices[begin + i]]));
  }

  const uint32_t self = static_cast<uint32_t>(out.nodes.size());
  out.nodes.push_back(node);
  if (count <= kBvhLeafTris) {
    return self;
  }

  const int axis = longestAabbAxis(out.nodes[self].bounds);
  const uint32_t mid = begin + count / 2;
  std::nth_element(out.indices.begin() + static_cast<std::ptrdiff_t>(begin),
                   out.indices.begin() + static_cast<std::ptrdiff_t>(mid),
                   out.indices.begin() + static_cast<std::ptrdiff_t>(begin + count),
                   [&](uint32_t ia, uint32_t ib) {
                     const FixedVec3& ca = centroids[ia];
                     const FixedVec3& cb = centroids[ib];
                     const int64_t a =
                         axis == 0 ? ca.x.raw() : (axis == 1 ? ca.y.raw() : ca.z.raw());
                     const int64_t b =
                         axis == 0 ? cb.x.raw() : (axis == 1 ? cb.y.raw() : cb.z.raw());
                     return a < b;
                   });

  const uint32_t left_count = mid - begin;
  const uint32_t right_count = count - left_count;
  if (left_count == 0 || right_count == 0) {
    return self;
  }

  const uint32_t left = buildBvhNode(out, triangles, centroids, begin, left_count);
  const uint32_t right = buildBvhNode(out, triangles, centroids, mid, right_count);
  out.nodes[self].left = left;
  out.nodes[self].right = right;
  return self;
}

template <typename Fn>
void forEachAabbTriangle(const ColliderWorldShape& mesh, const FixedAabb& local_query, Fn&& fn) {
  if (mesh.triangles == nullptr || mesh.triangle_count == 0) {
    return;
  }
  if (mesh.bvh == nullptr || mesh.bvh->nodes.empty()) {
    for (uint32_t i = 0; i < mesh.triangle_count; ++i) {
      fn(i);
    }
    return;
  }
  uint32_t stack[kBvhStack];
  int sp = 0;
  stack[sp++] = 0;
  while (sp > 0) {
    const TriangleBvhNode& node = mesh.bvh->nodes[stack[--sp]];
    if (!overlapsAabb(node.bounds, local_query)) {
      continue;
    }
    if (node.left == UINT32_MAX || sp >= kBvhStack - 2) {
      for (uint32_t i = 0; i < node.tri_count; ++i) {
        fn(mesh.bvh->indices[node.tri_begin + i]);
      }
      continue;
    }
    stack[sp++] = node.left;
    if (node.right != UINT32_MAX) {
      stack[sp++] = node.right;
    }
  }
}

template <typename Fn>
void forEachRayTriangle(const ColliderWorldShape& mesh, FixedVec3 local_origin, FixedVec3 local_dir,
                        Fixed max_distance, Fixed inflate, Fn&& fn) {
  if (mesh.triangles == nullptr || mesh.triangle_count == 0) {
    return;
  }
  if (mesh.bvh == nullptr || mesh.bvh->nodes.empty()) {
    for (uint32_t i = 0; i < mesh.triangle_count; ++i) {
      fn(i);
    }
    return;
  }
  uint32_t stack[kBvhStack];
  int sp = 0;
  stack[sp++] = 0;
  while (sp > 0) {
    const TriangleBvhNode& node = mesh.bvh->nodes[stack[--sp]];
    if (!rayHitsAabb(local_origin, local_dir, max_distance, node.bounds, inflate)) {
      continue;
    }
    if (node.left == UINT32_MAX || sp >= kBvhStack - 2) {
      for (uint32_t i = 0; i < node.tri_count; ++i) {
        fn(mesh.bvh->indices[node.tri_begin + i]);
      }
      continue;
    }
    stack[sp++] = node.left;
    if (node.right != UINT32_MAX) {
      stack[sp++] = node.right;
    }
  }
}

FixedVec3 toLocalPoint(const PhysicsTransform& pose, FixedVec3 world) {
  if (rotationIsIdentity(pose.rotation)) {
    return world - pose.position;
  }
  const FixedQuat inv(Fixed::from_int(0) - pose.rotation.x, Fixed::from_int(0) - pose.rotation.y,
                      Fixed::from_int(0) - pose.rotation.z, pose.rotation.w);
  return rotateVec(inv, world - pose.position);
}

FixedVec3 toLocalDir(const PhysicsTransform& pose, FixedVec3 world_dir) {
  if (rotationIsIdentity(pose.rotation)) {
    return world_dir;
  }
  const FixedQuat inv(Fixed::from_int(0) - pose.rotation.x, Fixed::from_int(0) - pose.rotation.y,
                      Fixed::from_int(0) - pose.rotation.z, pose.rotation.w);
  return rotateVec(inv, world_dir);
}

ContactManifold collideAgainstMesh(const ColliderWorldShape& other, const ColliderWorldShape& mesh,
                                   bool other_is_a) {
  ContactManifold best{};
  if (mesh.triangles == nullptr || mesh.triangle_count == 0) {
    return best;
  }
  ShapecastTrace::recordCollideMesh(mesh.triangle_count);
  const FixedAabb other_world = computeShapeWorldAabb(other);
  const FixedAabb other_local = worldAabbToLocal(mesh.pose, other_world);
  forEachAabbTriangle(mesh, other_local, [&](uint32_t i) {
    const PhysicsTriangle tri = triangleInWorld(mesh.pose, mesh.triangles[i]);
    ContactManifold hit{};
    if (other.shape == ColliderShape::Sphere) {
      hit = collideSphereTriangle(other, tri);
    } else if (other.shape == ColliderShape::Capsule) {
      hit = collideCapsuleTriangle(other, tri);
    } else if (other.shape == ColliderShape::Box) {
      hit = collideBoxTriangle(other, tri);
    } else if (other.shape == ColliderShape::Cylinder) {
      hit = collideCylinderTriangle(other, tri);
    }
    if (!hit.valid) {
      return;
    }
    if (!best.valid || hit.penetration.raw() > best.penetration.raw()) {
      best = hit;
    }
  });
  if (best.valid && !other_is_a) {
    best.normal = best.normal * Fixed::from_int(-1);
  }
  return best;
}

bool rayTriangle(FixedVec3 origin, FixedVec3 dir, Fixed max_distance, const PhysicsTriangle& tri,
                 Fixed& out_t, FixedVec3& out_normal) {
  const FixedVec3 e1 = tri.v1 - tri.v0;
  const FixedVec3 e2 = tri.v2 - tri.v0;
  const FixedVec3 pvec = cross(dir, e2);
  const Fixed det = dot(e1, pvec);
  if (absFixed(det).raw() < kRayParallelEpsilonRaw) {
    return false;
  }
  const Fixed inv_det = Fixed::from_int(1) / det;
  const FixedVec3 tvec = origin - tri.v0;
  const Fixed u = dot(tvec, pvec) * inv_det;
  if (u.raw() < 0 || u.raw() > Fixed::from_int(1).raw()) {
    return false;
  }
  const FixedVec3 qvec = cross(tvec, e1);
  const Fixed v = dot(dir, qvec) * inv_det;
  if (v.raw() < 0 || (u + v).raw() > Fixed::from_int(1).raw()) {
    return false;
  }
  const Fixed t = dot(e2, qvec) * inv_det;
  if (t.raw() < 0 || t.raw() > max_distance.raw()) {
    return false;
  }
  out_t = t;
  out_normal = triangleNormal(tri);
  if (dot(out_normal, dir).raw() > 0) {
    out_normal = out_normal * Fixed::from_int(-1);
  }
  return true;
}

bool rayTriangleOneSided(FixedVec3 origin, FixedVec3 dir, Fixed max_distance,
                         const PhysicsTriangle& tri, FixedVec3 outward_normal,
                         Fixed& out_t, FixedVec3& out_normal) {
  if (dot(dir, outward_normal).raw() >= 0) {
    return false;
  }
  const FixedVec3 e1 = tri.v1 - tri.v0;
  const FixedVec3 e2 = tri.v2 - tri.v0;
  const FixedVec3 pvec = cross(dir, e2);
  const Fixed det = dot(e1, pvec);
  if (absFixed(det).raw() < kRayParallelEpsilonRaw) {
    return false;
  }
  const Fixed inv_det = Fixed::from_int(1) / det;
  const FixedVec3 tvec = origin - tri.v0;
  const Fixed u = dot(tvec, pvec) * inv_det;
  if (u.raw() < 0 || u.raw() > Fixed::from_int(1).raw()) {
    return false;
  }
  const FixedVec3 qvec = cross(tvec, e1);
  const Fixed v = dot(dir, qvec) * inv_det;
  if (v.raw() < 0 || (u + v).raw() > Fixed::from_int(1).raw()) {
    return false;
  }
  const Fixed t = dot(e2, qvec) * inv_det;
  if (t.raw() < 0 || t.raw() > max_distance.raw()) {
    return false;
  }
  out_t = t;
  out_normal = outward_normal;
  return true;
}

bool raySphere(FixedVec3 origin, FixedVec3 dir, Fixed max_distance, FixedVec3 center, Fixed radius,
               Fixed& out_t, FixedVec3& out_normal, bool entry_only = false);

bool rayFiniteCylinder(FixedVec3 origin, FixedVec3 dir, Fixed max_distance, FixedVec3 a, FixedVec3 b,
                       Fixed radius, Fixed& out_t, FixedVec3& out_normal,
                       bool entry_only = false) {
  const FixedVec3 ba = b - a;
  const Fixed baba = dot(ba, ba);
  if (baba.raw() == 0 || radius.raw() <= 0) {
    return false;
  }
  const FixedVec3 oa = origin - a;
  const FixedVec3 v = cross(dir, ba);
  const FixedVec3 q = cross(oa, ba);
  const Fixed a_q = dot(v, v);
  if (a_q.raw() == 0) {
    return false;
  }
  const Fixed b_q = Fixed::from_int(2) * dot(q, v);
  const Fixed c_q = dot(q, q) - radius * radius * baba;
  const Fixed disc = b_q * b_q - Fixed::from_int(4) * a_q * c_q;
  if (disc.raw() < 0) {
    return false;
  }
  const Fixed sqrt_disc = sqrt(disc);
  const Fixed two_a = Fixed::from_int(2) * a_q;
  Fixed t = (-b_q - sqrt_disc) / two_a;
  if (t.raw() < 0) {
    if (entry_only) {
      return false;
    }
    t = (-b_q + sqrt_disc) / two_a;
  }
  if (t.raw() < 0 || t.raw() > max_distance.raw()) {
    return false;
  }
  const FixedVec3 hit = origin + dir * t;
  const Fixed s = dot(hit - a, ba) / baba;
  if (s.raw() <= 0 || s.raw() >= Fixed::from_int(1).raw()) {
    return false;
  }
  const FixedVec3 axis_pt = a + ba * s;
  const FixedVec3 n = hit - axis_pt;
  const Fixed n_len_sq = dot(n, n);
  out_t = t;
  out_normal = n_len_sq.raw() == 0 ? FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1))
                                   : n / sqrt(n_len_sq);
  return true;
}

FixedVec3 cylinderInsideOutwardNormal(FixedVec3 lo, Fixed r, Fixed hh) {
  const Fixed radial_sq = lo.x * lo.x + lo.y * lo.y;
  const Fixed radial = radial_sq.raw() > 0 ? sqrt(radial_sq) : Fixed::zero();
  const Fixed radial_gap = r - radial;
  const Fixed cap_gap = hh - absFixed(lo.z);
  if (cap_gap.raw() <= radial_gap.raw() || radial.raw() == 0) {
    const Fixed z_sign = lo.z.raw() < 0 ? Fixed::from_int(-1) : Fixed::from_int(1);
    return FixedVec3(Fixed::zero(), Fixed::zero(), z_sign);
  }
  return FixedVec3(lo.x / radial, lo.y / radial, Fixed::zero());
}

bool rayCylinder(FixedVec3 origin, FixedVec3 dir, Fixed max_distance,
                 const ColliderWorldShape& shape, Fixed& out_t, FixedVec3& out_normal,
                 bool sweep_mode = false, bool* out_escaping = nullptr) {
  const Fixed r = shape.cylinder_radius;
  const Fixed hh = shape.cylinder_half_height;
  if (r.raw() <= 0 || hh.raw() <= 0) {
    return false;
  }
  const FixedVec3 lo = toLocalPoint(shape.pose, origin);
  const FixedVec3 ld = toLocalDir(shape.pose, dir);

  // Start-inside check.
  if (absFixed(lo.z).raw() <= hh.raw() && (lo.x * lo.x + lo.y * lo.y).raw() <= (r * r).raw()) {
    if (sweep_mode) {
      const FixedVec3 outward = transformDirection(shape.pose, cylinderInsideOutwardNormal(lo, r, hh));
      if (dot(dir, outward).raw() < -kStartInsideDotEpsilonRaw) {
        out_t = Fixed::zero();
        out_normal = outward;
        return true;
      }
      if (out_escaping != nullptr) {
        *out_escaping = true;
      }
      return false;
    }
    out_t = Fixed::zero();
    const FixedVec3 local_n = FixedVec3(-ld.x, -ld.y, -ld.z);
    const Fixed n_sq = dot(local_n, local_n);
    out_normal = n_sq.raw() > 0 ? transformDirection(shape.pose, local_n / sqrt(n_sq))
                                : transformDirection(shape.pose,
                                                     FixedVec3(Fixed::zero(), Fixed::zero(),
                                                               Fixed::from_int(1)));
    return true;
  }

  bool hit = false;
  Fixed best_t = max_distance;
  FixedVec3 best_local_n{};

  // 1) Infinite side wall x^2 + y^2 = r^2 clipped to |z| <= hh.
  const Fixed a_q = ld.x * ld.x + ld.y * ld.y;
  if (a_q.raw() > kRayParallelEpsilonRaw) {
    const Fixed b_q = Fixed::from_int(2) * (lo.x * ld.x + lo.y * ld.y);
    const Fixed c_q = lo.x * lo.x + lo.y * lo.y - r * r;
    const Fixed disc = b_q * b_q - Fixed::from_int(4) * a_q * c_q;
    if (disc.raw() >= 0) {
      const Fixed sqrt_disc = sqrt(disc);
      const Fixed two_a = Fixed::from_int(2) * a_q;
      Fixed t = (-b_q - sqrt_disc) / two_a;
      if (t.raw() < 0 && !sweep_mode) {
        t = (-b_q + sqrt_disc) / two_a;
      }
      if (t.raw() >= 0 && t.raw() <= best_t.raw()) {
        const FixedVec3 hp = lo + ld * t;
        if (absFixed(hp.z).raw() <= hh.raw()) {
          const Fixed radial_sq = hp.x * hp.x + hp.y * hp.y;
          const Fixed radial = radial_sq.raw() > 0 ? sqrt(radial_sq) : Fixed::from_int(1);
          hit = true;
          best_t = t;
          best_local_n = FixedVec3(hp.x / radial, hp.y / radial, Fixed::zero());
        }
      }
    }
  }

  // 2) Flat circular caps at z = +hh and z = -hh.
  if (absFixed(ld.z).raw() > kRayParallelEpsilonRaw) {
    const Fixed cap_zs[2] = {hh, -hh};
    const Fixed cap_ns[2] = {Fixed::from_int(1), Fixed::from_int(-1)};
    for (int i = 0; i < 2; ++i) {
      if (sweep_mode && (ld.z * cap_ns[i]).raw() >= 0) {
        continue;
      }
      const Fixed t = (cap_zs[i] - lo.z) / ld.z;
      if (t.raw() < 0 || t.raw() > best_t.raw()) {
        continue;
      }
      const FixedVec3 hp = lo + ld * t;
      if ((hp.x * hp.x + hp.y * hp.y).raw() <= (r * r).raw()) {
        hit = true;
        best_t = t;
        best_local_n = FixedVec3(Fixed::zero(), Fixed::zero(), cap_ns[i]);
      }
    }
  }

  if (!hit) {
    return false;
  }
  out_t = best_t;
  out_normal = transformDirection(shape.pose, best_local_n);
  return true;
}

bool rayCapsule(FixedVec3 origin, FixedVec3 dir, Fixed max_distance, FixedVec3 a, FixedVec3 b,
                Fixed radius, Fixed& out_t, FixedVec3& out_normal,
                bool entry_only = false, bool* out_escaping = nullptr) {
  if (entry_only && out_escaping != nullptr) {
    const FixedVec3 cp = closestPointOnSegment(a, b, origin);
    const FixedVec3 delta = origin - cp;
    const Fixed dist_sq = dot(delta, delta);
    if (dist_sq.raw() <= (radius * radius).raw()) {
      const FixedVec3 outward =
          dist_sq.raw() > 0 ? delta / sqrt(dist_sq)
                            : FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1));
      if (dot(dir, outward).raw() < -kStartInsideDotEpsilonRaw) {
        out_t = Fixed::zero();
        out_normal = outward;
        return true;
      }
      *out_escaping = true;
      return false;
    }
  }
  bool hit = false;
  Fixed best_t = max_distance;
  FixedVec3 best_n{};
  Fixed t = Fixed::zero();
  FixedVec3 n{};
  if (raySphere(origin, dir, max_distance, a, radius, t, n, entry_only) &&
      (!hit || t.raw() < best_t.raw())) {
    hit = true;
    best_t = t;
    best_n = n;
  }
  if (raySphere(origin, dir, max_distance, b, radius, t, n, entry_only) &&
      (!hit || t.raw() < best_t.raw())) {
    hit = true;
    best_t = t;
    best_n = n;
  }
  if (rayFiniteCylinder(origin, dir, max_distance, a, b, radius, t, n, entry_only) &&
      (!hit || t.raw() < best_t.raw())) {
    hit = true;
    best_t = t;
    best_n = n;
  }
  if (!hit) {
    return false;
  }
  out_t = best_t;
  out_normal = best_n;
  return true;
}

bool raySphere(FixedVec3 origin, FixedVec3 dir, Fixed max_distance, FixedVec3 center, Fixed radius,
               Fixed& out_t, FixedVec3& out_normal, bool entry_only) {
  const FixedVec3 oc = origin - center;
  const Fixed a = dot(dir, dir);
  if (a.raw() == 0) {
    return false;
  }
  const Fixed b = Fixed::from_int(2) * dot(oc, dir);
  const Fixed c = dot(oc, oc) - radius * radius;
  const Fixed disc = b * b - Fixed::from_int(4) * a * c;
  if (disc.raw() < 0) {
    return false;
  }
  const Fixed sqrt_disc = sqrt(disc);
  const Fixed two_a = Fixed::from_int(2) * a;
  Fixed t = (-b - sqrt_disc) / two_a;
  if (t.raw() < 0) {
    if (entry_only) {
      return false;
    }
    t = (-b + sqrt_disc) / two_a;
  }
  if (t.raw() < 0 || t.raw() > max_distance.raw()) {
    return false;
  }
  out_t = t;
  const FixedVec3 point = origin + dir * t;
  const FixedVec3 n = point - center;
  const Fixed n_len_sq = dot(n, n);
  out_normal = n_len_sq.raw() == 0 ? FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1))
                                   : n / sqrt(n_len_sq);
  return true;
}

bool rayBox(FixedVec3 origin, FixedVec3 dir, Fixed max_distance, const ColliderWorldShape& box,
            Fixed& out_t, FixedVec3& out_normal,
            bool sweep_mode = false, bool* out_escaping = nullptr) {
  const FixedVec3 center = transformPoint(box.pose, FixedVec3{});
  const FixedQuat inv(Fixed::from_int(0) - box.pose.rotation.x, Fixed::from_int(0) - box.pose.rotation.y,
                      Fixed::from_int(0) - box.pose.rotation.z, box.pose.rotation.w);
  const FixedVec3 local_origin = rotateVec(inv, origin - center);
  const FixedVec3 local_dir = rotateVec(inv, dir);
  const FixedVec3 he = box.box_half_extents;

  if (sweep_mode &&
      absFixed(local_origin.x).raw() <= he.x.raw() &&
      absFixed(local_origin.y).raw() <= he.y.raw() &&
      absFixed(local_origin.z).raw() <= he.z.raw()) {
    const Fixed gaps[3] = {
        he.x - absFixed(local_origin.x),
        he.y - absFixed(local_origin.y),
        he.z - absFixed(local_origin.z),
    };
    const Fixed coords[3] = {local_origin.x, local_origin.y, local_origin.z};
    int axis = 0;
    if (gaps[1].raw() < gaps[axis].raw()) {
      axis = 1;
    }
    if (gaps[2].raw() < gaps[axis].raw()) {
      axis = 2;
    }
    FixedVec3 local_n{};
    const Fixed sign = coords[axis].raw() < 0 ? Fixed::from_int(-1) : Fixed::from_int(1);
    if (axis == 0) {
      local_n.x = sign;
    } else if (axis == 1) {
      local_n.y = sign;
    } else {
      local_n.z = sign;
    }
    const FixedVec3 outward = transformDirection(box.pose, local_n);
    if (dot(dir, outward).raw() < -kStartInsideDotEpsilonRaw) {
      out_t = Fixed::zero();
      out_normal = outward;
      return true;
    }
    if (out_escaping != nullptr) {
      *out_escaping = true;
    }
    return false;
  }

  Fixed tmin = Fixed::zero();
  Fixed tmax = max_distance;
  int hit_axis = 2;
  int hit_sign = 1;

  const Fixed comps[3] = {local_origin.x, local_origin.y, local_origin.z};
  const Fixed dirs[3] = {local_dir.x, local_dir.y, local_dir.z};
  const Fixed extents[3] = {he.x, he.y, he.z};
  for (int i = 0; i < 3; ++i) {
    if (absFixed(dirs[i]).raw() < kRayParallelEpsilonRaw) {
      if (absFixed(comps[i]).raw() > extents[i].raw()) {
        return false;
      }
      continue;
    }
    const Fixed inv_d = Fixed::from_int(1) / dirs[i];
    Fixed t1 = (-extents[i] - comps[i]) * inv_d;
    Fixed t2 = (extents[i] - comps[i]) * inv_d;
    int sign = -1;
    if (t1.raw() > t2.raw()) {
      const Fixed tmp = t1;
      t1 = t2;
      t2 = tmp;
      sign = 1;
    }
    if (t1.raw() > tmin.raw()) {
      tmin = t1;
      hit_axis = i;
      hit_sign = sign;
    }
    if (t2.raw() < tmax.raw()) {
      tmax = t2;
    }
    if (tmin.raw() > tmax.raw()) {
      return false;
    }
  }
  if (tmin.raw() < 0) {
    if (sweep_mode || tmax.raw() < 0 || tmax.raw() > max_distance.raw()) {
      return false;
    }
    out_t = tmax;
  } else {
    if (tmin.raw() > max_distance.raw()) {
      return false;
    }
    out_t = tmin;
  }
  FixedVec3 local_n{};
  if (hit_axis == 0) {
    local_n.x = Fixed::from_int(hit_sign);
  } else if (hit_axis == 1) {
    local_n.y = Fixed::from_int(hit_sign);
  } else {
    local_n.z = Fixed::from_int(hit_sign);
  }
  out_normal = transformDirection(box.pose, local_n);
  return true;
}

void considerHit(bool& hit, Fixed& best_t, FixedVec3& best_n, FixedVec3& best_p, Fixed t,
                 FixedVec3 n, FixedVec3 p) {
  if (!hit || t.raw() < best_t.raw()) {
    hit = true;
    best_t = t;
    best_n = n;
    best_p = p;
  }
}

void considerInflatedTriangleRay(FixedVec3 origin, FixedVec3 dir, Fixed max_distance, Fixed radius,
                                 const PhysicsTriangle& tri, bool& hit, Fixed& best_t,
                                 FixedVec3& best_n, FixedVec3& best_p) {
  const FixedVec3 tn = triangleNormal(tri);
  for (int side = 0; side < 2; ++side) {
    const Fixed sign = side == 0 ? Fixed::from_int(1) : Fixed::from_int(-1);
    const FixedVec3 outward_n = tn * sign;
    const FixedVec3 offset = outward_n * radius;
    PhysicsTriangle inflated{};
    inflated.v0 = tri.v0 + offset;
    inflated.v1 = tri.v1 + offset;
    inflated.v2 = tri.v2 + offset;
    Fixed t = Fixed::zero();
    FixedVec3 n{};
    if (rayTriangleOneSided(origin, dir, max_distance, inflated, outward_n, t, n)) {
      considerHit(hit, best_t, best_n, best_p, t, n, origin + dir * t);
    }
  }
  const FixedVec3 edge_a[2] = {tri.v0, tri.v1};
  const FixedVec3 edge_b[2] = {tri.v1, tri.v2};
  const FixedVec3 edge_c[2] = {tri.v2, tri.v0};
  const FixedVec3* edges[3] = {edge_a, edge_b, edge_c};
  for (const FixedVec3* edge : edges) {
    Fixed t = Fixed::zero();
    FixedVec3 n{};
    if (rayCapsule(origin, dir, max_distance, edge[0], edge[1], radius, t, n, true)) {
      considerHit(hit, best_t, best_n, best_p, t, n, origin + dir * t);
    }
  }
}

Fixed clamp01(Fixed value) {
  if (value.raw() < 0) {
    return Fixed::zero();
  }
  if (value.raw() > Fixed::from_int(1).raw()) {
    return Fixed::from_int(1);
  }
  return value;
}

void closestPointsOnSegments(FixedVec3 p1, FixedVec3 q1, FixedVec3 p2, FixedVec3 q2,
                             FixedVec3& out1, FixedVec3& out2) {
  const FixedVec3 d1 = q1 - p1;
  const FixedVec3 d2 = q2 - p2;
  const FixedVec3 r = p1 - p2;
  const Fixed a = dot(d1, d1);
  const Fixed e = dot(d2, d2);
  const Fixed f = dot(d2, r);
  Fixed s = Fixed::zero();
  Fixed t = Fixed::zero();
  if (a.raw() <= kRayParallelEpsilonRaw && e.raw() <= kRayParallelEpsilonRaw) {
    out1 = p1;
    out2 = p2;
    return;
  }
  if (a.raw() <= kRayParallelEpsilonRaw) {
    t = clamp01(f / e);
  } else {
    const Fixed c = dot(d1, r);
    if (e.raw() <= kRayParallelEpsilonRaw) {
      s = clamp01((Fixed::zero() - c) / a);
    } else {
      const Fixed b = dot(d1, d2);
      const Fixed denom = a * e - b * b;
      if (denom.raw() != 0) {
        s = clamp01((b * f - c * e) / denom);
      }
      t = (b * s + f) / e;
      if (t.raw() < 0) {
        t = Fixed::zero();
        s = clamp01((Fixed::zero() - c) / a);
      } else if (t.raw() > Fixed::from_int(1).raw()) {
        t = Fixed::from_int(1);
        s = clamp01((b - c) / a);
      }
    }
  }
  out1 = p1 + d1 * s;
  out2 = p2 + d2 * t;
}

void considerCapsuleShaftAgainstTriangle(FixedVec3 seg_a, FixedVec3 seg_b, FixedVec3 dir,
                                         Fixed max_distance, Fixed radius,
                                         const PhysicsTriangle& tri, bool& hit, Fixed& best_t,
                                         FixedVec3& best_n, FixedVec3& best_p) {
  const FixedVec3 ba = seg_b - seg_a;
  if (dot(ba, ba).raw() <= kRayParallelEpsilonRaw) {
    return;
  }
  const FixedVec3 tn = triangleNormal(tri);
  const Fixed denom = dot(ba, tn);
  if (absFixed(denom).raw() >= kRayParallelEpsilonRaw) {
    for (int side = 0; side < 2; ++side) {
      const Fixed sign = side == 0 ? Fixed::from_int(1) : Fixed::from_int(-1);
      const FixedVec3 outward_n = tn * sign;
      const FixedVec3 offset = outward_n * radius;
      PhysicsTriangle inflated{};
      inflated.v0 = tri.v0 + offset;
      inflated.v1 = tri.v1 + offset;
      inflated.v2 = tri.v2 + offset;
      const Fixed dist_a = dot(seg_a - inflated.v0, tn);
      const Fixed s = (Fixed::zero() - dist_a) / denom;
      if (s.raw() <= 0 || s.raw() >= Fixed::from_int(1).raw()) {
        continue;
      }
      const FixedVec3 p = seg_a + ba * s;
      Fixed t = Fixed::zero();
      FixedVec3 n{};
      if (rayTriangleOneSided(p, dir, max_distance, inflated, outward_n, t, n)) {
        considerHit(hit, best_t, best_n, best_p, t, n, p + dir * t);
      }
    }
  }
  const FixedVec3 edge_a[2] = {tri.v0, tri.v1};
  const FixedVec3 edge_b[2] = {tri.v1, tri.v2};
  const FixedVec3 edge_c[2] = {tri.v2, tri.v0};
  const FixedVec3* edges[3] = {edge_a, edge_b, edge_c};
  const Fixed ab_len_sq = dot(ba, ba);
  for (const FixedVec3* edge : edges) {
    FixedVec3 on_seg{};
    FixedVec3 on_edge{};
    closestPointsOnSegments(seg_a, seg_b, edge[0], edge[1], on_seg, on_edge);
    const Fixed u = dot(on_seg - seg_a, ba) / ab_len_sq;
    if (u.raw() <= 0 || u.raw() >= Fixed::from_int(1).raw()) {
      continue;
    }
    Fixed t = Fixed::zero();
    FixedVec3 n{};
    if (rayCapsule(on_seg, dir, max_distance, edge[0], edge[1], radius, t, n, true)) {
      considerHit(hit, best_t, best_n, best_p, t, n, on_seg + dir * t);
    }
  }
}

ContactManifold dispatchPair(const ColliderWorldShape& a, const ColliderWorldShape& b) {
  const ColliderShape shape_a = a.shape;
  const ColliderShape shape_b = b.shape;

  if (shape_a == ColliderShape::TriangleMesh && shape_b == ColliderShape::TriangleMesh) {
    return ContactManifold{};
  }
  if (shape_a == ColliderShape::TriangleMesh) {
    return collideAgainstMesh(b, a, false);
  }
  if (shape_b == ColliderShape::TriangleMesh) {
    return collideAgainstMesh(a, b, true);
  }

  if (shape_a == ColliderShape::Box && shape_b == ColliderShape::Box) {
    return collideBoxBox(a, b);
  }
  if (shape_a == ColliderShape::Sphere && shape_b == ColliderShape::Sphere) {
    return collideSphereSphere(a, b);
  }
  if (shape_a == ColliderShape::Sphere && shape_b == ColliderShape::Box) {
    return collideSphereBox(a, b);
  }
  if (shape_a == ColliderShape::Box && shape_b == ColliderShape::Sphere) {
    ContactManifold flipped = collideSphereBox(b, a);
    if (flipped.valid) {
      flipped.normal = flipped.normal * Fixed::from_int(-1);
    }
    return flipped;
  }
  if (shape_a == ColliderShape::Capsule && shape_b == ColliderShape::Capsule) {
    return collideCapsuleCapsule(a, b);
  }
  if (shape_a == ColliderShape::Capsule && shape_b == ColliderShape::Sphere) {
    return collideCapsuleSphere(a, b);
  }
  if (shape_a == ColliderShape::Sphere && shape_b == ColliderShape::Capsule) {
    ContactManifold flipped = collideCapsuleSphere(b, a);
    if (flipped.valid) {
      flipped.normal = flipped.normal * Fixed::from_int(-1);
    }
    return flipped;
  }
  if (shape_a == ColliderShape::Capsule && shape_b == ColliderShape::Box) {
    return collideCapsuleBox(a, b);
  }
  if (shape_a == ColliderShape::Box && shape_b == ColliderShape::Capsule) {
    ContactManifold flipped = collideCapsuleBox(b, a);
    if (flipped.valid) {
      flipped.normal = flipped.normal * Fixed::from_int(-1);
    }
    return flipped;
  }
  if (shape_a == ColliderShape::Cylinder && shape_b == ColliderShape::Sphere) {
    return collideCylinderSphere(a, b);
  }
  if (shape_a == ColliderShape::Sphere && shape_b == ColliderShape::Cylinder) {
    ContactManifold flipped = collideCylinderSphere(b, a);
    if (flipped.valid) {
      flipped.normal = flipped.normal * Fixed::from_int(-1);
    }
    return flipped;
  }
  if (shape_a == ColliderShape::Cylinder && shape_b == ColliderShape::Capsule) {
    return collideCylinderCapsule(a, b);
  }
  if (shape_a == ColliderShape::Capsule && shape_b == ColliderShape::Cylinder) {
    ContactManifold flipped = collideCylinderCapsule(b, a);
    if (flipped.valid) {
      flipped.normal = flipped.normal * Fixed::from_int(-1);
    }
    return flipped;
  }
  if (shape_a == ColliderShape::Cylinder && shape_b == ColliderShape::Box) {
    return collideCylinderBox(a, b);
  }
  if (shape_a == ColliderShape::Box && shape_b == ColliderShape::Cylinder) {
    ContactManifold flipped = collideCylinderBox(b, a);
    if (flipped.valid) {
      flipped.normal = flipped.normal * Fixed::from_int(-1);
    }
    return flipped;
  }
  if (shape_a == ColliderShape::Cylinder && shape_b == ColliderShape::Cylinder) {
    return collideCylinderCylinder(a, b);
  }

  return ContactManifold{};
}

}  // namespace

void buildTriangleBvh(const PhysicsTriangle* triangles, uint32_t triangle_count, TriangleBvh& out) {
  out.nodes.clear();
  out.indices.clear();
  if (triangles == nullptr || triangle_count == 0) {
    return;
  }
  out.indices.resize(triangle_count);
  std::vector<FixedVec3> centroids(triangle_count);
  for (uint32_t i = 0; i < triangle_count; ++i) {
    out.indices[i] = i;
    centroids[i] = triangleCentroid(triangles[i]);
  }
  out.nodes.reserve(triangle_count * 2);
  buildBvhNode(out, triangles, centroids, 0, triangle_count);
}

bool aabbOverlaps(const FixedAabb& a, const FixedAabb& b) { return overlapsAabb(a, b); }

FixedAabb aabbUnion(const FixedAabb& a, const FixedAabb& b) { return unionAabb(a, b); }

FixedAabb shapeWorldAabb(const ColliderWorldShape& shape) { return computeShapeWorldAabb(shape); }

ContactManifold collide(const ColliderWorldShape& a, const ColliderWorldShape& b) {
  return dispatchPair(a, b);
}

bool raycastShape(const ColliderWorldShape& shape, FixedVec3 origin, FixedVec3 direction,
                  Fixed max_distance, Fixed& out_t, FixedVec3& out_point, FixedVec3& out_normal) {
  const Fixed dir_len_sq = dot(direction, direction);
  if (dir_len_sq.raw() == 0 || max_distance.raw() <= 0) {
    return false;
  }
  const FixedVec3 dir = direction / sqrt(dir_len_sq);
  bool hit = false;
  Fixed best_t = max_distance;
  FixedVec3 best_n{};

  if (shape.shape == ColliderShape::Sphere) {
    hit = raySphere(origin, dir, max_distance, transformPoint(shape.pose, FixedVec3{}),
                    shape.sphere_radius, best_t, best_n);
  } else if (shape.shape == ColliderShape::Box) {
    hit = rayBox(origin, dir, max_distance, shape, best_t, best_n);
  } else if (shape.shape == ColliderShape::Capsule) {
    FixedVec3 seg_a{};
    FixedVec3 seg_b{};
    getCapsuleSegment(shape, seg_a, seg_b);
    hit = rayCapsule(origin, dir, max_distance, seg_a, seg_b, shape.capsule_radius, best_t, best_n);
  } else if (shape.shape == ColliderShape::Cylinder) {
    hit = rayCylinder(origin, dir, max_distance, shape, best_t, best_n);
  } else if (shape.shape == ColliderShape::TriangleMesh && shape.triangles != nullptr) {
    ShapecastTrace::recordRaycastShapeMesh(shape.triangle_count);
    const FixedVec3 local_origin = toLocalPoint(shape.pose, origin);
    const FixedVec3 local_dir = toLocalDir(shape.pose, dir);
    forEachRayTriangle(shape, local_origin, local_dir, max_distance, Fixed::zero(),
                       [&](uint32_t i) {
                         Fixed t = Fixed::zero();
                         FixedVec3 n{};
                         const PhysicsTriangle tri = triangleInWorld(shape.pose, shape.triangles[i]);
                         if (rayTriangle(origin, dir, max_distance, tri, t, n) &&
                             (!hit || t.raw() < best_t.raw())) {
                           hit = true;
                           best_t = t;
                           best_n = n;
                         }
                       });
  }

  if (!hit) {
    return false;
  }
  out_t = best_t;
  out_point = origin + dir * best_t;
  out_normal = best_n;
  return true;
}

bool raycastShapeSweep(const ColliderWorldShape& shape, FixedVec3 origin, FixedVec3 direction,
                       Fixed max_distance, Fixed& out_t, FixedVec3& out_point,
                       FixedVec3& out_normal, bool& out_escaping) {
  out_escaping = false;
  const Fixed dir_len_sq = dot(direction, direction);
  if (dir_len_sq.raw() == 0 || max_distance.raw() <= 0) {
    return false;
  }
  const FixedVec3 dir = direction / sqrt(dir_len_sq);
  bool hit = false;
  Fixed best_t = max_distance;
  FixedVec3 best_n{};

  if (shape.shape == ColliderShape::Sphere) {
    const FixedVec3 center = transformPoint(shape.pose, FixedVec3{});
    const FixedVec3 oc = origin - center;
    const Fixed dist_sq = dot(oc, oc);
    if (dist_sq.raw() <= (shape.sphere_radius * shape.sphere_radius).raw()) {
      const FixedVec3 outward =
          dist_sq.raw() > 0 ? oc / sqrt(dist_sq)
                            : FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1));
      if (dot(dir, outward).raw() < -kStartInsideDotEpsilonRaw) {
        hit = true;
        best_t = Fixed::zero();
        best_n = outward;
      } else {
        out_escaping = true;
        return false;
      }
    } else {
      hit = raySphere(origin, dir, max_distance, center, shape.sphere_radius, best_t, best_n,
                      true);
    }
  } else if (shape.shape == ColliderShape::Box) {
    hit = rayBox(origin, dir, max_distance, shape, best_t, best_n, true, &out_escaping);
  } else if (shape.shape == ColliderShape::Capsule) {
    FixedVec3 seg_a{};
    FixedVec3 seg_b{};
    getCapsuleSegment(shape, seg_a, seg_b);
    hit = rayCapsule(origin, dir, max_distance, seg_a, seg_b, shape.capsule_radius, best_t,
                     best_n, true, &out_escaping);
  } else if (shape.shape == ColliderShape::Cylinder) {
    hit = rayCylinder(origin, dir, max_distance, shape, best_t, best_n, true, &out_escaping);
  } else {
    return raycastShape(shape, origin, direction, max_distance, out_t, out_point, out_normal);
  }

  if (!hit) {
    return false;
  }
  out_t = best_t;
  out_point = origin + dir * best_t;
  out_normal = best_n;
  return true;
}

bool raycastInflatedTriangleMesh(const ColliderWorldShape& shape, FixedVec3 origin,
                                 FixedVec3 direction, Fixed max_distance, Fixed radius,
                                 Fixed& out_t, FixedVec3& out_point, FixedVec3& out_normal) {
  if (shape.shape != ColliderShape::TriangleMesh || shape.triangles == nullptr ||
      shape.triangle_count == 0) {
    return false;
  }
  ShapecastTrace::recordInflatedMesh(shape.triangle_count);
  if (radius.raw() <= 0) {
    return raycastShape(shape, origin, direction, max_distance, out_t, out_point, out_normal);
  }
  const Fixed dir_len_sq = dot(direction, direction);
  if (dir_len_sq.raw() == 0 || max_distance.raw() <= 0) {
    return false;
  }
  const FixedVec3 dir = direction / sqrt(dir_len_sq);
  bool hit = false;
  Fixed best_t = max_distance;
  FixedVec3 best_n{};
  FixedVec3 best_p{};
  const FixedVec3 local_origin = toLocalPoint(shape.pose, origin);
  const FixedVec3 local_dir = toLocalDir(shape.pose, dir);

  ColliderWorldShape sphere{};
  sphere.shape = ColliderShape::Sphere;
  sphere.pose.position = origin;
  sphere.sphere_radius = radius;

  forEachRayTriangle(shape, local_origin, local_dir, max_distance, radius, [&](uint32_t i) {
    const PhysicsTriangle tri = triangleInWorld(shape.pose, shape.triangles[i]);
    const ContactManifold overlap = collideSphereTriangle(sphere, tri);
    if (overlap.valid) {
      if (dot(dir, overlap.normal).raw() < -kStartInsideDotEpsilonRaw) {
        considerHit(hit, best_t, best_n, best_p, Fixed::zero(), overlap.normal,
                    overlap.point_on_a);
      }
      return;
    }
    bool local = false;
    Fixed local_t = max_distance;
    FixedVec3 local_n{};
    FixedVec3 local_p{};
    considerInflatedTriangleRay(origin, dir, max_distance, radius, tri, local, local_t, local_n,
                                local_p);
    if (local) {
      considerHit(hit, best_t, best_n, best_p, local_t, local_n, local_p);
    }
  });

  if (!hit) {
    return false;
  }
  out_t = best_t;
  out_point = best_p;
  out_normal = best_n;
  return true;
}

bool raycastInflatedTriangleMeshCapsule(const ColliderWorldShape& shape, PhysicsTransform capsule_pose,
                                        Fixed radius, Fixed half_height, FixedVec3 direction,
                                        Fixed max_distance, Fixed& out_t, FixedVec3& out_point,
                                        FixedVec3& out_normal) {
  if (shape.shape != ColliderShape::TriangleMesh || shape.triangles == nullptr ||
      shape.triangle_count == 0) {
    return false;
  }
  ColliderWorldShape cap{};
  cap.shape = ColliderShape::Capsule;
  cap.pose = capsule_pose;
  cap.capsule_radius = radius;
  cap.capsule_half_height = half_height;
  FixedVec3 seg_a{};
  FixedVec3 seg_b{};
  getCapsuleSegment(cap, seg_a, seg_b);
  if (radius.raw() <= 0 || half_height.raw() <= 0) {
    return raycastInflatedTriangleMesh(shape, capsule_pose.position, direction, max_distance,
                                       radius.raw() > 0 ? radius : half_height, out_t, out_point,
                                       out_normal);
  }
  const Fixed dir_len_sq = dot(direction, direction);
  if (dir_len_sq.raw() == 0 || max_distance.raw() <= 0) {
    return false;
  }
  const FixedVec3 dir = direction / sqrt(dir_len_sq);
  ColliderWorldShape cap_end = cap;
  cap_end.pose.position = capsule_pose.position + dir * max_distance;
  const FixedAabb swept = aabbUnion(computeShapeWorldAabb(cap), computeShapeWorldAabb(cap_end));
  const FixedAabb local_query = worldAabbToLocal(shape.pose, swept);

  bool hit = false;
  Fixed best_t = max_distance;
  FixedVec3 best_n{};
  FixedVec3 best_p{};

  forEachAabbTriangle(shape, local_query, [&](uint32_t i) {
    const PhysicsTriangle tri = triangleInWorld(shape.pose, shape.triangles[i]);
    const ContactManifold overlap = collideCapsuleTriangle(cap, tri);
    if (overlap.valid) {
      if (dot(dir, overlap.normal).raw() < -kStartInsideDotEpsilonRaw) {
        considerHit(hit, best_t, best_n, best_p, Fixed::zero(), overlap.normal,
                    overlap.point_on_a);
      }
      return;
    }
    bool local = false;
    Fixed local_t = max_distance;
    FixedVec3 local_n{};
    FixedVec3 local_p{};
    considerInflatedTriangleRay(seg_a, dir, max_distance, radius, tri, local, local_t, local_n,
                                local_p);
    considerInflatedTriangleRay(seg_b, dir, max_distance, radius, tri, local, local_t, local_n,
                                local_p);
    considerCapsuleShaftAgainstTriangle(seg_a, seg_b, dir, max_distance, radius, tri, local,
                                        local_t, local_n, local_p);
    if (local) {
      considerHit(hit, best_t, best_n, best_p, local_t, local_n, local_p);
    }
  });

  if (!hit) {
    return false;
  }
  out_t = best_t;
  out_point = best_p;
  out_normal = best_n;
  return true;
}

}  // namespace Blunder
