#include "function/physics/physics_collision.h"

#include <cassert>
#include <cstdint>

namespace {

using Blunder::ColliderShape;
using Blunder::ColliderWorldShape;
using Blunder::ContactManifold;
using Blunder::Fixed;
using Blunder::FixedQuat;
using Blunder::FixedVec3;
using Blunder::PhysicsTransform;

ColliderWorldShape makeBox(FixedVec3 position, FixedVec3 half_extents) {
  ColliderWorldShape shape{};
  shape.shape = ColliderShape::Box;
  shape.pose.position = position;
  shape.box_half_extents = half_extents;
  return shape;
}

ColliderWorldShape makeSphere(FixedVec3 position, Fixed radius) {
  ColliderWorldShape shape{};
  shape.shape = ColliderShape::Sphere;
  shape.pose.position = position;
  shape.sphere_radius = radius;
  return shape;
}

ColliderWorldShape makeCapsule(FixedVec3 position, Fixed radius, Fixed half_height) {
  ColliderWorldShape shape{};
  shape.shape = ColliderShape::Capsule;
  shape.pose.position = position;
  shape.capsule_radius = radius;
  shape.capsule_half_height = half_height;
  return shape;
}

ColliderWorldShape makeCylinder(FixedVec3 position, Fixed radius, Fixed half_height) {
  ColliderWorldShape shape{};
  shape.shape = ColliderShape::Cylinder;
  shape.pose.position = position;
  shape.cylinder_radius = radius;
  shape.cylinder_half_height = half_height;
  return shape;
}

void overlapping_boxes_generate_contact() {
  const ColliderWorldShape box_a = makeBox(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()),
                                           FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));
  const ColliderWorldShape box_b = makeBox(FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero()),
                                           FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));
  const ContactManifold contact = Blunder::collide(box_a, box_b);
  assert(contact.valid);
  assert(contact.penetration.raw() > 0);
}

void separated_boxes_no_contact() {
  const ColliderWorldShape box_a = makeBox(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()),
                                           FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));
  const ColliderWorldShape box_b = makeBox(FixedVec3(Fixed::from_int(5), Fixed::zero(), Fixed::zero()),
                                           FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));
  const ContactManifold contact = Blunder::collide(box_a, box_b);
  assert(!contact.valid);
}

void overlapping_spheres_generate_contact() {
  const ColliderWorldShape sphere_a = makeSphere(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()), Fixed::from_int(1));
  const ColliderWorldShape sphere_b =
      makeSphere(FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero()), Fixed::from_int(1));
  const ContactManifold contact = Blunder::collide(sphere_a, sphere_b);
  assert(contact.valid);
  assert(contact.penetration.raw() > 0);
}

void sphere_on_box_generates_contact() {
  const ColliderWorldShape sphere =
      makeSphere(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1)), Fixed::from_int(1));
  const ColliderWorldShape box = makeBox(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()),
                                         FixedVec3(Fixed::from_int(2), Fixed::from_int(2), Fixed::from_int(1)));
  const ContactManifold contact = Blunder::collide(sphere, box);
  assert(contact.valid);
}

void stable_pair_order_independent() {
  const ColliderWorldShape box_a = makeBox(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()),
                                           FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));
  const ColliderWorldShape box_b = makeBox(FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero()),
                                           FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));
  const ContactManifold ab = Blunder::collide(box_a, box_b);
  const ContactManifold ba = Blunder::collide(box_b, box_a);
  assert(ab.valid && ba.valid);
  assert(ab.penetration == ba.penetration);
  assert(ab.normal.x == -ba.normal.x);
}

void ray_hits_capsule_shaft() {
  const ColliderWorldShape cap =
      makeCapsule(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()),
                  Fixed::from_int(1) / Fixed::from_int(2), Fixed::from_int(1));
  Fixed t = Fixed::zero();
  FixedVec3 point{};
  FixedVec3 normal{};
  const bool hit =
      Blunder::raycastShape(cap, FixedVec3(Fixed::from_int(5), Fixed::zero(), Fixed::zero()),
                            FixedVec3(Fixed::from_int(-1), Fixed::zero(), Fixed::zero()),
                            Fixed::from_int(20), t, point, normal);
  assert(hit);
  const Fixed expected = Fixed::from_int(5) - Fixed::from_int(1) / Fixed::from_int(2);
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(10);
  assert(t.raw() > (expected - slop).raw());
  assert(t.raw() < (expected + slop).raw());
}

