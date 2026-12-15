#include "function/physics/physics_world.h"

#include <cassert>
#include <cstdint>

namespace {

using Blunder::ColliderHandle;
using Blunder::ColliderShape;
using Blunder::Fixed;
using Blunder::FixedQuat;
using Blunder::FixedVec3;
using Blunder::MotionType;
using Blunder::PhysicsMaterial;
using Blunder::PhysicsTransform;
using Blunder::PhysicsWorld;
using Blunder::RigidBodyHandle;

Fixed testDt() { return Fixed::from_int(1) / Fixed::from_int(60); }

Fixed testGravityZ() { return -(Fixed::from_int(981) / Fixed::from_int(100)); }

void world_create_destroy() {
  PhysicsWorld* world = PhysicsWorld::create();
  assert(world != nullptr);
  world->destroy();
}

void dynamic_body_free_fall_under_gravity() {
  PhysicsWorld* world = PhysicsWorld::create();

  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Dynamic, PhysicsTransform{}, Fixed::from_int(1));
  assert(body.isValid());

  world->step(testDt());

  const PhysicsTransform pose = world->getPose(body);
  assert(pose.position.z.raw() < 0);

  world->destroy();
}

void default_gravity_is_z_down() {
  PhysicsWorld* world = PhysicsWorld::create();

  const FixedVec3 gravity = world->getGravity();
  assert(gravity.x == Fixed::zero());
  assert(gravity.y == Fixed::zero());
  assert(gravity.z == testGravityZ());

  world->destroy();
}

void gravity_override() {
  PhysicsWorld* world = PhysicsWorld::create();
  world->setGravity(FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-5)));

  const FixedVec3 gravity = world->getGravity();
  assert(gravity.z == Fixed::from_int(-5));

  world->destroy();
}

void static_body_does_not_move() {
  PhysicsWorld* world = PhysicsWorld::create();

  const RigidBodyHandle body = world->createRigidBody(MotionType::Static, PhysicsTransform{}, Fixed::zero());
  world->step(testDt());

  const PhysicsTransform pose = world->getPose(body);
  assert(pose.position.z == Fixed::zero());

  world->destroy();
}

void attach_box_collider_default_material() {
  PhysicsWorld* world = PhysicsWorld::create();

  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Dynamic, PhysicsTransform{}, Fixed::from_int(1));
  const ColliderHandle collider = world->attachBoxCollider(
      body, FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));
  assert(collider.isValid());

  const PhysicsMaterial material = world->getColliderMaterial(collider);
  assert(material.friction == Fixed::zero());
  assert(material.restitution == Fixed::zero());

  world->destroy();
}

void attach_sphere_and_capsule_colliders() {
  PhysicsWorld* world = PhysicsWorld::create();

  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Dynamic, PhysicsTransform{}, Fixed::from_int(1));
  const ColliderHandle sphere = world->attachSphereCollider(body, Fixed::from_int(1));
  const ColliderHandle capsule =
      world->attachCapsuleCollider(body, Fixed::from_int(1), Fixed::from_int(2));
  assert(sphere.isValid());
  assert(capsule.isValid());
  assert(world->getColliderShape(sphere) == ColliderShape::Sphere);
  assert(world->getColliderShape(capsule) == ColliderShape::Capsule);

  world->destroy();
}

void apply_force_and_clear() {
  PhysicsWorld* world = PhysicsWorld::create();

  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Dynamic, PhysicsTransform{}, Fixed::from_int(2));
  world->applyForce(body, FixedVec3(Fixed::from_int(10), Fixed::zero(), Fixed::zero()));
  world->step(testDt());

  const FixedVec3 velocity = world->getLinearVelocity(body);
  assert(velocity.x.raw() > 0);

  world->clearForces(body);
  const PhysicsTransform pose_before = world->getPose(body);
  world->step(testDt());
  const PhysicsTransform pose_after = world->getPose(body);
  const Fixed delta_x = pose_after.position.x - pose_before.position.x;
  const Fixed dt = testDt();
  assert(delta_x == velocity.x * dt);

  world->destroy();
}

