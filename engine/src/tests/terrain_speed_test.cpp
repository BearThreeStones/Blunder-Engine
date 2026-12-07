#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/physics/physics_types.h"
#include "runtime/function/scene/collider_component.h"
#include "runtime/function/scene/leash_apply.h"
#include "runtime/function/scene/leash_component.h"
#include "runtime/function/scene/leash_rig.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/scene/terrain_speed.h"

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

void expect_near(const char* label, float actual, float expected, float eps = 1e-3f) {
  if (std::fabs(actual - expected) > eps) {
    std::fprintf(stderr, "FAIL %s (got %f want %f)\n", label, actual, expected);
    ++g_failures;
  }
}

Blunder::ChocomelMoveRates groundRates() {
  Blunder::ChocomelMoveRates rates{};
  rates.accel = 4.8f;
  rates.turn_angle = 1.2f;
  rates.turn_full = 0.75f;
  rates.walk_match = 0.85f;
  rates.run_factor = 3.85f / 5.5f;
  rates.trot_factor = 0.25f;
  rates.move_gate = 0.2f;
  rates.plain = true;
  return rates;
}

Blunder::LeashMove ropeMove(float kid_walk, float pull_cap) {
  Blunder::LeashMove move{};
  move.kid_walk = kid_walk;
  move.pull_start = 4.4f;
  move.pull_full = 5.5f;
  move.pull_cap = pull_cap;
  move.spring_power = 0.2f;
  move.yank_fall = 5.5f;
  move.catch_up_distance = 2.5f;
  move.catch_up_ramp = 0.5f;
  return move;
}

}  // namespace

