#include "function/physics/physics_character.h"
#include "function/physics/physics_world.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

using Blunder::ColliderHandle;
using Blunder::Fixed;
using Blunder::FixedVec3;
using Blunder::MotionType;
using Blunder::PhysicsTriangle;
using Blunder::PhysicsWorld;
using Blunder::RigidBodyHandle;

int g_checks = 0;

void require(bool cond, const char* expr, int line) {
  ++g_checks;
  if (!cond) {
    std::fprintf(stderr, "FAIL physics_trimesh_test:%d: %s\n", line, expr);
    std::exit(1);
  }
}

#define CHECK(expr) require((expr), #expr, __LINE__)

Fixed testDt() { return Fixed::from_int(1) / Fixed::from_int(60); }

Fixed frac(int num, int den) { return Fixed::from_int(num) / Fixed::from_int(den); }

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
  CHECK(mesh.isValid());

  Blunder::PhysicsTransform capsule_pose{};
  capsule_pose.position.z = Fixed::from_int(4);
  const RigidBodyHandle capsule =
      world->createRigidBody(MotionType::Dynamic, capsule_pose, Fixed::from_int(1));
  world->attachCapsuleCollider(capsule, Fixed::from_int(1), Fixed::from_int(1));

  for (int i = 0; i < 180; ++i) {
    world->step(testDt());
  }

  const Fixed z = world->getPose(capsule).position.z;
  CHECK(z.raw() > Fixed::from_int(1).raw());
  CHECK(z.raw() < Fixed::from_int(4).raw());
  world->destroy();
}

void dynamic_trimesh_attach_rejected() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle dynamic =
      world->createRigidBody(MotionType::Dynamic, {}, Fixed::from_int(1));
  const ColliderHandle mesh = world->attachTriangleMeshCollider(dynamic, &floor, 1);
  CHECK(!mesh.isValid());
  world->attachSphereCollider(dynamic, Fixed::from_int(1));
  world->step(testDt());
  CHECK(world->getPose(dynamic).position.z.raw() < 0);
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
  CHECK(mesh.isValid());

  Blunder::PhysicsTransform capsule_pose{};
  capsule_pose.position.z = Fixed::from_int(4);
  const RigidBodyHandle capsule =
      world->createRigidBody(MotionType::Dynamic, capsule_pose, Fixed::from_int(1));
  world->attachCapsuleCollider(capsule, Fixed::from_int(1), Fixed::from_int(1));

  for (int i = 0; i < 180; ++i) {
    world->step(testDt());
  }

  const Fixed z = world->getPose(capsule).position.z;
  CHECK(z.raw() > Fixed::from_int(1).raw());
  CHECK(z.raw() < Fixed::from_int(4).raw());
  world->destroy();
}

void empty_triangle_list_skips() {
  PhysicsWorld* world = PhysicsWorld::create();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle mesh = world->attachTriangleMeshCollider(body, nullptr, 0);
  CHECK(!mesh.isValid());
  world->destroy();
}

void cylinder_rests_on_flat_face_of_static_trimesh() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle mesh_body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle mesh =
      world->attachTriangleMeshCollider(mesh_body, &floor, 1);
  CHECK(mesh.isValid());

  Blunder::PhysicsTransform cyl_pose{};
  cyl_pose.position.z = frac(75, 100);
  const RigidBodyHandle cyl =
      world->createRigidBody(MotionType::Dynamic, cyl_pose, Fixed::from_int(1));
  (void)world->attachCylinderCollider(cyl, Fixed::from_int(2), frac(1, 2));

  for (int i = 0; i < 60; ++i) {
    world->step(testDt());
  }

  const Fixed z = world->getPose(cyl).position.z;
  CHECK(z.raw() > frac(45, 100).raw());
  CHECK(z.raw() < frac(60, 100).raw());
  world->destroy();
}