void kinematic_target_pose_sets_velocity_and_position() {
  PhysicsWorld* world = PhysicsWorld::create();

  PhysicsTransform start{};
  start.position.z = Fixed::zero();
  const RigidBodyHandle body = world->createRigidBody(MotionType::Kinematic, start, Fixed::zero());

  PhysicsTransform target{};
  target.position.z = Fixed::from_int(1);
  world->setKinematicTarget(body, target);
  world->step(testDt());

  const PhysicsTransform pose = world->getPose(body);
  assert(pose.position.z == target.position.z);

  const FixedVec3 velocity = world->getLinearVelocity(body);
  assert(velocity.z == Fixed::from_int(1) / testDt());

  world->destroy();
}

void destroy_rigid_body_removes_colliders() {
  PhysicsWorld* world = PhysicsWorld::create();

  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Dynamic, PhysicsTransform{}, Fixed::from_int(1));
  const ColliderHandle collider = world->attachBoxCollider(
      body, FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));
  world->destroyRigidBody(body);
  assert(!world->isColliderValid(collider));

  world->destroy();
}

bool speedBelow(const FixedVec3& velocity, int64_t threshold_raw) {
  const Fixed threshold = Fixed::from_raw(threshold_raw);
  const Fixed speed_sq =
      velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z;
  return speed_sq.raw() <= threshold.raw() * threshold.raw();
}

void dynamic_rest_on_static_floor() {
  PhysicsWorld* world = PhysicsWorld::create();

  PhysicsTransform floor_pose{};
  const RigidBodyHandle floor = world->createRigidBody(MotionType::Static, floor_pose, Fixed::zero());
  world->attachBoxCollider(floor, FixedVec3(Fixed::from_int(10), Fixed::from_int(10), Fixed::from_int(1)));

  PhysicsTransform box_pose{};
  box_pose.position.z = Fixed::from_int(5);
  const RigidBodyHandle box = world->createRigidBody(MotionType::Dynamic, box_pose, Fixed::from_int(1));
  world->attachBoxCollider(box, FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));

  const Fixed dt = testDt();
  for (int i = 0; i < 180; ++i) {
    world->step(dt);
  }

  const FixedVec3 velocity = world->getLinearVelocity(box);
  assert(speedBelow(velocity, Fixed::kOne / 10));
  assert(world->getPose(box).position.z.raw() > Fixed::from_int(1).raw());

  world->destroy();
}

void kinematic_platform_pushes_dynamic() {
  PhysicsWorld* world = PhysicsWorld::create();
  world->setGravity(FixedVec3{});

  PhysicsTransform platform_pose{};
  platform_pose.position.z = Fixed::from_int(2);
  const RigidBodyHandle platform = world->createRigidBody(MotionType::Kinematic, platform_pose, Fixed::zero());
  world->attachBoxCollider(platform, FixedVec3(Fixed::from_int(2), Fixed::from_int(2), Fixed::from_int(1)));

  PhysicsTransform box_pose{};
  box_pose.position.z = Fixed::from_int(4);
  const RigidBodyHandle box = world->createRigidBody(MotionType::Dynamic, box_pose, Fixed::from_int(1));
  world->attachBoxCollider(box, FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));

  const Fixed dt = testDt();
  for (int i = 0; i < 30; ++i) {
    world->step(dt);
  }

  const Fixed z_before = world->getPose(box).position.z;

  for (int i = 0; i < 60; ++i) {
    PhysicsTransform target = platform_pose;
    target.position.z = platform_pose.position.z + (Fixed::from_int(i + 1) * (Fixed::from_int(2) / Fixed::from_int(60)));
    world->setKinematicTarget(platform, target);
    world->step(dt);
  }

  const Fixed z_after = world->getPose(box).position.z;
  assert(z_after.raw() > z_before.raw());

  world->destroy();
}

void sleep_then_wake_on_hit() {
  PhysicsWorld* world = PhysicsWorld::create();

  PhysicsTransform floor_pose{};
  const RigidBodyHandle floor = world->createRigidBody(MotionType::Static, floor_pose, Fixed::zero());
  world->attachBoxCollider(floor, FixedVec3(Fixed::from_int(10), Fixed::from_int(10), Fixed::from_int(1)));

  PhysicsTransform box_pose{};
  box_pose.position.z = Fixed::from_int(3);
  const RigidBodyHandle box = world->createRigidBody(MotionType::Dynamic, box_pose, Fixed::from_int(1));
  world->attachBoxCollider(box, FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)));

  const Fixed dt = testDt();
  for (int i = 0; i < 480; ++i) {
    world->step(dt);
  }
  assert(world->isBodySleeping(box));

  world->applyImpulse(box, FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero()));
  world->step(testDt());
  assert(!world->isBodySleeping(box));

  world->destroy();
}