void ray_misses_beside_capsule() {
  const ColliderWorldShape cap =
      makeCapsule(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()),
                  Fixed::from_int(1) / Fixed::from_int(2), Fixed::from_int(1));
  Fixed t = Fixed::zero();
  FixedVec3 point{};
  FixedVec3 normal{};
  const bool hit =
      Blunder::raycastShape(cap, FixedVec3(Fixed::from_int(5), Fixed::from_int(2), Fixed::zero()),
                            FixedVec3(Fixed::from_int(-1), Fixed::zero(), Fixed::zero()),
                            Fixed::from_int(20), t, point, normal);
  assert(!hit);
}

void ray_hits_capsule_end_sphere() {
  const ColliderWorldShape cap =
      makeCapsule(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()),
                  Fixed::from_int(1) / Fixed::from_int(2), Fixed::from_int(1));
  Fixed t = Fixed::zero();
  FixedVec3 point{};
  FixedVec3 normal{};
  const bool hit =
      Blunder::raycastShape(cap, FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(5)),
                            FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
                            Fixed::from_int(20), t, point, normal);
  assert(hit);
  const Fixed expected = Fixed::from_int(5) - (Fixed::from_int(1) + Fixed::from_int(1) / Fixed::from_int(2));
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(10);
  assert(t.raw() > (expected - slop).raw());
  assert(t.raw() < (expected + slop).raw());
}

void cylinder_box_cap_contact_is_small_overlap() {
  // Flat wide cylinder (radius=2, half_height=0.5 -> top cap at z=+0.5).
  const ColliderWorldShape cyl =
      makeCylinder(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero()),
                   Fixed::from_int(2), Fixed::from_int(1) / Fixed::from_int(2));

  // Box resting on flat top cap with 0.05 overlap (bottom at z=0.45).
  const ColliderWorldShape box_touch =
      makeBox(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(95) / Fixed::from_int(100)),
              FixedVec3(Fixed::from_int(1) / Fixed::from_int(2),
                        Fixed::from_int(1) / Fixed::from_int(2),
                        Fixed::from_int(1) / Fixed::from_int(2)));
  const ContactManifold ab = Blunder::collide(cyl, box_touch);
  const ContactManifold ba = Blunder::collide(box_touch, cyl);
  assert(ab.valid && ba.valid);
  // Penetration must be ~0.05, NOT ~2.0 (cylinder radius from a sphere proxy).
  assert(ab.penetration.raw() > (Fixed::from_int(4) / Fixed::from_int(100)).raw());
  assert(ab.penetration.raw() < (Fixed::from_int(6) / Fixed::from_int(100)).raw());
  assert(ab.penetration == ba.penetration);
  assert(ab.normal.z.raw() > (Fixed::from_int(9) / Fixed::from_int(10)).raw());
  assert(ba.normal.z.raw() < -(Fixed::from_int(9) / Fixed::from_int(10)).raw());

  // Box hovering above cap (bottom at z=0.6 > 0.5): must NOT collide even though
  // it is well inside a radius-2 sphere around the top axis point.
  const ColliderWorldShape box_above =
      makeBox(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(11) / Fixed::from_int(10)),
              FixedVec3(Fixed::from_int(1) / Fixed::from_int(2),
                        Fixed::from_int(1) / Fixed::from_int(2),
                        Fixed::from_int(1) / Fixed::from_int(2)));
  assert(!Blunder::collide(cyl, box_above).valid);

  // Box pressing cylinder side wall by 0.1 (left face at x=1.9 vs radius 2.0).
  const ColliderWorldShape box_side =
      makeBox(FixedVec3(Fixed::from_int(24) / Fixed::from_int(10), Fixed::zero(), Fixed::zero()),
              FixedVec3(Fixed::from_int(1) / Fixed::from_int(2),
                        Fixed::from_int(1) / Fixed::from_int(2),
                        Fixed::from_int(1) / Fixed::from_int(2)));
  const ContactManifold side_hit = Blunder::collide(cyl, box_side);
  assert(side_hit.valid);
  assert(side_hit.penetration.raw() > (Fixed::from_int(9) / Fixed::from_int(100)).raw());
  assert(side_hit.penetration.raw() < (Fixed::from_int(11) / Fixed::from_int(100)).raw());
  assert(side_hit.normal.x.raw() > (Fixed::from_int(9) / Fixed::from_int(10)).raw());

  // Box diagonally outside circular rim (closest corner at (1.5, 1.5) -> r=2.12 > 2.0).
  const ColliderWorldShape box_corner_miss =
      makeBox(FixedVec3(Fixed::from_int(2), Fixed::from_int(2),
                        Fixed::from_int(95) / Fixed::from_int(100)),
              FixedVec3(Fixed::from_int(1) / Fixed::from_int(2),
                        Fixed::from_int(1) / Fixed::from_int(2),
                        Fixed::from_int(1) / Fixed::from_int(2)));
  assert(!Blunder::collide(cyl, box_corner_miss).valid);
}

