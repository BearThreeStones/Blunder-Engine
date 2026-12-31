#include "function/physics/physics_character.h"
#include "function/physics/physics_world.h"

#include <cassert>
#include <vector>

namespace {

using Blunder::ColliderHandle;
using Blunder::Fixed;
using Blunder::FixedVec3;
using Blunder::MotionType;
using Blunder::PhysicsQueryHit;
using Blunder::PhysicsSweepShape;
using Blunder::PhysicsTriangle;
using Blunder::PhysicsWorld;
using Blunder::RigidBodyHandle;

PhysicsTriangle unitFloor() {
  PhysicsTriangle tri{};
  tri.v0 = FixedVec3(Fixed::from_int(-10), Fixed::from_int(-10), Fixed::zero());
  tri.v1 = FixedVec3(Fixed::from_int(10), Fixed::from_int(-10), Fixed::zero());
  tri.v2 = FixedVec3(Fixed::zero(), Fixed::from_int(10), Fixed::zero());
  return tri;
}

void ray_hits_static_triangle() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &floor, 1);

  PhysicsQueryHit hit{};
  const bool ok =
      world->raycast(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(5)),
                     FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
                     Fixed::from_int(20), Blunder::kDefaultColliderMask, false, hit);
  assert(ok);
  assert(hit.hit);
  assert(hit.distance.raw() > 0);
  world->destroy();
}

void sphere_cast_hits_static_box() {
  PhysicsWorld* world = PhysicsWorld::create();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachBoxCollider(body, FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));

  Blunder::PhysicsTransform pose{};
  pose.position.z = Fixed::from_int(5);
  PhysicsQueryHit hit{};
  const bool ok = world->shapecast(
      PhysicsSweepShape::Sphere, pose, FixedVec3{}, Fixed::from_int(1) / Fixed::from_int(2),
      Fixed::zero(), Fixed::zero(), FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
      Fixed::from_int(20), Blunder::kDefaultColliderMask, false, hit);
  assert(ok);
  assert(hit.hit);
  world->destroy();
}

void box_shapecast_hits_static_capsule() {
  PhysicsWorld* world = PhysicsWorld::create();
  Blunder::PhysicsTransform capsule_pose{};
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, capsule_pose, Fixed::zero());
  world->attachCapsuleCollider(body, Fixed::from_int(1), Fixed::from_int(1));

  Blunder::PhysicsTransform pose{};
  pose.position.x = Fixed::from_int(6);
  PhysicsQueryHit hit{};
  const bool ok = world->shapecast(
      PhysicsSweepShape::Box, pose,
      FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)), Fixed::zero(),
      Fixed::zero(), Fixed::zero(), FixedVec3(Fixed::from_int(-1), Fixed::zero(), Fixed::zero()),
      Fixed::from_int(20), Blunder::kDefaultColliderMask, false, hit);
  assert(ok);
  world->destroy();
}

void trimesh_query_shape_rejected() {
  PhysicsWorld* world = PhysicsWorld::create();
  PhysicsQueryHit hit{};
  const bool ok = world->shapecast(
      PhysicsSweepShape::TriangleMesh, {}, FixedVec3{}, Fixed::zero(), Fixed::zero(),
      Fixed::zero(), FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
      Fixed::from_int(1), Blunder::kDefaultColliderMask, false, hit);
  assert(!ok);
  world->destroy();
}

