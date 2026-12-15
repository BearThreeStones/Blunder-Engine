#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object_db.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/physics/physics_world.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/collider_component.h"
#include "runtime/function/scene/scene_instance.h"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdio>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

bool float_near(float a, float b, float eps = 0.05f) {
  return std::fabs(a - b) <= eps;
}

void ensureLogger() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

}  // namespace

int main() {
  using namespace Blunder;
  ensureLogger();
  ObjectDB::clear();

  {
    SceneInstance scene;
    const EntityId id =
        scene.createEntity("Box", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    ColliderComponent collider{};
    collider.shape = ColliderShapeKind::Box;
    collider.body_kind = ColliderBodyKind::Static;
    collider.box_half_extents = Vec3(1.0f, 1.0f, 1.0f);
    scene.setCollider(id, collider);

    PhysicsManager physics;
    expect_true("instantiate creates world", physics.ensureWorld(scene) != nullptr);
    PhysicsSceneHit hit{};
    expect_true("1m box ray hits",
                physics.raycast(scene, Vec3(0.0f, 0.0f, 5.0f),
                                Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                kDefaultColliderMask, false, hit) &&
                    hit.hit);
    expect_true("identity metres (not x100)", float_near(hit.distance, 4.0f, 0.1f));
  }

  {
    SceneInstance scene;
    const EntityId floor_id =
        scene.createEntity("Floor", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    ColliderComponent floor{};
    floor.box_half_extents = Vec3(8.0f, 8.0f, 0.25f);
    scene.setCollider(floor_id, floor);

    PhysicsManager physics;
    PhysicsWorld* world = physics.ensureWorld(scene);
    expect_true("play host world", world != nullptr);
    if (world != nullptr) {
      PhysicsTransform pose{};
      pose.position.z = Fixed::from_int(4);
      const RigidBodyHandle dynamic =
          world->createRigidBody(MotionType::Dynamic, pose, Fixed::from_int(1));
      world->attachSphereCollider(dynamic, Fixed::from_int(1));
      const int64_t z0 = world->getPose(dynamic).position.z.raw();
      physics.tick(1.0f / 60.0f, false, false);
      expect_true("edit does not step dynamics",
                  world->getPose(dynamic).position.z.raw() == z0);
      physics.tick(1.0f, true, true);
      expect_true("pause skips steps",
                  world->getPose(dynamic).position.z.raw() == z0);
      physics.tick(1.0f, true, false);
      expect_true("play steps dynamics",
                  world->getPose(dynamic).position.z.raw() < z0);
    }
  }

  {
    SceneInstance scene;
    const EntityId id =
        scene.createEntity("Moved", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    ColliderComponent collider{};
    collider.box_half_extents = Vec3(1.0f, 1.0f, 1.0f);
    scene.setCollider(id, collider);

    auto physics = eastl::make_shared<PhysicsManager>();
    g_runtime_global_context.m_physics_manager = physics;
    physics->ensureWorld(scene);
    PhysicsSceneHit origin_hit{};
    expect_true("query at origin",
                physics->raycast(scene, Vec3(0.0f, 0.0f, 5.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, origin_hit));
    scene.setTransform(id, Vec3(0.0f, 0.0f, 10.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    PhysicsSceneHit moved_hit{};
    expect_true("edit query after TRS",
                physics->raycast(scene, Vec3(0.0f, 0.0f, 15.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, moved_hit) &&
                    moved_hit.hit);
    PhysicsSceneHit stale{};
    expect_true("old pose miss after TRS",
                !physics->raycast(scene, Vec3(0.0f, 0.0f, 5.0f),
                                  Vec3(0.0f, 0.0f, -1.0f), 3.0f,
                                  kDefaultColliderMask, false, stale));
    g_runtime_global_context.m_physics_manager.reset();
  }

  {
    SceneInstance scene;
    const EntityId wall_id =
        scene.createEntity("Wall", Vec3(3, 0, 1), glm::identity<Quat>(), Vec3(1));
    ColliderComponent wall{};
    wall.box_half_extents = Vec3(0.5f, 4.0f, 4.0f);
    scene.setCollider(wall_id, wall);

    const EntityId walker_id =
        scene.createEntity("Walker", Vec3(0, 0, 1), glm::identity<Quat>(), Vec3(1));
    CharacterControllerComponent cct{};
    scene.setCharacterController(walker_id, cct);

    auto physics = eastl::make_shared<PhysicsManager>();
    g_runtime_global_context.m_physics_manager = physics;
    expect_true("cct world", physics->ensureWorld(scene) != nullptr);
    scene.setTransform(walker_id, Vec3(8.0f, 0.0f, 1.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    Vec3 pos{};
    Quat rot = glm::identity<Quat>();
    Vec3 scale{1.0f};
    expect_true("teleport reads back",
                scene.getTransform(walker_id, pos, rot, scale) &&
                    float_near(pos.x, 8.0f, 0.01f));

    scene.setTransform(walker_id, Vec3(0.0f, 0.0f, 1.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    expect_true("move and slide",
                physics->moveAndSlide(scene, walker_id, Vec3(10.0f, 0.0f, 0.0f)));
    expect_true("slide blocked by wall",
                scene.getTransform(walker_id, pos, rot, scale) && pos.x < 3.0f);
    const CharacterControllerComponent* after = scene.getCharacterController(walker_id);
    expect_true("on wall after slide", after != nullptr && after->on_wall);
    g_runtime_global_context.m_physics_manager.reset();
  }

  {
    SceneInstance scene;
    const EntityId floor_id =
        scene.createEntity("Floor", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    ColliderComponent floor{};
    floor.box_half_extents = Vec3(8.0f, 8.0f, 0.25f);
    scene.setCollider(floor_id, floor);

    const EntityId walker_id =
        scene.createEntity("Walker", Vec3(0, 0, 4), glm::identity<Quat>(), Vec3(1));
    CharacterControllerComponent cct{};
    scene.setCharacterController(walker_id, cct);

    PhysicsManager physics;
    expect_true("walker drop",
                physics.moveAndSlide(scene, walker_id, Vec3(0.0f, 0.0f, -10.0f)));
    Vec3 pos{};
    Quat rot = glm::identity<Quat>();
    Vec3 scale{1.0f};
    expect_true("walker rest transform",
                scene.getTransform(walker_id, pos, rot, scale));
    // Floor top 0.25 + height/2 0.9 + skin 0.04 = 1.19. Sphere-at-origin rest is ~0.69.
    expect_true("walker rest height/2", float_near(pos.z, 1.19f, 0.12f));
    const CharacterControllerComponent* after = scene.getCharacterController(walker_id);
    expect_true("walker on floor", after != nullptr && after->on_floor);
  }

  {
    auto physics = eastl::make_shared<PhysicsManager>();
    g_runtime_global_context.m_physics_manager = physics;
    {
      SceneInstance scene;
      const EntityId id =
          scene.createEntity("Box", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
      ColliderComponent collider{};
      collider.box_half_extents = Vec3(1.0f, 1.0f, 1.0f);
      scene.setCollider(id, collider);
      expect_true("bind before destroy", physics->ensureWorld(scene) != nullptr);
    }
    physics->tick(1.0f / 60.0f, true, false);
    expect_true("tick after scene destroy", true);
    g_runtime_global_context.m_physics_manager.reset();
  }

  {
    SceneInstance scene;
    const EntityId id =
        scene.createEntity("Box", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    ColliderComponent collider{};
    collider.box_half_extents = Vec3(1.0f, 1.0f, 1.0f);
    scene.setCollider(id, collider);
    PhysicsManager physics;
    expect_true("unbind world created", physics.ensureWorld(scene) != nullptr);
    physics.unbind(&scene);
    expect_true("unbind drops world", physics.worldFor(&scene) == nullptr);
    physics.tick(1.0f / 60.0f, true, false);
  }

  {
    SceneInstance scene;
    const EntityId id =
        scene.createEntity("KinematicMesh", Vec3(0, 0, 0), glm::identity<Quat>(),
                           Vec3(1));
    ColliderComponent mesh{};
    mesh.shape = ColliderShapeKind::TriangleMesh;
    mesh.body_kind = ColliderBodyKind::Kinematic;
    ColliderTriangle tri{};
    tri.v0 = Vec3(-2, -2, 0);
    tri.v1 = Vec3(2, -2, 0);
    tri.v2 = Vec3(0, 2, 0);
    mesh.triangles.push_back(tri);
    scene.setCollider(id, mesh);

    PhysicsManager physics;
    physics.ensureWorld(scene);
    PhysicsSceneHit hit{};
    expect_true("non-static trimesh skipped (no auto-box)",
                !physics.raycast(scene, Vec3(0.0f, 0.0f, 5.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, hit));
  }

  {
    SceneInstance scene;
    const EntityId id =
        scene.createEntity("EmptyMesh", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    ColliderComponent mesh{};
    mesh.shape = ColliderShapeKind::TriangleMesh;
    scene.setCollider(id, mesh);
    PhysicsManager physics;
    physics.ensureWorld(scene);
    PhysicsSceneHit hit{};
    expect_true("empty trimesh skipped",
                !physics.raycast(scene, Vec3(0.0f, 0.0f, 5.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, hit));
  }

  {
    // Scaled box collider updates both raycast bounds/hits and contact size after setTransform.
    SceneInstance scene;
    const EntityId box_id =
        scene.createEntity("ScaledBox", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    ColliderComponent box{};
    box.shape = ColliderShapeKind::Box;
    box.body_kind = ColliderBodyKind::Static;
    box.box_half_extents = Vec3(1.0f, 1.0f, 1.0f);
    scene.setCollider(box_id, box);

    const EntityId walker_id =
        scene.createEntity("ScaledWalker", Vec3(2.0f, 0.0f, 5.0f),
                           glm::identity<Quat>(), Vec3(1));
    CharacterControllerComponent cct{};
    scene.setCharacterController(walker_id, cct);

    auto physics = eastl::make_shared<PhysicsManager>();
    g_runtime_global_context.m_physics_manager = physics;
    PhysicsWorld* world = physics->ensureWorld(scene);
    expect_true("scaled box world", world != nullptr);

    PhysicsSceneHit hit{};
    expect_true("unscaled box misses x=2 ray",
                !physics->raycast(scene, Vec3(2.0f, 0.0f, 10.0f),
                                  Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                  kDefaultColliderMask, false, hit));
    expect_true("unscaled box hits center at z=1",
                physics->raycast(scene, Vec3(0.0f, 0.0f, 10.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, hit) &&
                    float_near(hit.distance, 9.0f, 0.1f));

    if (world != nullptr) {
      PhysicsTransform crate_pose{};
      crate_pose.position = physicsVecFromFloat(Vec3(2.0f, 0.0f, 2.6f));
      const RigidBodyHandle crate_before =
          world->createRigidBody(MotionType::Dynamic, crate_pose, Fixed::from_int(1));
      world->attachBoxCollider(
          crate_before, physicsVecFromFloat(Vec3(0.5f, 0.5f, 0.5f)));
      for (int i = 0; i < 18; ++i) {
        physics->tick(1.0f / 60.0f, true, false);
      }
      const float crate_before_z =
          floatFromFixed(world->getPose(crate_before).position.z);
      expect_true("dynamic box falls past z=2.5 before scale",
                  crate_before_z < 2.25f);
      world->destroyRigidBody(crate_before);
    }

    scene.setTransform(box_id, Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(3.0f, 3.0f, 2.0f));
    expect_true("scale change does not rebuild world",
                physics->worldFor(&scene) == world);
    expect_true("scaled box hits x=2 ray at z=2",
                physics->raycast(scene, Vec3(2.0f, 0.0f, 10.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, hit) &&
                    float_near(hit.distance, 8.0f, 0.1f));
    expect_true("scaled box hits center at z=2",
                physics->raycast(scene, Vec3(0.0f, 0.0f, 10.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, hit) &&
                    float_near(hit.distance, 8.0f, 0.1f));

    if (world != nullptr) {
      PhysicsTransform crate_pose{};
      crate_pose.position = physicsVecFromFloat(Vec3(2.0f, 0.0f, 2.6f));
      const RigidBodyHandle crate =
          world->createRigidBody(MotionType::Dynamic, crate_pose, Fixed::from_int(1));
      world->attachBoxCollider(
          crate, physicsVecFromFloat(Vec3(0.5f, 0.5f, 0.5f)));
      for (int i = 0; i < 18; ++i) {
        physics->tick(1.0f / 60.0f, true, false);
      }
      const float crate_z = floatFromFixed(world->getPose(crate).position.z);
      expect_true("dynamic box rests on scaled box top (z~2.5)",
                  crate_z > 2.42f && crate_z < 2.65f);
      world->destroyRigidBody(crate);
    }

    expect_true("walker drops onto scaled box",
                physics->moveAndSlide(scene, walker_id, Vec3(0.0f, 0.0f, -10.0f)));
    Vec3 walker_pos{};
    Quat walker_rot = glm::identity<Quat>();
    Vec3 walker_scale{1.0f};
    const CharacterControllerComponent* walker_after =
        scene.getCharacterController(walker_id);
    expect_true("walker lands on scaled box top (z~2.94)",
                scene.getTransform(walker_id, walker_pos, walker_rot, walker_scale) &&
                    float_near(walker_pos.z, 2.94f, 0.12f) &&
                    walker_after != nullptr && walker_after->on_floor);

    scene.setTransform(box_id, Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(0.5f, 0.5f, 0.5f));
    expect_true("shrink does not rebuild world",
                physics->worldFor(&scene) == world);
    expect_true("shrunk box misses x=2 ray",
                !physics->raycast(scene, Vec3(2.0f, 0.0f, 10.0f),
                                  Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                  kDefaultColliderMask, false, hit));
    expect_true("shrunk box hits center at z=0.5",
                physics->raycast(scene, Vec3(0.0f, 0.0f, 10.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, hit) &&
                    float_near(hit.distance, 9.5f, 0.1f));
    g_runtime_global_context.m_physics_manager.reset();
  }

  {
    // Scaled sphere, capsule, and triangle mesh colliders update dimensions after setTransform.
    SceneInstance scene;
    const EntityId sphere_id =
        scene.createEntity("ScaledSphere", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    ColliderComponent sphere{};
    sphere.shape = ColliderShapeKind::Sphere;
    sphere.sphere_radius = 0.5f;
    scene.setCollider(sphere_id, sphere);

    const EntityId capsule_id =
        scene.createEntity("ScaledCapsule", Vec3(20, 0, 0), glm::identity<Quat>(), Vec3(1));
    ColliderComponent capsule{};
    capsule.shape = ColliderShapeKind::Capsule;
    capsule.capsule_radius = 0.5f;
    capsule.capsule_height = 2.0f;
    scene.setCollider(capsule_id, capsule);

    const EntityId mesh_id =
        scene.createEntity("ScaledMesh", Vec3(40, 0, 0), glm::identity<Quat>(), Vec3(1));
    ColliderComponent mesh{};
    mesh.shape = ColliderShapeKind::TriangleMesh;
    ColliderTriangle tri{};
    tri.v0 = Vec3(-1.0f, -1.0f, 0.0f);
    tri.v1 = Vec3(1.0f, -1.0f, 0.0f);
    tri.v2 = Vec3(0.0f, 1.0f, 0.0f);
    mesh.triangles.push_back(tri);
    scene.setCollider(mesh_id, mesh);

    auto physics = eastl::make_shared<PhysicsManager>();
    g_runtime_global_context.m_physics_manager = physics;
    physics->ensureWorld(scene);

    PhysicsSceneHit hit{};
    expect_true("unscaled sphere misses x=1.5",
                !physics->raycast(scene, Vec3(1.5f, 0.0f, 10.0f),
                                  Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                  kDefaultColliderMask, false, hit));
    scene.setTransform(sphere_id, Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(4.0f, 4.0f, 4.0f));
    expect_true("scaled sphere hits x=1.5",
                physics->raycast(scene, Vec3(1.5f, 0.0f, 10.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, hit) &&
                    hit.entity_id == sphere_id);

    expect_true("unscaled capsule misses x=20.8",
                !physics->raycast(scene, Vec3(20.8f, 0.0f, 10.0f),
                                  Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                  kDefaultColliderMask, false, hit));
    scene.setTransform(capsule_id, Vec3(20.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(2.0f, 2.0f, 3.0f));
    expect_true("scaled capsule hits x=20.8",
                physics->raycast(scene, Vec3(20.8f, 0.0f, 10.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, hit) &&
                    hit.entity_id == capsule_id);

    expect_true("unscaled trimesh misses x=42",
                !physics->raycast(scene, Vec3(42.0f, -2.0f, 5.0f),
                                  Vec3(0.0f, 0.0f, -1.0f), 10.0f,
                                  kDefaultColliderMask, false, hit));
    scene.setTransform(mesh_id, Vec3(40.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(3.0f, 3.0f, 1.0f));
    expect_true("scaled trimesh hits x=42",
                physics->raycast(scene, Vec3(42.0f, -2.0f, 5.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 10.0f,
                                 kDefaultColliderMask, false, hit) &&
                    hit.entity_id == mesh_id);
    g_runtime_global_context.m_physics_manager.reset();
  }

  {
    // Moving or scaling a parent syncs Area and Static descendant colliders.
    SceneInstance scene;
    const EntityId parent_id =
        scene.createEntity("Parent", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    const EntityId mid_id = scene.createEntity(
        "Mid", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1), parent_id);
    const EntityId area_id = scene.createEntity(
        "AreaChild", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1), mid_id);
    ColliderComponent area{};
    area.shape = ColliderShapeKind::Box;
    area.body_kind = ColliderBodyKind::Area;
    area.box_half_extents = Vec3(1.0f, 1.0f, 1.0f);
    scene.setCollider(area_id, area);

    const EntityId static_child_id = scene.createEntity(
        "StaticChild", Vec3(0, 4, 0), glm::identity<Quat>(), Vec3(1), parent_id);
    ColliderComponent static_col{};
    static_col.shape = ColliderShapeKind::Box;
    static_col.body_kind = ColliderBodyKind::Static;
    static_col.box_half_extents = Vec3(1.0f, 1.0f, 1.0f);
    scene.setCollider(static_child_id, static_col);

    auto physics = eastl::make_shared<PhysicsManager>();
    g_runtime_global_context.m_physics_manager = physics;
    physics->ensureWorld(scene);

    PhysicsSceneHit hit{};
    expect_true("area hits at initial parent pose",
                physics->raycast(scene, Vec3(0.0f, 0.0f, 5.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, true, hit) &&
                    hit.hit && hit.is_area && hit.entity_id == area_id);

    scene.setTransform(parent_id, Vec3(12.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    physics->tick(1.0f / 60.0f, true, false);

    expect_true("area misses old location after parent move",
                !physics->raycast(scene, Vec3(0.0f, 0.0f, 5.0f),
                                  Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                  kDefaultColliderMask, true, hit));
    expect_true("area hits new location after parent move",
                physics->raycast(scene, Vec3(12.0f, 0.0f, 5.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, true, hit) &&
                    hit.hit && hit.is_area && hit.entity_id == area_id &&
                    float_near(hit.point.x, 12.0f, 0.1f));

    expect_true("static child misses old location after parent move",
                !physics->raycast(scene, Vec3(0.0f, 4.0f, 5.0f),
                                  Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                  kDefaultColliderMask, false, hit));
    expect_true("static child hits new location after parent move",
                physics->raycast(scene, Vec3(12.0f, 4.0f, 5.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, false, hit) &&
                    hit.hit && !hit.is_area && hit.entity_id == static_child_id);

    scene.setTransform(parent_id, Vec3(12.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(3.0f, 3.0f, 1.0f));
    expect_true("area scales with parent transform",
                physics->raycast(scene, Vec3(14.5f, 0.0f, 5.0f),
                                 Vec3(0.0f, 0.0f, -1.0f), 20.0f,
                                 kDefaultColliderMask, true, hit) &&
                    hit.hit && hit.is_area && hit.entity_id == area_id);
    g_runtime_global_context.m_physics_manager.reset();
  }

  ObjectDB::clear();
  g_runtime_global_context.m_logger_system.reset();
  if (g_failures != 0) {
    std::fprintf(stderr, "%d physics_host_test failure(s)\n", g_failures);
    return 1;
  }
  std::printf("physics_host_test: all passed\n");
  return 0;
}
