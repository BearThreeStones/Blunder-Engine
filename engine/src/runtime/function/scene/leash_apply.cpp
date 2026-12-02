#include "runtime/function/scene/leash_apply.h"

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/leash_debug.h"
#include "runtime/function/scene/leash_rig.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/terrain_speed.h"
#include "runtime/function/script/dotnet_host.h"
#include "runtime/platform/input/gameplay_input.h"

#include <glm/gtc/quaternion.hpp>

namespace Blunder {

namespace {

bool resolveLeashEnd(const SceneInstance& scene, EntityId entity_id,
                     const eastl::string& group, EntityId& out_id, Vec3& out_position) {
  if (isValid(entity_id) && scene.getEntity(entity_id) != nullptr &&
      scene.isActiveInHierarchy(entity_id)) {
    out_id = entity_id;
    out_position = Vec3(scene.getWorldMatrix(entity_id)[3]);
    return true;
  }
  if (group.empty()) {
    return false;
  }
  bool found = false;
  scene.forEachEntity([&](EntityId id, const Entity&) {
    if (found || !scene.isActiveInHierarchy(id) || !scene.isInGroup(id, group)) {
      return;
    }
    out_id = id;
    out_position = Vec3(scene.getWorldMatrix(id)[3]);
    found = true;
  });
  return found;
}

bool findActiveGroupMember(const SceneInstance& scene, const char* group,
                           EntityId& out_id) {
  bool found = false;
  scene.forEachEntity([&](EntityId id, const Entity&) {
    if (found || !scene.isActiveInHierarchy(id) || !scene.isInGroup(id, group)) {
      return;
    }
    out_id = id;
    found = true;
  });
  return found;
}

SceneInstance* g_leash_pivot_scene = nullptr;
size_t g_leash_pivot_n = 0;
eastl::string g_leash_pivot_first_name;
eastl::vector<EntityId> g_leash_pivot_ids;

eastl::string leashPivotFirstName(const SceneInstance& scene) {
  if (scene.getEntityCount() == 0) {
    return {};
  }
  const Entity* entity = scene.getEntity(scene.getEntityIdAtIndex(0));
  return entity != nullptr ? entity->getName() : eastl::string();
}

bool leashPivotsCachedFor(const SceneInstance& scene) {
  return g_leash_pivot_scene == &scene &&
         g_leash_pivot_n == scene.getEntityCount() &&
         g_leash_pivot_first_name == leashPivotFirstName(scene);
}

void collectLeashPivots(const SceneInstance& scene, const eastl::string& group,
                        eastl::vector<LeashPivotSample>& out_pivots) {
  out_pivots.clear();
  if (group.empty()) {
    return;
  }
  auto take = [&](EntityId id) {
    if (!scene.isActiveInHierarchy(id)) {
      return;
    }
    LeashPivotSample sample{};
    sample.id = id;
    sample.position = Vec3(scene.getWorldMatrix(id)[3]);
    out_pivots.push_back(sample);
  };
  if (group == "LeashPivots" && leashPivotsCachedFor(scene)) {
    for (EntityId id : g_leash_pivot_ids) {
      take(id);
    }
    return;
  }
  scene.forEachEntity([&](EntityId id, const Entity&) {
    if (!scene.isInGroup(id, group)) {
      return;
    }
    take(id);
  });
}

void setWorldPosition(SceneInstance& scene, EntityId id, const Vec3& world) {
  Vec3 position{0.0f};
  Vec3 scale{1.0f};
  Quat rotation{glm::identity<Quat>()};
  if (!scene.getTransform(id, position, rotation, scale)) {
    return;
  }
  const Entity* entity = scene.getEntity(id);
  const EntityId parent = entity != nullptr ? entity->getParentId() : k_invalid_entity_id;
  if (!isValid(parent)) {
    scene.setTransform(id, world, rotation, scale);
    return;
  }
  const Mat4 parent_world = scene.getWorldMatrix(parent);
  const Vec3 local = Vec3(glm::inverse(parent_world) * Vec4(world, 1.0f));
  scene.setTransform(id, local, rotation, scale);
}

bool looksLikeLeashPivotName(const eastl::string& name) {
  if (name.empty()) {
    return false;
  }
  if (name.find("leash_pivots") != eastl::string::npos ||
      name.find("TreePivot") != eastl::string::npos ||
      name.find("birch_tree") != eastl::string::npos) {
    return true;
  }
  return name.find("LI-boulder") != eastl::string::npos &&
         name.find("small") == eastl::string::npos;
}

void applyLeashDelta(SceneInstance& scene, EntityId id, const Vec3& delta) {
  if (glm::length(delta) <= 1e-6f) {
    return;
  }
  if (scene.getCharacterController(id) != nullptr) {
    if (PhysicsManager* physics = g_runtime_global_context.m_physics_manager.get()) {
      if (physics->moveAndSlide(scene, id, delta)) {
        return;
      }
    }
  }
  const Vec3 world = Vec3(scene.getWorldMatrix(id)[3]);
  setWorldPosition(scene, id, world + delta);
}

}  // namespace

TerrainKind probeTerrain(SceneInstance& scene, const Vec3& position) {
  PhysicsManager* physics = g_runtime_global_context.m_physics_manager.get();
  if (physics == nullptr) {
    return TerrainKind::None;
  }
  PhysicsSceneHit hit{};
  const Vec3 origin = position + Vec3(0.0f, 0.0f, kTerrainRayLift);
  if (!physics->raycast(scene, origin, Vec3(0.0f, 0.0f, -1.0f), kTerrainRayLength,
                        0xFFFFFFFFu, true, hit) ||
      !hit.hit || !hit.is_area) {
    return TerrainKind::None;
  }
  return terrainKindFromGroups(hit.groups);
}

void ensureSceneLeash(SceneInstance& scene) {
  bool any = false;
  scene.forEachLeash([&](EntityId, const LeashComponent&) { any = true; });
  if (any) {
    return;
  }

  EntityId dog_id = k_invalid_entity_id;
  EntityId handler_id = k_invalid_entity_id;
  if (!findActiveGroupMember(scene, "Chocomel", dog_id) ||
      !findActiveGroupMember(scene, "Pinda", handler_id)) {
    return;
  }
  (void)dog_id;
  (void)handler_id;

  EntityId rope = scene.findEntityByName("Leash");
  if (!isValid(rope)) {
    rope = scene.createEntity("Leash", Vec3(0.0f, 0.0f, 0.5f), glm::identity<Quat>(),
                              Vec3(1.0f));
  }
  if (!isValid(rope)) {
    return;
  }
  LeashComponent unique{};
  scene.setLeash(rope, unique);
}

void ensureLeashPivots(SceneInstance& scene) {
  if (leashPivotsCachedFor(scene)) {
    return;
  }
  g_leash_pivot_ids.clear();
  scene.forEachEntity([&](EntityId id, const Entity& entity) {
    if (!scene.isActiveInHierarchy(id)) {
      return;
    }
    if (!scene.isInGroup(id, "LeashPivots")) {
      if (!looksLikeLeashPivotName(entity.getName())) {
        return;
      }
      scene.addGroup(id, "LeashPivots");
    }
    g_leash_pivot_ids.push_back(id);
  });
  g_leash_pivot_scene = &scene;
  g_leash_pivot_n = scene.getEntityCount();
  g_leash_pivot_first_name = leashPivotFirstName(scene);
}

void tickChocomelWalk(SceneInstance& scene, float delta_time, bool apply) {
  if (!apply || delta_time <= 0.0f || g_runtime_global_context.isPlayPaused()) {
    return;
  }
  if (DotNetHost* dotnet = g_runtime_global_context.m_dotnet_host.get()) {
    if (dotnet->isRunning()) {
      return;
    }
  }
  float dt = delta_time;
  if (dt > 0.05f) {
    dt = 0.05f;
  }
  scene.ensureWorldMatrices();
  EntityId dog_id = k_invalid_entity_id;
  if (!findActiveGroupMember(scene, "Chocomel", dog_id)) {
    return;
  }
  CharacterControllerComponent* cct = scene.getCharacterController(dog_id);
  if (cct == nullptr) {
    return;
  }
  const Vec3 pos = Vec3(scene.getWorldMatrix(dog_id)[3]);
  const GameplayInputSnapshot snap = gameplayInputState().current();
  const TerrainKind terrain = probeTerrain(scene, pos);
  const Vec2 horiz = integrateChocomelHorizontal(
      Vec2(cct->velocity.x, cct->velocity.y),
      Vec2(snap.move_x * kChocomelSpeed, snap.move_y * kChocomelSpeed), terrain, dt);
  float vz = cct->velocity.z;
  if (cct->on_floor) {
    if (vz < 0.0f) {
      vz = 0.0f;
    }
  } else {
    vz -= 9.81f * dt;
  }
  cct->velocity = Vec3(horiz.x, horiz.y, vz);
  applyLeashDelta(scene, dog_id, cct->velocity * dt);
}

void tickLeashes(SceneInstance& scene, float delta_time, bool apply_forces) {
  scene.ensureWorldMatrices();
  ensureSceneLeash(scene);
  ensureLeashPivots(scene);
  scene.forEachLeash([&](EntityId, LeashComponent& leash) {
    if (!leash.enabled) {
      return;
    }
    sanitizeLeashComponent(leash);

    EntityId dog_id = k_invalid_entity_id;
    EntityId handler_id = k_invalid_entity_id;
    Vec3 dog{0.0f};
    Vec3 handler{0.0f};
    const bool has_dog =
        resolveLeashEnd(scene, leash.dog_entity, leash.dog_group, dog_id, dog);
    const bool has_handler = resolveLeashEnd(
        scene, leash.handler_entity, leash.handler_group, handler_id, handler);
    if (!has_dog || !has_handler) {
      return;
    }
    leash.dog_entity = dog_id;
    leash.handler_entity = handler_id;

    eastl::vector<LeashPivotSample> pivots;
    collectLeashPivots(scene, leash.pivot_group, pivots);
    const Vec3 dog_motion =
        leash.prev_initialized ? dog - leash.prev_dog : Vec3(0.0f);
    stepLeashWrap(leash, handler, dog, pivots);
    buildLeashVisual(leash);

    if (!apply_forces) {
      return;
    }

    const TerrainKind terrain = probeTerrain(scene, handler);
    const LeashForces forces =
        stepLeashForces(leash, handler, dog, dog_motion, delta_time, terrain);
    applyLeashDelta(scene, handler_id, forces.handler_delta);
    applyLeashDelta(scene, dog_id, forces.dog_delta);
    if (glm::length(forces.handler_delta) > 1e-6f ||
        glm::length(forces.dog_delta) > 1e-6f) {
      scene.ensureWorldMatrices();
      handler = Vec3(scene.getWorldMatrix(handler_id)[3]);
      dog = Vec3(scene.getWorldMatrix(dog_id)[3]);
      stepLeashWrap(leash, handler, dog, pivots);
      buildLeashVisual(leash);
    }
  });
}

void drawLeashRibbons(SceneInstance& scene) {
  scene.ensureWorldMatrices();
  ensureSceneLeash(scene);
  scene.forEachLeash([&](EntityId, LeashComponent& leash) {
    if (!leash.enabled) {
      return;
    }
    submitLeashRibbon(leash);
  });
}

}  // namespace Blunder