void capsule_cast_hits_static_box() {
  PhysicsWorld* world = PhysicsWorld::create();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachBoxCollider(body, FixedVec3(Fixed::from_int(1), Fixed::from_int(1),
                                           Fixed::from_int(1)));

  Blunder::PhysicsTransform pose{};
  pose.position.z = Fixed::from_int(6);
  PhysicsQueryHit hit{};
  const bool ok = world->shapecast(
      PhysicsSweepShape::Capsule, pose, FixedVec3{}, Fixed::zero(),
      Fixed::from_int(1) / Fixed::from_int(2), Fixed::from_int(1),
      FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
      Fixed::from_int(20), Blunder::kDefaultColliderMask, false, hit);
  assert(ok);
  assert(hit.hit);
  // Box top 1 + radius 0.5 + half_height 1 = 2.5; from z=6, t=3.5 (not sphere-at-origin t=4.5).
  const Fixed expected_t = Fixed::from_int(7) / Fixed::from_int(2);
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(10);
  assert(hit.distance.raw() > (expected_t - slop).raw());
  assert(hit.distance.raw() < (expected_t + slop).raw());
  world->destroy();
}

void mask_miss_and_hit() {
  PhysicsWorld* world = PhysicsWorld::create();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle col =
      world->attachBoxCollider(body, FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));
  world->setColliderLayer(col, 1u << 4);

  PhysicsQueryHit miss{};
  const bool missed =
      world->raycast(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(5)),
                     FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
                     Fixed::from_int(20), 1u, false, miss);
  assert(!missed);

  PhysicsQueryHit hit{};
  const bool ok =
      world->raycast(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(5)),
                     FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
                     Fixed::from_int(20), 1u << 4, false, hit);
  assert(ok);
  world->destroy();
}

void area_default_miss_opt_in_hit() {
  PhysicsWorld* world = PhysicsWorld::create();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle col =
      world->attachBoxCollider(body, FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));
  world->setColliderQueryOnly(col, true);

  PhysicsQueryHit miss{};
  assert(!world->raycast(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(5)),
                         FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
                         Fixed::from_int(20), Blunder::kDefaultColliderMask, false, miss));

  PhysicsQueryHit hit{};
  assert(world->raycast(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(5)),
                        FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
                        Fixed::from_int(20), Blunder::kDefaultColliderMask, true, hit));
  assert(hit.is_area);
  world->destroy();
}

void area_does_not_block_dynamic() {
  PhysicsWorld* world = PhysicsWorld::create();
  const RigidBodyHandle area_body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle area =
      world->attachBoxCollider(area_body, FixedVec3(Fixed::from_int(2), Fixed::from_int(2), Fixed::from_int(2)));
  world->setColliderQueryOnly(area, true);

  Blunder::PhysicsTransform pose{};
  pose.position.z = Fixed::from_int(1);
  const RigidBodyHandle dynamic =
      world->createRigidBody(MotionType::Dynamic, pose, Fixed::from_int(1));
  world->attachSphereCollider(dynamic, Fixed::from_int(1));
  const Fixed z0 = world->getPose(dynamic).position.z;
  world->step(Fixed::from_int(1) / Fixed::from_int(60));
  assert(world->getPose(dynamic).position.z.raw() < z0.raw());
  world->destroy();
}

void move_and_slide_wall() {
  PhysicsWorld* world = PhysicsWorld::create();
  Blunder::PhysicsTransform wall_pose{};
  wall_pose.position.x = Fixed::from_int(2);
  const RigidBodyHandle wall =
      world->createRigidBody(MotionType::Static, wall_pose, Fixed::zero());
  world->attachBoxCollider(wall, FixedVec3(Fixed::from_int(1), Fixed::from_int(4), Fixed::from_int(4)));

  Blunder::PhysicsCharacterMove move{};
  move.pose.position.z = Fixed::from_int(2);
  move.displacement = FixedVec3(Fixed::from_int(10), Fixed::zero(), Fixed::zero());
  move.radius = Fixed::from_int(1) / Fixed::from_int(2);
  move.half_height = Fixed::from_int(1);
  move.snap_length = Fixed::zero();
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.pose.position.x.raw() < Fixed::from_int(2).raw());
  assert(result.on_wall);
  world->destroy();
}

