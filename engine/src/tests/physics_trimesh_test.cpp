#include "function/physics/physics_world.h"

#include <cassert>
#include <vector>

namespace {

using Blunder::ColliderHandle;
using Blunder::Fixed;
using Blunder::FixedVec3;
using Blunder::MotionType;
using Blunder::PhysicsTriangle;
using Blunder::PhysicsWorld;
using Blunder::RigidBodyHandle;

Fixed testDt() { return Fixed::from_int(1) / Fixed::from_int(60); }

PhysicsTriangle unitFloor() {
  PhysicsTriangle tri{};
  tri.v0 = FixedVec3(Fixed::from_int(-10), Fixed::from_int(-10), Fixed::zero());
  tri.v1 = FixedVec3(Fixed::from_int(10), Fixed::from_int(-10), Fixed::zero());
  tri.v2 = FixedVec3(Fixed::zero(), Fixed::from_int(10), Fixed::zero());
  return tri;
}

void capsule_rests_on_static_trimesh() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle mesh_body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle mesh =
      world->attachTriangleMeshCollider(mesh_body, &floor, 1);
  assert(mesh.isValid());

  Blunder::PhysicsTransform capsule_pose{};
  capsule_pose.position.z = Fixed::from_int(4);
  const RigidBodyHandle capsule =
      world->createRigidBody(MotionType::Dynamic, capsule_pose, Fixed::from_int(1));
  world->attachCapsuleCollider(capsule, Fixed::from_int(1), Fixed::from_int(1));

  for (int i = 0; i < 180; ++i) {
    world->step(testDt());
  }

  const Fixed z = world->getPose(capsule).position.z;
  assert(z.raw() > Fixed::from_int(1).raw());
  assert(z.raw() < Fixed::from_int(4).raw());
  world->destroy();
}

void dynamic_trimesh_attach_rejected() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle dynamic =
      world->createRigidBody(MotionType::Dynamic, {}, Fixed::from_int(1));
  const ColliderHandle mesh = world->attachTriangleMeshCollider(dynamic, &floor, 1);
  assert(!mesh.isValid());
  world->attachSphereCollider(dynamic, Fixed::from_int(1));
  world->step(testDt());
  assert(world->getPose(dynamic).position.z.raw() < 0);
  world->destroy();
}

void capsule_rests_on_many_triangle_mesh() {
  PhysicsWorld* world = PhysicsWorld::create();
  std::vector<PhysicsTriangle> tris;
  tris.push_back(unitFloor());
  for (int i = 0; i < 128; ++i) {
    const Fixed x = Fixed::from_int(60 + i);
    PhysicsTriangle tri{};
    tri.v0 = FixedVec3(x, Fixed::from_int(-2), Fixed::from_int(20));
    tri.v1 = FixedVec3(x + Fixed::from_int(1), Fixed::from_int(-2), Fixed::from_int(20));
    tri.v2 = FixedVec3(x, Fixed::from_int(2), Fixed::from_int(20));
    tris.push_back(tri);
  }
  const RigidBodyHandle mesh_body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle mesh = world->attachTriangleMeshCollider(
      mesh_body, tris.data(), static_cast<uint32_t>(tris.size()));
  assert(mesh.isValid());

  Blunder::PhysicsTransform capsule_pose{};
  capsule_pose.position.z = Fixed::from_int(4);
  const RigidBodyHandle capsule =
      world->createRigidBody(MotionType::Dynamic, capsule_pose, Fixed::from_int(1));
  world->attachCapsuleCollider(capsule, Fixed::from_int(1), Fixed::from_int(1));

  for (int i = 0; i < 180; ++i) {
    world->step(testDt());
  }

  const Fixed z = world->getPose(capsule).position.z;
  assert(z.raw() > Fixed::from_int(1).raw());
  assert(z.raw() < Fixed::from_int(4).raw());
  world->destroy();
}

void empty_triangle_list_skips() {
  PhysicsWorld* world = PhysicsWorld::create();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle mesh = world->attachTriangleMeshCollider(body, nullptr, 0);
  assert(!mesh.isValid());
  world->destroy();
}

void cylinder_rests_on_flat_face_of_static_trimesh() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle mesh_body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle mesh =
      world->attachTriangleMeshCollider(mesh_body, &floor, 1);
  assert(mesh.isValid());

  // Flat wide cylinder (radius=2, half_height=0.5). Start at z=0.75 (0.25m above
  // the floor) so it lands on its flat bottom face at z=0.5 rather than floating
  // at capsule height hh + r = 2.5.
  Blunder::PhysicsTransform cyl_pose{};
  cyl_pose.position.z = Fixed::from_int(75) / Fixed::from_int(100);
  const RigidBodyHandle cyl =
      world->createRigidBody(MotionType::Dynamic, cyl_pose, Fixed::from_int(1));
  (void)world->attachCylinderCollider(cyl, Fixed::from_int(2),
                                      Fixed::from_int(1) / Fixed::from_int(2));

  for (int i = 0; i < 60; ++i) {
    world->step(testDt());
  }

  const Fixed z = world->getPose(cyl).position.z;
  assert(z.raw() > (Fixed::from_int(45) / Fixed::from_int(100)).raw());
  assert(z.raw() < (Fixed::from_int(60) / Fixed::from_int(100)).raw());
  world->destroy();
}

}  // namespace

int main() {
  capsule_rests_on_static_trimesh();
  capsule_rests_on_many_triangle_mesh();
  dynamic_trimesh_attach_rejected();
  empty_triangle_list_skips();
  cylinder_rests_on_flat_face_of_static_trimesh();
  return 0;
}