void overlapping_character_can_escape_and_slide_vertical_trimesh() {
  using Blunder::PhysicsCharacterMove;
  using Blunder::PhysicsCharacterResult;
  using Blunder::PhysicsSweepShape;

  // Vertical wall at X = 0 facing -X (outward normal = (-1, 0, 0)).
  PhysicsTriangle wall_tris[2]{};
  wall_tris[0].v0 = FixedVec3(Fixed::zero(), Fixed::from_int(-10), Fixed::from_int(-10));
  wall_tris[0].v1 = FixedVec3(Fixed::zero(), Fixed::from_int(-10), Fixed::from_int(10));
  wall_tris[0].v2 = FixedVec3(Fixed::zero(), Fixed::from_int(10), Fixed::from_int(10));
  wall_tris[1].v0 = FixedVec3(Fixed::zero(), Fixed::from_int(-10), Fixed::from_int(-10));
  wall_tris[1].v1 = FixedVec3(Fixed::zero(), Fixed::from_int(10), Fixed::from_int(10));
  wall_tris[1].v2 = FixedVec3(Fixed::zero(), Fixed::from_int(10), Fixed::from_int(-10));

  PhysicsWorld* world = PhysicsWorld::create();
  const RigidBodyHandle wall_body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle wall =
      world->attachTriangleMeshCollider(wall_body, wall_tris, 2);
  CHECK(wall.isValid());

  const Fixed skin = frac(4, 100);
  const Fixed overlap_depths[3] = {
      frac(2, 10000),  // 0.0002 m micro-overlap
      frac(2, 100),    // 0.02 m
      frac(8, 100),    // 0.08 m
  };

  // Sphere (r = 0.7) and capsule (r = 0.35, hh = 0.25).
  for (Fixed overlap : overlap_depths) {
    const Fixed sphere_r = frac(7, 10);
    PhysicsCharacterMove away_sphere{};
    away_sphere.shape = PhysicsSweepShape::Sphere;
    away_sphere.radius = sphere_r;
    away_sphere.skin = skin;
    away_sphere.pose.position = FixedVec3(-(sphere_r - overlap), Fixed::zero(), Fixed::zero());
    away_sphere.displacement = FixedVec3(frac(-1, 2), Fixed::zero(), Fixed::zero());
    const PhysicsCharacterResult res_away_sphere = moveAndSlide(*world, away_sphere);
    CHECK(res_away_sphere.pose.position.x.raw() <
          (away_sphere.pose.position.x - frac(49, 100)).raw());

    PhysicsCharacterMove diag_away_sphere = away_sphere;
    diag_away_sphere.displacement = FixedVec3(frac(-4, 10), frac(3, 10), Fixed::zero());
    const PhysicsCharacterResult res_diag_sphere = moveAndSlide(*world, diag_away_sphere);
    CHECK(res_diag_sphere.pose.position.x.raw() <
          (away_sphere.pose.position.x - frac(39, 100)).raw());
    CHECK(res_diag_sphere.pose.position.y.raw() > frac(29, 100).raw());

    PhysicsCharacterMove slide_sphere = away_sphere;
    slide_sphere.displacement = FixedVec3(frac(2, 10), frac(5, 10), Fixed::zero());
    const PhysicsCharacterResult res_slide_sphere = moveAndSlide(*world, slide_sphere);
    CHECK(res_slide_sphere.pose.position.y.raw() > frac(4, 10).raw());

    const Fixed cap_r = frac(35, 100);
    PhysicsCharacterMove away_cap{};
    away_cap.shape = PhysicsSweepShape::Capsule;
    away_cap.radius = cap_r;
    away_cap.half_height = frac(25, 100);
    away_cap.skin = skin;
    away_cap.pose.position = FixedVec3(-(cap_r - overlap), Fixed::zero(), Fixed::zero());
    away_cap.displacement = FixedVec3(frac(-1, 2), Fixed::zero(), Fixed::zero());
    const PhysicsCharacterResult res_away_cap = moveAndSlide(*world, away_cap);
    CHECK(res_away_cap.pose.position.x.raw() <
          (away_cap.pose.position.x - frac(49, 100)).raw());

    PhysicsCharacterMove diag_away_cap = away_cap;
    diag_away_cap.displacement = FixedVec3(frac(-4, 10), frac(3, 10), Fixed::zero());
    const PhysicsCharacterResult res_diag_cap = moveAndSlide(*world, diag_away_cap);
    CHECK(res_diag_cap.pose.position.x.raw() <
          (away_cap.pose.position.x - frac(39, 100)).raw());
    CHECK(res_diag_cap.pose.position.y.raw() > frac(29, 100).raw());

    PhysicsCharacterMove slide_cap = away_cap;
    slide_cap.displacement = FixedVec3(frac(2, 10), frac(5, 10), Fixed::zero());
    const PhysicsCharacterResult res_slide_cap = moveAndSlide(*world, slide_cap);
    CHECK(res_slide_cap.pose.position.y.raw() > frac(4, 10).raw());
  }

  world->destroy();
}