void move_and_slide_floor() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &floor, 1);

  Blunder::PhysicsCharacterMove move{};
  move.pose.position.z = Fixed::from_int(2);
  move.displacement = FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero());
  move.radius = Fixed::from_int(1) / Fixed::from_int(2);
  move.half_height = Fixed::from_int(1);
  move.snap_length = Fixed::from_int(2);
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.on_floor);
  world->destroy();
}

void move_and_slide_box_floor_rest_height() {
  PhysicsWorld* world = PhysicsWorld::create();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachBoxCollider(
      body, FixedVec3(Fixed::from_int(8), Fixed::from_int(8), Fixed::from_int(1) / Fixed::from_int(4)));

  Blunder::PhysicsCharacterMove move{};
  move.pose.position.z = Fixed::from_int(4);
  move.displacement = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-10));
  move.radius = Fixed::from_int(2) / Fixed::from_int(5);
  move.half_height = Fixed::from_int(1) / Fixed::from_int(2);
  move.snap_length = Fixed::from_int(1) / Fixed::from_int(5);
  move.skin = Fixed::from_int(1) / Fixed::from_int(25);
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.on_floor);
  // Floor top 0.25 + height/2 (0.9) + skin 0.04 = 1.19. Sphere-at-origin would rest ~0.69.
  const Fixed expected = Fixed::from_int(119) / Fixed::from_int(100);
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(10);
  assert(result.pose.position.z.raw() > (expected - slop).raw());
  assert(result.pose.position.z.raw() < (expected + slop).raw());
  world->destroy();
}

void move_and_slide_trimesh_floor_rest_height() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &floor, 1);

  Blunder::PhysicsCharacterMove move{};
  move.pose.position.z = Fixed::from_int(4);
  move.displacement = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-10));
  move.radius = Fixed::from_int(1) / Fixed::from_int(2);
  move.half_height = Fixed::from_int(1);
  move.snap_length = Fixed::zero();
  move.skin = Fixed::zero();
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.on_floor);
  const Fixed expected = Fixed::from_int(3) / Fixed::from_int(2);
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(5);
  assert(result.pose.position.z.raw() > (expected - slop).raw());
  assert(result.pose.position.z.raw() < (expected + slop).raw());
  world->destroy();
}

PhysicsTriangle thinFloorPlate() {
  // Large thin plate at z=0 spanning ±4 m (author-style COL floor).
  PhysicsTriangle tri{};
  tri.v0 = FixedVec3(Fixed::from_int(-4), Fixed::from_int(-4), Fixed::zero());
  tri.v1 = FixedVec3(Fixed::from_int(4), Fixed::from_int(-4), Fixed::zero());
  tri.v2 = FixedVec3(Fixed::from_int(0), Fixed::from_int(4), Fixed::zero());
  return tri;
}

void sphere_cast_hits_thin_trimesh_plate() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = thinFloorPlate();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &floor, 1);

  Blunder::PhysicsTransform pose{};
  pose.position = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(2));
  const Fixed radius = Fixed::from_int(7) / Fixed::from_int(10);  // 0.7 character radius
  PhysicsQueryHit hit{};
  const bool ok = world->shapecast(
      PhysicsSweepShape::Sphere, pose, FixedVec3{}, radius, Fixed::zero(), Fixed::zero(),
      FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)), Fixed::from_int(4),
      0xFFFFFFFFu, false, hit);
  assert(ok);
  assert(hit.hit);
  // Sphere center should stop near radius above the plate (z≈0.7).
  const Fixed expected = radius;
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(5);
  assert(hit.distance.raw() > (Fixed::from_int(2) - expected - slop).raw());
  assert(hit.distance.raw() < (Fixed::from_int(2) - expected + slop).raw());
  world->destroy();
}

