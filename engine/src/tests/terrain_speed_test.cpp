#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/collider_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/scene/terrain_query.h"

#include <glm/gtc/quaternion.hpp>

#include <cstdio>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

}  // namespace

int main() {
  using namespace Blunder;

  eastl::vector<eastl::string> none;
  expect_true("empty groups are ground",
              terrainKindFromGroups(none) == TerrainKind::None);
  eastl::vector<eastl::string> snow;
  snow.push_back("Prop");
  snow.push_back("TerrainSnow");
  expect_true("snow group", terrainKindFromGroups(snow) == TerrainKind::Snow);
  eastl::vector<eastl::string> ice;
  ice.push_back("TerrainIce");
  expect_true("ice group", terrainKindFromGroups(ice) == TerrainKind::Ice);
  eastl::vector<eastl::string> both;
  both.push_back("TerrainSnow");
  both.push_back("TerrainIce");
  expect_true("ice before snow", terrainKindFromGroups(both) == TerrainKind::Ice);
  expect_true("name ice", terrainKindFromGroupName("TerrainIce") == TerrainKind::Ice);
  expect_true("name snow", terrainKindFromGroupName("TerrainSnow") == TerrainKind::Snow);
  expect_true("name other", terrainKindFromGroupName("Prop") == TerrainKind::None);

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
  ColliderComponent ice_collider{};
  ice_collider.shape = ColliderShapeKind::Box;
  ice_collider.body_kind = ColliderBodyKind::Area;
  ice_collider.box_half_extents = Vec3(2.0f, 2.0f, 0.5f);
  scene.setCollider(ice_id, ice_collider);
  scene.addGroup(ice_id, "TerrainIce");
  expect_true("fallback ray still finds an area off layer 5",
              probeTerrain(scene, Vec3(0.0f, 0.0f, 0.5f)) == TerrainKind::Ice);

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

  if (g_failures != 0) {
    std::fprintf(stderr, "%d terrain_speed_test failure(s)\n", g_failures);
    return 1;
  }
  std::printf("terrain_speed_test: all passed\n");
  return 0;
}
