#include "runtime/function/scene/leash_apply.h"

#include "runtime/function/scene/leash_debug.h"
#include "runtime/function/scene/leash_rig.h"
#include "runtime/function/scene/scene_instance.h"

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

}  // namespace

void tickLeashes(SceneInstance& scene, float delta_time, bool apply_forces) {
  scene.ensureWorldMatrices();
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

    const LeashForces forces =
        stepLeashForces(leash, handler, dog, dog_motion, delta_time);
    if (glm::length(forces.handler_delta) > 1e-6f) {
      setWorldPosition(scene, handler_id, handler + forces.handler_delta);
    }
    if (glm::length(forces.dog_delta) > 1e-6f) {
      setWorldPosition(scene, dog_id, dog + forces.dog_delta);
    }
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
  scene.forEachLeash([&](EntityId, LeashComponent& leash) {
    if (!leash.enabled) {
      return;
    }
    submitLeashRibbon(leash);
  });
}

}  // namespace Blunder