void overlapping_character_can_escape_primitives() {
  using Blunder::PhysicsCharacterMove;
  using Blunder::PhysicsCharacterResult;
  using Blunder::PhysicsSweepShape;

  const Fixed skin = frac(4, 100);
  const Fixed cap_r = frac(35, 100);
  const Fixed cap_hh = frac(25, 100);

  // Cylinder at origin (r=1, hh=2). Character overlaps on -X side by 0.02 m.
  {
    PhysicsWorld* world = PhysicsWorld::create();
    const RigidBodyHandle body = world->createRigidBody(MotionType::Static, {}, Fixed::zero());
    const ColliderHandle cyl =
        world->attachCylinderCollider(body, Fixed::from_int(1), Fixed::from_int(2));
    CHECK(cyl.isValid());

    PhysicsCharacterMove away{};
    away.shape = PhysicsSweepShape::Capsule;
    away.radius = cap_r;
    away.half_height = cap_hh;
    away.skin = skin;
    away.pose.position = FixedVec3(-(Fixed::from_int(1) + cap_r - frac(2, 100)),
                                   Fixed::zero(), Fixed::zero());
    away.displacement = FixedVec3(frac(-1, 2), Fixed::zero(), Fixed::zero());
    const PhysicsCharacterResult res_away = moveAndSlide(*world, away);
    CHECK(res_away.pose.position.x.raw() < (away.pose.position.x - frac(49, 100)).raw());

    // Tiny escape that still ends slightly inside expanded cylinder must not hit fallback.
    PhysicsCharacterMove tiny_away = away;
    tiny_away.displacement = FixedVec3(frac(-1, 100), Fixed::zero(), Fixed::zero());
    const PhysicsCharacterResult res_tiny = moveAndSlide(*world, tiny_away);
    CHECK(res_tiny.pose.position.x.raw() < (tiny_away.pose.position.x - frac(9, 1000)).raw());

    PhysicsCharacterMove slide = away;
    slide.displacement = FixedVec3(frac(2, 10), frac(5, 10), Fixed::zero());
    const PhysicsCharacterResult res_slide = moveAndSlide(*world, slide);
    CHECK(res_slide.pose.position.y.raw() > frac(3, 10).raw());
    world->destroy();
  }

  // Box at origin (he=(1, 1, 2)). Character overlaps on -X side by 0.02 m.
  {
    PhysicsWorld* world = PhysicsWorld::create();
    const RigidBodyHandle body = world->createRigidBody(MotionType::Static, {}, Fixed::zero());
    const ColliderHandle box = world->attachBoxCollider(
        body, FixedVec3(Fixed::from_int(1), Fixed::from_int(1), Fixed::from_int(2)));
    CHECK(box.isValid());

    PhysicsCharacterMove away{};
    away.shape = PhysicsSweepShape::Capsule;
    away.radius = cap_r;
    away.half_height = cap_hh;
    away.skin = skin;
    away.pose.position = FixedVec3(-(Fixed::from_int(1) + cap_r - frac(2, 100)),
                                   Fixed::zero(), Fixed::zero());
    away.displacement = FixedVec3(frac(-1, 2), Fixed::zero(), Fixed::zero());
    const PhysicsCharacterResult res_away = moveAndSlide(*world, away);
    CHECK(res_away.pose.position.x.raw() < (away.pose.position.x - frac(49, 100)).raw());

    PhysicsCharacterMove slide = away;
    slide.displacement = FixedVec3(frac(2, 10), frac(5, 10), Fixed::zero());
    const PhysicsCharacterResult res_slide = moveAndSlide(*world, slide);
    CHECK(res_slide.pose.position.y.raw() > frac(4, 10).raw());
    world->destroy();
  }
}