int main() {
  using namespace Blunder;

  {
    eastl::vector<eastl::string> none;
    expect_true("empty groups are ground",
                terrainKindFromGroups(none) == TerrainKind::None);
    eastl::vector<eastl::string> snow;
    snow.push_back("Chocomel");
    snow.push_back("TerrainSnow");
    expect_true("snow group", terrainKindFromGroups(snow) == TerrainKind::Snow);
    eastl::vector<eastl::string> ice;
    ice.push_back("TerrainIce");
    expect_true("ice group", terrainKindFromGroups(ice) == TerrainKind::Ice);
    eastl::vector<eastl::string> both;
    both.push_back("TerrainSnow");
    both.push_back("TerrainIce");
    expect_true("ice before snow", terrainKindFromGroups(both) == TerrainKind::Ice);
    expect_true("name ice",
                terrainKindFromGroupName("TerrainIce") == TerrainKind::Ice);
    expect_true("name snow",
                terrainKindFromGroupName("TerrainSnow") == TerrainKind::Snow);
  }

  {
    const float speed = 5.5f;
    const Vec2 still(0.0f, 0.0f);
    const Vec2 target(speed, 0.0f);
    const float dt = 1.0f / 60.0f;
    const Vec2 ground = integrateChocomelHorizontal(still, target, 4.8f, false, dt);
    const Vec2 snow = integrateChocomelHorizontal(still, target, 4.8f, false, dt);
    const Vec2 ice = integrateChocomelHorizontal(still, target, 1.0f, true, dt);
    expect_near("ground accel 4.8", ground.x, speed * 4.8f * dt);
    expect_near("snow same as ground", snow.x, ground.x);
    expect_near("ice accel 1.0", ice.x, speed * 1.0f * dt);
    expect_true("ice slower than ground", ice.x < ground.x - 0.05f);
  }

  {
    const float speed = 5.5f;
    const ChocomelMoveRates rates = groundRates();
    expect_near("straight turn scale", chocomelTurnScale(0.0f, 1.2f, 0.75f), 1.0f);
    expect_near("full turn scale", chocomelTurnScale(1.2f, 1.2f, 0.75f), 0.75f);
    expect_near("past full turn stays 0.75", chocomelTurnScale(3.0f, 1.2f, 0.75f), 0.75f);
    const ChocomelMoveStep straight = stepChocomelMove(
        Vec2(speed, 0.0f), Vec2(1.0f, 0.0f), Vec2(1.0f, 0.0f), speed, 1.0f / 60.0f, rates);
    expect_near("straight holds the script cap", straight.speed, speed, 0.02f);
    const ChocomelMoveStep turned = stepChocomelMove(
        Vec2(speed, 0.0f), Vec2(1.0f, 0.0f), Vec2(-1.0f, 0.0f), speed, 1.0f / 60.0f, rates);
    expect_near("full turn shows 0.75 of the cap", turned.speed, speed * 0.75f, 0.05f);
    expect_near("walk clip at 0.85 is scale 1",
                chocomelWalkTimeScale(0.85f, 0.0f, true, 0.85f), 1.0f);
    expect_near("run gait at 3.85",
                chocomelGaitBlend(3.85f, speed, rates.run_factor, rates.trot_factor), 1.0f);
    expect_near("just under 3.85 is trot",
                chocomelGaitBlend(3.84f, speed, rates.run_factor, rates.trot_factor), 0.5f);
    ChocomelMoveRates pulling = rates;
    pulling.plain = false;
    pulling.pose = 1;
    const ChocomelMoveStep pull_step = stepChocomelMove(
        Vec2(3.0f, 0.0f), Vec2(1.0f, 0.0f), Vec2(1.0f, 0.0f), 3.0f, 1.0f / 60.0f, pulling);
    expect_near("script pull cap is honored", pull_step.speed, 3.0f, 0.05f);
    expect_true("pull pose is the script's", pull_step.pose == 1);
  }

  {
    LeashComponent leash{};
    leash.max_length = 6.0f;
    leash.stamina = kLeashStaminaMax;
    const Vec3 handler(0.0f, 0.0f, 0.0f);
    const Vec3 dog(5.0f, 0.0f, 0.0f);
    eastl::vector<LeashPivotSample> none;
    stepLeashWrap(leash, handler, dog, none);
    const LeashForces ground =
        stepLeashForces(leash, handler, dog, Vec3(0.0f), 0.25f, ropeMove(3.0f, 4.0f));
    const LeashForces snow =
        stepLeashForces(leash, handler, dog, Vec3(0.0f), 0.25f, ropeMove(2.0f, 1.5f));
    const LeashForces ice =
        stepLeashForces(leash, handler, dog, Vec3(0.0f), 0.25f, ropeMove(0.0f, 8.0f));
    expect_true("ground kid walks", ground.handler_delta.x > 0.2f);
    expect_true("snow kid slower", snow.handler_delta.x > 0.1f &&
                                       snow.handler_delta.x < ground.handler_delta.x);
    expect_true("ice kid does not self-walk",
                std::fabs(ice.handler_delta.x) < 1e-4f);
  }

  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
  ObjectDB::clear();
  ClassDB::initialize();
  auto scenes = eastl::make_shared<SceneSystem>();
  g_runtime_global_context.m_scene_system = scenes;
  g_runtime_global_context.m_physics_manager = eastl::make_shared<PhysicsManager>();
  SceneInstance scene;
  scenes->setActiveInstance(&scene);

  const EntityId ice_id =
      scene.createEntity("PondIce", Vec3(0.0f, 0.0f, 0.8f), glm::identity<Quat>(),
                         Vec3(1.0f));
  ColliderComponent ice{};
  ice.shape = ColliderShapeKind::Box;
  ice.body_kind = ColliderBodyKind::Area;
  ice.box_half_extents = Vec3(2.0f, 2.0f, 0.5f);
  scene.setCollider(ice_id, ice);
  scene.addGroup(ice_id, "TerrainIce");

  const EntityId snow_id =
      scene.createEntity("ClearingSnow", Vec3(8.0f, 0.0f, 0.8f), glm::identity<Quat>(),
                         Vec3(1.0f));
  ColliderComponent snow{};
  snow.shape = ColliderShapeKind::Box;
  snow.body_kind = ColliderBodyKind::Area;
  snow.box_half_extents = Vec3(2.0f, 2.0f, 0.5f);
  scene.setCollider(snow_id, snow);
  scene.addGroup(snow_id, "TerrainSnow");

  PhysicsManager* physics = g_runtime_global_context.m_physics_manager.get();
  expect_true("physics", physics != nullptr);
  PhysicsSceneHit ice_hit{};
  const bool ice_ray = physics->raycast(
      scene, Vec3(0.0f, 0.0f, 0.8f + kTerrainRayLift), Vec3(0.0f, 0.0f, -1.0f),
      kTerrainRayLength, 0xFFFFFFFFu, true, ice_hit);
  expect_true("ice ray hits area", ice_ray && ice_hit.hit && ice_hit.is_area);
  expect_true("ice ray groups",
              terrainKindFromGroups(ice_hit.groups) == TerrainKind::Ice);

  PhysicsSceneHit snow_hit{};
  const bool snow_ray = physics->raycast(
      scene, Vec3(8.0f, 0.0f, 0.8f + kTerrainRayLift), Vec3(0.0f, 0.0f, -1.0f),
      kTerrainRayLength, 0xFFFFFFFFu, true, snow_hit);
  expect_true("snow ray hits area", snow_ray && snow_hit.hit && snow_hit.is_area);
  expect_true("snow ray groups",
              terrainKindFromGroups(snow_hit.groups) == TerrainKind::Snow);

  PhysicsSceneHit ice_cast{};
  const bool ice_shape = physics->shapecast(
      scene, PhysicsSweepShape::Sphere, Vec3(0.0f, 0.0f, 0.8f + kTerrainRayLift),
      glm::identity<Quat>(), Vec3(0.0f), 0.15f, 0.0f, 0.0f, Vec3(0.0f, 0.0f, -1.0f),
      kTerrainRayLength, 0xFFFFFFFFu, true, ice_cast);
  expect_true("ice shapecast hits area", ice_shape && ice_cast.hit && ice_cast.is_area);
  expect_true("ice shapecast groups",
              terrainKindFromGroups(ice_cast.groups) == TerrainKind::Ice);

  // Layer 16 (Godot Layer 5) terrain areas bypass solid layer-1 geometry above them,
  // and Ice above Snow wins in overlapping regions.
  const EntityId cover_body =
      scene.createEntity("CanopySolid", Vec3(20.0f, 0.0f, 2.0f), glm::identity<Quat>(),
                         Vec3(1.0f));
  ColliderComponent canopy{};
  canopy.shape = ColliderShapeKind::Box;
  canopy.body_kind = ColliderBodyKind::Static;
  canopy.layer = 1u;
  canopy.box_half_extents = Vec3(3.0f, 3.0f, 0.2f);
  scene.setCollider(cover_body, canopy);

  const EntityId layered_snow =
      scene.createEntity("LayeredSnow", Vec3(20.0f, 0.0f, 0.8f), glm::identity<Quat>(),
                         Vec3(1.0f));
  ColliderComponent l_snow{};
  l_snow.shape = ColliderShapeKind::Box;
  l_snow.body_kind = ColliderBodyKind::Area;
  l_snow.layer = kTerrainAreaLayerMask;
  l_snow.box_half_extents = Vec3(3.0f, 3.0f, 0.5f);
  scene.setCollider(layered_snow, l_snow);
  scene.addGroup(layered_snow, "TerrainSnow");

  const EntityId layered_ice =
      scene.createEntity("LayeredIce", Vec3(22.0f, 0.0f, 0.85f), glm::identity<Quat>(),
                         Vec3(1.0f));
  ColliderComponent l_ice{};
  l_ice.shape = ColliderShapeKind::Box;
  l_ice.body_kind = ColliderBodyKind::Area;
  l_ice.layer = kTerrainAreaLayerMask;
  l_ice.box_half_extents = Vec3(2.0f, 2.0f, 0.5f);
  scene.setCollider(layered_ice, l_ice);
  scene.addGroup(layered_ice, "TerrainIce");

  expect_true("layer-16 snow bypasses solid cover",
              probeTerrain(scene, Vec3(18.5f, 0.0f, 0.5f)) == TerrainKind::Snow);
  expect_true("overlapping ice wins over snow",
              probeTerrain(scene, Vec3(21.5f, 0.0f, 0.5f)) == TerrainKind::Ice);
  expect_true("outside areas is ground",
              probeTerrain(scene, Vec3(40.0f, 0.0f, 0.5f)) == TerrainKind::None);

  scenes->setActiveInstance(nullptr);
  g_runtime_global_context.m_physics_manager.reset();
  g_runtime_global_context.m_scene_system.reset();
  ClassDB::shutdown();
  ObjectDB::clear();
  g_runtime_global_context.m_logger_system.reset();

  const int exit_code = g_failures != 0 ? 1 : 0;
  if (g_failures != 0) {
    std::fprintf(stderr, "%d terrain_speed_test failure(s)\n", g_failures);
  } else {
    std::printf("terrain_speed_test: all passed\n");
  }
  return exit_code;
}