void cylinder_trimesh_is_not_capsule() {
  Blunder::PhysicsTriangle floor_tri{};
  floor_tri.v0 = FixedVec3(Fixed::from_int(-10), Fixed::from_int(-10), Fixed::zero());
  floor_tri.v1 = FixedVec3(Fixed::from_int(10), Fixed::from_int(-10), Fixed::zero());
  floor_tri.v2 = FixedVec3(Fixed::zero(), Fixed::from_int(10), Fixed::zero());

  ColliderWorldShape mesh{};
  mesh.shape = ColliderShape::TriangleMesh;
  mesh.triangles = &floor_tri;
  mesh.triangle_count = 1;

  // Flat wide cylinder (radius=2, half_height=0.5). A capsule proxy would extend
  // down to z - 2.5 and report contact at z=1.5; the true cylinder ends at z - 0.5.
  const ColliderWorldShape cyl_hover =
      makeCylinder(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(15) / Fixed::from_int(10)),
                   Fixed::from_int(2), Fixed::from_int(1) / Fixed::from_int(2));
  assert(!Blunder::collide(cyl_hover, mesh).valid);
  assert(!Blunder::collide(mesh, cyl_hover).valid);

  // Cylinder penetrating floor by 0.05 on its flat bottom face (z=0.45, bottom=-0.05).
  const ColliderWorldShape cyl_touch =
      makeCylinder(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(45) / Fixed::from_int(100)),
                   Fixed::from_int(2), Fixed::from_int(1) / Fixed::from_int(2));
  const ContactManifold cyl_mesh = Blunder::collide(cyl_touch, mesh);
  const ContactManifold mesh_cyl = Blunder::collide(mesh, cyl_touch);
  assert(cyl_mesh.valid && mesh_cyl.valid);
  assert(cyl_mesh.penetration.raw() > (Fixed::from_int(4) / Fixed::from_int(100)).raw());
  assert(cyl_mesh.penetration.raw() < (Fixed::from_int(6) / Fixed::from_int(100)).raw());
  assert(cyl_mesh.penetration == mesh_cyl.penetration);
  // Normal points A -> B: cyl->mesh is -Z, mesh->cyl is +Z.
  assert(cyl_mesh.normal.z.raw() < -(Fixed::from_int(9) / Fixed::from_int(10)).raw());
  assert(mesh_cyl.normal.z.raw() > (Fixed::from_int(9) / Fixed::from_int(10)).raw());
}

}  // namespace

int main() {
  overlapping_boxes_generate_contact();
  separated_boxes_no_contact();
  overlapping_spheres_generate_contact();
  sphere_on_box_generates_contact();
  stable_pair_order_independent();
  ray_hits_capsule_shaft();
  ray_misses_beside_capsule();
  ray_hits_capsule_end_sphere();
  cylinder_box_cap_contact_is_small_overlap();
  cylinder_trimesh_is_not_capsule();
  return 0;
}
