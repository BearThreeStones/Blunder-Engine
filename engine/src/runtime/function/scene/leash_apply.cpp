#include "runtime/function/scene/leash_apply.h"

#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/leash_debug.h"
#include "runtime/function/scene/leash_rig.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/terrain_speed.h"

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

void collectLeashPivots(const SceneInstance& scene, const eastl::string& group,
                        eastl::vector<LeashPivotSample>& out_pivots) {
  out_pivots.clear();
  if (group.empty()) {
    return;
  }
  scene.forEachEntity([&](EntityId id, const Entity&) {
    if (!scene.isActiveInHierarchy(id) || !scene.isInGroup(id, group)) {
      return;
    }
    LeashPivotSample sample{};
    sample.id = id;
    sample.position = Vec3(scene.getWorldMatrix(id)[3]);
    out_pivots.push_back(sample);
  });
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

void tickLeashes(SceneInstance& scene, float delta_time, bool apply_forces) {
  scene.ensureWorldMatrices();
  ensureSceneLeash(scene);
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