void incline_friction_holds() {
  PhysicsWorld* world = PhysicsWorld::create();
  world->setGravity(FixedVec3(Fixed::from_int(-3), Fixed::zero(), -(Fixed::from_int(981) / Fixed::from_int(100))));

  PhysicsMaterial high_friction{};
  high_friction.friction = Fixed::from_int(1) / Fixed::from_int(2);

  PhysicsTransform floor_pose{};
  const RigidBodyHandle floor = world->createRigidBody(MotionType::Static, floor_pose, Fixed::zero());
  world->attachBoxCollider(floor, FixedVec3(Fixed::from_int(10), Fixed::from_int(10), Fixed::from_int(1)), high_friction);

  PhysicsTransform box_pose{};
  box_pose.position.z = Fixed::from_int(3);
  const RigidBodyHandle box = world->createRigidBody(MotionType::Dynamic, box_pose, Fixed::from_int(1));
  world->attachBoxCollider(box, FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(1)), high_friction);

  const Fixed dt = testDt();
  for (int i = 0; i < 60; ++i) {
    world->step(dt);
  }
  for (int i = 0; i < 180; ++i) {
    world->step(dt);
  }

  const FixedVec3 velocity = world->getLinearVelocity(box);
  assert(speedBelow(velocity, Fixed::kOne / 5));

  world->destroy();
}

void sphere_drops_and_rests_on_box() {
  PhysicsWorld* world = PhysicsWorld::create();

  PhysicsTransform floor_pose{};
  const RigidBodyHandle floor = world->createRigidBody(MotionType::Static, floor_pose, Fixed::zero());
  world->attachBoxCollider(floor, FixedVec3(Fixed::from_int(10), Fixed::from_int(10), Fixed::from_int(1)));

  PhysicsTransform sphere_pose{};
  sphere_pose.position.z = Fixed::from_int(6);
  const RigidBodyHandle sphere = world->createRigidBody(MotionType::Dynamic, sphere_pose, Fixed::from_int(1));
  world->attachSphereCollider(sphere, Fixed::from_int(1));

  const Fixed dt = testDt();
  for (int i = 0; i < 180; ++i) {
    world->step(dt);
  }

  const FixedVec3 velocity = world->getLinearVelocity(sphere);
  assert(speedBelow(velocity, Fixed::kOne / 10));
  assert(world->getPose(sphere).position.z.raw() > Fixed::from_int(1).raw());

  world->destroy();
}