void move_and_slide_sphere_trimesh_floor_rest() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = thinFloorPlate();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &floor, 1);

  Blunder::PhysicsCharacterMove move{};
  move.shape = PhysicsSweepShape::Sphere;
  move.pose.position.z = Fixed::from_int(3);
  move.displacement = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-10));
  move.radius = Fixed::from_int(7) / Fixed::from_int(10);
  move.half_height = Fixed::zero();
  move.snap_length = Fixed::zero();
  move.skin = Fixed::zero();
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.on_floor);
  const Fixed expected = move.radius;
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(5);
  assert(result.pose.position.z.raw() > (expected - slop).raw());
  assert(result.pose.position.z.raw() < (expected + slop).raw());
  world->destroy();
}

void move_and_slide_sphere_mild_slope() {
  PhysicsWorld* world = PhysicsWorld::create();
  // Mild slope: rise 0.5 over run 4 (~7°).
  PhysicsTriangle slope{};
  slope.v0 = FixedVec3(Fixed::from_int(-2), Fixed::from_int(-2), Fixed::zero());
  slope.v1 = FixedVec3(Fixed::from_int(2), Fixed::from_int(-2), Fixed::zero());
  slope.v2 = FixedVec3(Fixed::zero(), Fixed::from_int(2), Fixed::from_int(1) / Fixed::from_int(2));
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &slope, 1);

  Blunder::PhysicsCharacterMove move{};
  move.shape = PhysicsSweepShape::Sphere;
  move.pose.position = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(3));
  move.displacement = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-8));
  move.radius = Fixed::from_int(7) / Fixed::from_int(10);
  move.half_height = Fixed::zero();
  move.snap_length = Fixed::from_int(1) / Fixed::from_int(5);
  move.skin = Fixed::from_int(1) / Fixed::from_int(25);
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.on_floor);
  assert(result.pose.position.z.raw() > Fixed::from_int(0).raw());
  assert(result.pose.position.z.raw() < Fixed::from_int(3).raw());
  world->destroy();
}

void grazing_ray_over_trimesh_floor_misses_without_trap() {
  PhysicsWorld* world = PhysicsWorld::create();
  PhysicsTriangle floor{};
  floor.v1 = FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero());
  floor.v2 = FixedVec3(Fixed::zero(), Fixed::from_int(1), Fixed::zero());
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &floor, 1);

  // Möller–Trumbore det == -1 raw: 1/det used to overflow _div128 (hardware #DE).
  PhysicsQueryHit hit{};
  const bool ok = world->raycast(
      FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1)),
      FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::from_raw(-1)),
      Fixed::from_int(20), Blunder::kDefaultColliderMask, false, hit);
  assert(!ok);
  world->destroy();
}

std::vector<PhysicsTriangle> floorPlusFarCloud() {
  std::vector<PhysicsTriangle> tris;
  tris.push_back(unitFloor());
  for (int i = 0; i < 256; ++i) {
    const Fixed x = Fixed::from_int(80 + i);
    PhysicsTriangle tri{};
    tri.v0 = FixedVec3(x, Fixed::from_int(-1), Fixed::from_int(40));
    tri.v1 = FixedVec3(x + Fixed::from_int(1), Fixed::from_int(-1), Fixed::from_int(40));
    tri.v2 = FixedVec3(x, Fixed::from_int(1), Fixed::from_int(40));
    tris.push_back(tri);
  }
  return tris;
}

void shapecast_hits_floor_among_far_triangles() {
  PhysicsWorld* world = PhysicsWorld::create();
  const std::vector<PhysicsTriangle> tris = floorPlusFarCloud();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, tris.data(), static_cast<uint32_t>(tris.size()));

  Blunder::PhysicsTransform pose{};
  pose.position.z = Fixed::from_int(2);
  PhysicsQueryHit hit{};
  const bool ok = world->shapecast(
      PhysicsSweepShape::Sphere, pose, FixedVec3{}, Fixed::from_int(1) / Fixed::from_int(2),
      Fixed::zero(), Fixed::zero(), FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
      Fixed::from_int(4), Blunder::kDefaultColliderMask, false, hit);
  assert(ok);
  assert(hit.hit);
  const Fixed expected = Fixed::from_int(2) - Fixed::from_int(1) / Fixed::from_int(2);
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(5);
  assert(hit.distance.raw() > (expected - slop).raw());
  assert(hit.distance.raw() < (expected + slop).raw());
  world->destroy();
}