void overlapping_tilted_cylinders_slide_without_freezing() {
  using Blunder::FixedQuat;
  using Blunder::PhysicsCharacterMove;
  using Blunder::PhysicsCharacterResult;
  using Blunder::PhysicsSweepShape;
  using Blunder::PhysicsTransform;
  // Regression for diagonal/tilted cylinder overlap where slideAlong produces a
  // tangent vector whose fixed-point dot product with the outward normal can
  // round slightly negative, freezing moveAndSlide at t=0 across iterations.
  const Fixed cap_r = frac(35, 100);
  const Fixed cap_hh = frac(25, 100);
  const Fixed skin = frac(4, 100);

  // Pair of tilted static cylinders forming an angled corner, plus a floor plane.
  PhysicsWorld* world = PhysicsWorld::create();

  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle floor_body = world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  CHECK(world->attachTriangleMeshCollider(floor_body, &floor, 1).isValid());

  // Slight tilt around X/Y/Z so cylinder normals are non-axis-aligned in 3D.
  PhysicsTransform t1{};
  t1.position = FixedVec3(frac(-23, 100), frac(-79, 100), frac(98, 100));
  t1.rotation = FixedQuat(frac(4, 100), frac(-85, 1000), frac(33, 1000), frac(995, 1000));
  const RigidBodyHandle b1 = world->createRigidBody(MotionType::Static, t1, Fixed::zero());
  CHECK(world->attachCylinderCollider(b1, frac(396, 1000), frac(125, 100)).isValid());

  PhysicsTransform t2{};
  t2.position = FixedVec3(frac(130, 100), frac(-60, 100), frac(19, 100));
  t2.rotation = FixedQuat(Fixed::zero(), frac(631, 1000), Fixed::zero(), frac(775, 1000));
  const RigidBodyHandle b2 = world->createRigidBody(MotionType::Static, t2, Fixed::zero());
  CHECK(world->attachCylinderCollider(b2, frac(531, 1000), frac(1234, 1000)).isValid());

  const Fixed cap_center_z = cap_r + cap_hh;
  PhysicsCharacterMove move{};
  move.shape = PhysicsSweepShape::Capsule;
  move.radius = cap_r;
  move.half_height = cap_hh;
  move.skin = skin;
  move.pose.position = FixedVec3(Fixed::zero(), Fixed::zero(), cap_center_z);
  const FixedVec3 target(frac(-8, 10), Fixed::from_int(-6), cap_center_z);
  const FixedVec3 start_pos = move.pose.position;

  // Step 90 frames (~3s at 30 Hz) pulling toward target; capsule must slide free
  // and make substantial progress instead of pinning near the origin.
  for (int step = 0; step < 90; ++step) {
    const FixedVec3 to_target = target - move.pose.position;
    const Fixed len_sq = to_target.x * to_target.x + to_target.y * to_target.y;
    const Fixed len = sqrt(len_sq);
    if (len.raw() <= frac(5, 100).raw()) {
      break;
    }
    const Fixed step_len = frac(66, 1000);
    move.displacement = FixedVec3(to_target.x / len * step_len, to_target.y / len * step_len,
                                  Fixed::zero());
    move.snap_length = frac(2, 10);
    const PhysicsCharacterResult res = moveAndSlide(*world, move);
    move.pose = res.pose;
    if (move.pose.position.z.raw() < cap_center_z.raw()) {
      move.pose.position.z = cap_center_z;
    }
  }

  const FixedVec3 delta = move.pose.position - start_pos;
  const Fixed moved = sqrt(delta.x * delta.x + delta.y * delta.y);
  CHECK(moved.raw() > Fixed::from_int(1).raw());

  // Single tilted cylinder tangent-slide check (one frame starting 0.01 m inside).
  PhysicsWorld* single = PhysicsWorld::create();
  PhysicsTransform ts{};
  ts.position = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::zero());
  ts.rotation = FixedQuat(frac(1, 10), frac(15, 100), frac(5, 100), frac(982, 1000));
  const RigidBodyHandle bs = single->createRigidBody(MotionType::Static, ts, Fixed::zero());
  CHECK(single->attachCylinderCollider(bs, frac(1, 2), Fixed::from_int(2)).isValid());

  PhysicsCharacterMove sm{};
  sm.shape = PhysicsSweepShape::Capsule;
  sm.radius = cap_r;
  sm.half_height = cap_hh;
  sm.skin = skin;
  sm.pose.position = FixedVec3(frac(83, 100), frac(1, 10), Fixed::zero());
  sm.displacement = FixedVec3(frac(-4, 10), frac(4, 10), Fixed::zero());
  const PhysicsCharacterResult sres = moveAndSlide(*single, sm);
  CHECK(sres.pose.position.y.raw() > frac(2, 10).raw());
  single->destroy();
  world->destroy();
}