void cylinder_collider_raycast_shapecast_and_contact() {
  PhysicsWorld* world = PhysicsWorld::create();
  PhysicsTransform cyl_pose{};
  cyl_pose.position = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero());
  const RigidBodyHandle cyl_body =
      world->createRigidBody(MotionType::Static, cyl_pose, Fixed::zero());
  // Flat wide cylinder (radius=2, half_height=0.5 -> height=1 < 2*radius)
  const ColliderHandle cyl = world->attachCylinderCollider(
      cyl_body, Fixed::from_int(2), Fixed::from_int(1) / Fixed::from_int(2));
  assert(world->isColliderValid(cyl));
  assert(world->getColliderShape(cyl) == ColliderShape::Cylinder);

  // Raycast from side hits cylinder wall at x = -2 (distance = 3 from x = -5)
  Blunder::PhysicsQueryHit hit{};
  assert(world->raycast(FixedVec3(Fixed::from_int(-5), Fixed::zero(), Fixed::zero()),
                        FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero()),
                        Fixed::from_int(10), Blunder::kDefaultColliderMask, false, hit));
  assert(hit.hit && hit.collider == cyl);
  assert(hit.distance.raw() > Fixed::from_int(2).raw() &&
         hit.distance.raw() < Fixed::from_int(4).raw());

  // Raycast straight down hits flat top cap at z = +0.5 (not rounded dome at z = +2!)
  Blunder::PhysicsQueryHit cap_hit{};
  assert(world->raycast(FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::from_int(3)),
                        FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1)),
                        Fixed::from_int(5), Blunder::kDefaultColliderMask, false, cap_hit));
  assert(cap_hit.hit && cap_hit.collider == cyl);
  // Distance from z=3 to z=0.5 is 2.5
  assert(cap_hit.distance.raw() > (Fixed::from_int(24) / Fixed::from_int(10)).raw() &&
         cap_hit.distance.raw() < (Fixed::from_int(26) / Fixed::from_int(10)).raw());

  // Sphere shapecast hits cylinder side wall
  Blunder::PhysicsQueryHit sweep_hit{};
  PhysicsTransform sweep_pose{};
  sweep_pose.position = FixedVec3(Fixed::from_int(-5), Fixed::zero(), Fixed::zero());
  assert(world->shapecast(Blunder::PhysicsSweepShape::Sphere, sweep_pose, FixedVec3{},
                          Fixed::from_int(1) / Fixed::from_int(2), Fixed::zero(), Fixed::zero(),
                          FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::zero()),
                          Fixed::from_int(10), Blunder::kDefaultColliderMask, false, sweep_hit));
  assert(sweep_hit.hit && sweep_hit.collider == cyl);

  // Dynamic sphere drops from z=1.3 and rests on flat cylinder cap (z = 0.5 + 0.5 = 1.0).
  // Without contact it falls to ~0.75; with a rounded capsule dome it would be pushed above z=2.5.
  PhysicsTransform sphere_pose{};
  sphere_pose.position =
      FixedVec3(Fixed::from_int(1), Fixed::zero(), Fixed::from_int(13) / Fixed::from_int(10));
  const RigidBodyHandle sphere =
      world->createRigidBody(MotionType::Dynamic, sphere_pose, Fixed::from_int(1));
  (void)world->attachSphereCollider(sphere, Fixed::from_int(1) / Fixed::from_int(2));
  const Fixed dt = testDt();
  for (int i = 0; i < 60; ++i) {
    world->step(dt);
  }
  const Fixed settled_z = world->getPose(sphere).position.z;
  assert(settled_z.raw() > (Fixed::from_int(9) / Fixed::from_int(10)).raw() &&
         settled_z.raw() < (Fixed::from_int(115) / Fixed::from_int(100)).raw());

  // Dynamic box drops from z=1.25 onto flat cylinder cap (z = 0.5 + 0.5 = 1.0).
  // A sphere proxy of radius=2 would produce ~2.0 penetration and launch it above z=2.5.
  PhysicsTransform box_pose{};
  box_pose.position =
      FixedVec3(Fixed::from_int(-1), Fixed::zero(), Fixed::from_int(125) / Fixed::from_int(100));
  const RigidBodyHandle box =
      world->createRigidBody(MotionType::Dynamic, box_pose, Fixed::from_int(1));
  (void)world->attachBoxCollider(
      box, FixedVec3(Fixed::from_int(1) / Fixed::from_int(2),
                     Fixed::from_int(1) / Fixed::from_int(2),
                     Fixed::from_int(1) / Fixed::from_int(2)));
  for (int i = 0; i < 60; ++i) {
    world->step(dt);
  }
  const Fixed box_z = world->getPose(box).position.z;
  assert(box_z.raw() > (Fixed::from_int(9) / Fixed::from_int(10)).raw() &&
         box_z.raw() < (Fixed::from_int(115) / Fixed::from_int(100)).raw());

  world->destroy();
}

}  // namespace

int main() {
  world_create_destroy();
  dynamic_body_free_fall_under_gravity();
  default_gravity_is_z_down();
  gravity_override();
  static_body_does_not_move();
  attach_box_collider_default_material();
  attach_sphere_and_capsule_colliders();
  apply_force_and_clear();
  kinematic_target_pose_sets_velocity_and_position();
  destroy_rigid_body_removes_colliders();
  dynamic_rest_on_static_floor();
  kinematic_platform_pushes_dynamic();
  sleep_then_wake_on_hit();
  incline_friction_holds();
  sphere_drops_and_rests_on_box();
  cylinder_collider_raycast_shapecast_and_contact();
  return 0;
}