void capsule_cast_shaft_hits_waist_ledge() {
  PhysicsWorld* world = PhysicsWorld::create();
  PhysicsTriangle ledge{};
  ledge.v0 = FixedVec3(Fixed::from_int(2), Fixed::from_int(-1), Fixed::zero());
  ledge.v1 = FixedVec3(Fixed::from_int(4), Fixed::from_int(-1), Fixed::zero());
  ledge.v2 = FixedVec3(Fixed::from_int(3), Fixed::from_int(1), Fixed::zero());
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &ledge, 1);

  Blunder::PhysicsTransform pose{};
  PhysicsQueryHit hit{};
  const bool ok = world->shapecast(
      PhysicsSweepShape::Capsule, pose, FixedVec3{}, Fixed::zero(),
      Fixed::from_int(1) / Fixed::from_int(2), Fixed::from_int(1),
      FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero()), Fixed::from_int(10),
      Blunder::kDefaultColliderMask, false, hit);
  assert(ok);
  assert(hit.hit);
  const Fixed expected = Fixed::from_int(3) / Fixed::from_int(2);
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(2);
  assert(hit.distance.raw() > (expected - slop).raw());
  assert(hit.distance.raw() < (expected + slop).raw());
  world->destroy();
}

void shapecast_skips_far_static_mesh() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle floor_body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(floor_body, &floor, 1);

  const std::vector<PhysicsTriangle> far = floorPlusFarCloud();
  Blunder::PhysicsTransform far_pose{};
  far_pose.position.x = Fixed::from_int(200);
  const RigidBodyHandle far_body =
      world->createRigidBody(MotionType::Static, far_pose, Fixed::zero());
  world->attachTriangleMeshCollider(far_body, far.data(), static_cast<uint32_t>(far.size()));

  Blunder::PhysicsTransform pose{};
  pose.position.z = Fixed::from_int(2);
  PhysicsQueryHit hit{};
  const bool ok = world->shapecast(
      PhysicsSweepShape::Capsule, pose, FixedVec3{}, Fixed::zero(),
      Fixed::from_int(1) / Fixed::from_int(2), Fixed::from_int(1),
      FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)), Fixed::from_int(6),
      Blunder::kDefaultColliderMask, false, hit);
  assert(ok);
  assert(hit.body == floor_body);
  world->destroy();
}

void idle_on_floor_keeps_floor_without_snap_cast() {
  PhysicsWorld* world = PhysicsWorld::create();
  Blunder::PhysicsCharacterMove move{};
  move.shape = PhysicsSweepShape::Sphere;
  move.pose.position.z = Fixed::from_int(1);
  move.radius = Fixed::from_int(1) / Fixed::from_int(2);
  move.snap_length = Fixed::from_int(1) / Fixed::from_int(5);
  move.was_on_floor = true;
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.on_floor);
  assert(result.pose.position.z.raw() == move.pose.position.z.raw());
  world->destroy();
}

void idle_in_air_still_snaps() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &floor, 1);

  Blunder::PhysicsCharacterMove move{};
  move.shape = PhysicsSweepShape::Sphere;
  move.pose.position.z = Fixed::from_int(1) / Fixed::from_int(2) +
                         Fixed::from_int(1) / Fixed::from_int(10);
  move.radius = Fixed::from_int(1) / Fixed::from_int(2);
  move.snap_length = Fixed::from_int(1) / Fixed::from_int(5);
  move.skin = Fixed::zero();
  move.was_on_floor = false;
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.on_floor);
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(10);
  assert(result.pose.position.z.raw() > (move.radius - slop).raw());
  assert(result.pose.position.z.raw() < (move.radius + slop).raw());
  world->destroy();
}