void query_only_trimesh_is_non_blocking_but_raycastable() {
  PhysicsWorld* world = PhysicsWorld::create();
  const PhysicsTriangle floor = unitFloor();
  const RigidBodyHandle body =
      world->createRigidBody(MotionType::Static, {}, Fixed::zero());
  const ColliderHandle mesh =
      world->attachTriangleMeshCollider(body, &floor, 1);
  CHECK(mesh.isValid());
  world->setColliderQueryOnly(mesh, true);
  world->setColliderLayer(mesh, 16u);

  Blunder::PhysicsQueryHit hit{};
  const FixedVec3 origin(Fixed::zero(), Fixed::zero(), Fixed::from_int(2));
  const FixedVec3 down(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1));
  CHECK(!world->raycast(origin, down, Fixed::from_int(5), 16u, false, hit));
  CHECK(world->raycast(origin, down, Fixed::from_int(5), 16u, true, hit));
  CHECK(hit.is_area);

  Blunder::PhysicsCharacterMove move{};
  move.shape = Blunder::PhysicsSweepShape::Sphere;
  move.radius = frac(1, 2);
  move.skin = frac(4, 100);
  move.mask = 0xFFFFFFFFu;
  move.pose.position = origin;
  move.displacement = FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(-4));
  const Blunder::PhysicsCharacterResult res = moveAndSlide(*world, move);
  CHECK(res.pose.position.z.raw() < Fixed::from_int(-1).raw());
  world->destroy();
}

}  // namespace

int main() {
  capsule_rests_on_static_trimesh();
  capsule_rests_on_many_triangle_mesh();
  dynamic_trimesh_attach_rejected();
  empty_triangle_list_skips();
  cylinder_rests_on_flat_face_of_static_trimesh();
  overlapping_character_can_escape_and_slide_vertical_trimesh();
  overlapping_character_can_escape_primitives();
  overlapping_tilted_cylinders_slide_without_freezing();
  query_only_trimesh_is_non_blocking_but_raycastable();
  std::printf("physics_trimesh_test: %d checks passed\n", g_checks);
  return 0;
}