void falling_nonzero_move_still_snaps() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &floor, 1);

  Blunder::PhysicsCharacterMove move{};
  move.shape = PhysicsSweepShape::Sphere;
  move.pose.position.z = Fixed::from_int(3);
  move.displacement = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-8));
  move.radius = Fixed::from_int(1) / Fixed::from_int(2);
  move.snap_length = Fixed::from_int(1) / Fixed::from_int(5);
  move.skin = Fixed::zero();
  move.was_on_floor = true;
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.on_floor);
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(5);
  assert(result.pose.position.z.raw() > (move.radius - slop).raw());
  assert(result.pose.position.z.raw() < (move.radius + slop).raw());
  world->destroy();
}

void walk_on_floor_still_snaps() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = thinFloorPlate();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &floor, 1);

  Blunder::PhysicsCharacterMove move{};
  move.shape = PhysicsSweepShape::Sphere;
  move.radius = Fixed::from_int(7) / Fixed::from_int(10);
  move.pose.position = FixedVec3(Fixed::zero(), Fixed::zero(),
                                 move.radius + Fixed::from_int(1) / Fixed::from_int(10));
  move.displacement =
      FixedVec3(Fixed::from_int(1) / Fixed::from_int(10), Fixed::zero(), Fixed::zero());
  move.snap_length = Fixed::from_int(1) / Fixed::from_int(5);
  move.skin = Fixed::from_int(1) / Fixed::from_int(25);
  move.was_on_floor = true;
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.on_floor);
  assert(result.pose.position.x.raw() > 0);
  world->destroy();
}

void move_and_slide_sphere_walks_across_thin_trimesh_plate() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = thinFloorPlate();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  world->attachTriangleMeshCollider(body, &floor, 1);

  Blunder::PhysicsCharacterMove move{};
  move.shape = PhysicsSweepShape::Sphere;
  move.radius = Fixed::from_int(7) / Fixed::from_int(10);
  move.pose.position = FixedVec3(Fixed::zero(), Fixed::zero(), move.radius);
  move.displacement =
      FixedVec3(Fixed::from_int(1) / Fixed::from_int(10), Fixed::zero(), Fixed::zero());
  move.half_height = Fixed::zero();
  move.snap_length = Fixed::from_int(1) / Fixed::from_int(5);
  move.skin = Fixed::from_int(1) / Fixed::from_int(25);
  const Blunder::PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  assert(result.on_floor);
  assert(result.pose.position.x.raw() > 0);
  assert(result.pose.position.z.raw() > 0);
  world->destroy();
}

}  // namespace

int main() {
  ray_hits_static_triangle();
  sphere_cast_hits_static_box();
  box_shapecast_hits_static_capsule();
  capsule_cast_hits_static_box();
  trimesh_query_shape_rejected();
  mask_miss_and_hit();
  area_default_miss_opt_in_hit();
  area_does_not_block_dynamic();
  move_and_slide_wall();
  move_and_slide_floor();
  move_and_slide_box_floor_rest_height();
  move_and_slide_trimesh_floor_rest_height();
  sphere_cast_hits_thin_trimesh_plate();
  move_and_slide_sphere_trimesh_floor_rest();
  move_and_slide_sphere_mild_slope();
  grazing_ray_over_trimesh_floor_misses_without_trap();
  move_and_slide_sphere_walks_across_thin_trimesh_plate();
  shapecast_hits_floor_among_far_triangles();
  capsule_cast_shaft_hits_waist_ledge();
  shapecast_skips_far_static_mesh();
  idle_on_floor_keeps_floor_without_snap_cast();
  idle_in_air_still_snaps();
  falling_nonzero_move_still_snaps();
  walk_on_floor_still_snaps();
  return 0;
}
