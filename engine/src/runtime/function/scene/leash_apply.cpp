#include "runtime/function/scene/leash_apply.h"

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/leash_debug.h"
#include "runtime/function/scene/leash_rig.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/terrain_speed.h"
#include "runtime/function/scene/walk_drive.h"
#include "runtime/platform/input/gameplay_input.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cstring>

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
  return name.find("HLP-leash_point") != eastl::string::npos;
}

WalkDrive g_walk_drive{};

LeashMove leashMoveFromDrive(const WalkDrive& drive) {
  LeashMove move{};
  move.kid_walk = drive.kid_walk;
  move.pull_start = drive.pull_start;
  move.pull_full = drive.pull_full;
  move.pull_cap = drive.kid_pull_cap;
  move.spring_power = drive.spring_power;
  move.slide_cap = drive.slide_cap;
  move.pull_back_past = drive.pull_back_past;
  move.yank_fall = drive.yank_fall;
  move.catch_up_distance = drive.catch_up_distance;
  move.catch_up_ramp = drive.catch_up_ramp;
  move.external_stamina = drive.use_stamina != 0;
  return move;
}

void applyDogGait(SceneInstance& scene, EntityId dog_id, const ChocomelMoveStep& step) {
  auto present = [&](Object* object) {
    if (object == nullptr || object->getAnimationTree() == nullptr) {
      return false;
    }
    if (AnimationPlayer* player = object->getAnimationPlayer()) {
      player->setTimeScale(step.walk_scale);
    }
    AnimationTree* tree = object->getAnimationTree();
    tree->setBlendSpaceScalar("movement_speed", step.gait);
    const eastl::string current = tree->getCurrentStateName();
    const bool is_locomotion_state =
        current.empty() || current == "Idle" || current == "Moving" ||
        current == "Pulling" || current == "Pushing Pinda" ||
        current == "Locomotion";
    if (step.speed < step.move_gate && !is_locomotion_state) {
      // Preserve explicit non-locomotion states (Digging, Sleeping, Wake Up,
      // Petting Loops, Licking Pinda, Snuggle, sitting states) while stopped.
      return true;
    }
    const char* state = "Idle";
    if (step.speed >= step.move_gate) {
      if (step.pose == 2) {
        state = "Pushing Pinda";
      } else if (step.pose == 1) {
        state = "Pulling";
      } else {
        state = "Moving";
      }
    }
    if (std::strcmp(current.c_str(), state) != 0) {
      if (!tree->travel(state) &&
          (std::strcmp(state, "Pulling") == 0 ||
           std::strcmp(state, "Pushing Pinda") == 0)) {
        tree->travel("Moving");
      }
    }
    return true;
  };

  if (present(scene.ensureBoundObject(dog_id))) {
    return;
  }
  bool applied = false;
  scene.forEachChild(dog_id, [&](EntityId child, const Entity&) {
    if (applied) {
      return;
    }
    applied = present(scene.ensureBoundObject(child));
  });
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
  const Vec3 down(0.0f, 0.0f, -1.0f);
  // Prefer Godot Layer 5 (mask 16) terrain areas so solid geometry never occludes them.
  if (physics->raycast(scene, origin, down, kTerrainRayLength, kTerrainAreaLayerMask,
                       true, hit) &&
      hit.hit && hit.is_area) {
    return terrainKindFromGroups(hit.groups);
  }
  if (!physics->raycast(scene, origin, down, kTerrainRayLength, 0xFFFFFFFFu, true, hit) ||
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

WalkDrive currentWalkDrive() { return g_walk_drive; }

void setWalkDrive(const WalkDrive& drive) { g_walk_drive = drive; }

void clearWalkDrive() { g_walk_drive = WalkDrive{}; }

void tickChocomelWalk(SceneInstance& scene, float delta_time, bool apply) {
  const WalkDrive drive = currentWalkDrive();
  if (!apply || !drive.active || delta_time <= 0.0f ||
      g_runtime_global_context.isPlayPaused()) {
    return;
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
  const GameplayInputSnapshot snap = gameplayInputState().current();
  Vec2 stick(snap.move_x, snap.move_y);
  if (drive.use_stick != 0) {
    stick = Vec2(drive.stick_x, drive.stick_y);
  }
  ChocomelMoveRates rates{};
  rates.accel = drive.accel;
  rates.turn_angle = drive.turn_angle;
  rates.turn_full = drive.turn_full;
  rates.walk_match = drive.walk_match;
  rates.run_factor = drive.run_factor;
  rates.move_gate = drive.move_gate > 0.0f ? drive.move_gate : 0.2f;
  rates.plain = drive.pose == 0;
  rates.ice = drive.ice != 0;
  rates.pose = drive.pose;
  const ChocomelMoveStep step = stepChocomelMove(
      cct->move_plan, cct->move_heading, stick, drive.dog_cap, dt, rates);
  cct->move_plan = step.plan;
  cct->move_heading = step.heading;
  float vz = cct->velocity.z;
  if (cct->on_floor) {
    if (vz < 0.0f) {
      vz = 0.0f;
    }
  } else {
    vz -= 9.81f * dt;
  }
  cct->velocity = Vec3(step.moved.x, step.moved.y, vz);
  applyLeashDelta(scene, dog_id, cct->velocity * dt);
  applyDogGait(scene, dog_id, step);
}

void tickLeashes(SceneInstance& scene, float delta_time, bool apply_forces) {
  scene.ensureWorldMatrices();
  ensureSceneLeash(scene);
  ensureLeashPivots(scene);
  scene.forEachLeash([&](EntityId rope_id, LeashComponent& leash) {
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
    bool line_ends = false;
    if (!has_dog || !has_handler) {
      auto takeLineEnds = [&](int slot) {
        const Line3DComponent* line = scene.getLine3D(rope_id, slot);
        if (line == nullptr || line->points.size() < 2) {
          return;
        }
        handler = line->points.front();
        dog = line->points.back();
        line_ends = true;
      };
      takeLineEnds(1);
      if (!line_ends) {
        takeLineEnds(0);
      }
    }
    if (!line_ends && (!has_dog || !has_handler)) {
      if (leash.ends_set) {
        handler = leash.end_a;
        dog = leash.end_b;
      } else {
        return;
      }
    }
    if (has_dog) {
      leash.dog_entity = dog_id;
    }
    if (has_handler) {
      leash.handler_entity = handler_id;
    }

    const WalkDrive drive = currentWalkDrive();
    if (drive.active) {
      if (drive.leash_max > 0.0f) {
        leash.max_length = drive.leash_max;
      }
      if (drive.sag_gone > 0.0f) {
        leash.sag_gone = drive.sag_gone;
      }
      if (drive.use_stamina != 0) {
        leash.stamina = std::clamp(drive.stamina, 0.0f, kLeashStaminaMax);
        leash.fallen = drive.fallen != 0;
      }
      sanitizeLeashComponent(leash);
    }

    eastl::vector<LeashPivotSample> pivots;
    collectLeashPivots(scene, leash.pivot_group, pivots);
    const Vec3 dog_motion =
        leash.prev_initialized ? dog - leash.prev_dog : Vec3(0.0f);
    stepLeashWrap(leash, handler, dog, pivots);
    buildLeashVisual(leash);
    if (Line3DComponent* visual = scene.getLine3D(rope_id, 0)) {
      visual->points = leash.visual_points;
    }
    if (Line3DComponent* simulation = scene.getLine3D(rope_id, 1)) {
      simulation->points = leash.points;
    }

    if (!apply_forces || !drive.active || !has_dog || !has_handler) {
      return;
    }

    const LeashForces forces = stepLeashForces(
        leash, handler, dog, dog_motion, delta_time, leashMoveFromDrive(drive));
    applyLeashDelta(scene, handler_id, forces.handler_delta);
    applyLeashDelta(scene, dog_id, forces.dog_delta);
    if (glm::length(forces.handler_delta) > 1e-6f ||
        glm::length(forces.dog_delta) > 1e-6f) {
      scene.ensureWorldMatrices();
      handler = Vec3(scene.getWorldMatrix(handler_id)[3]);
      dog = Vec3(scene.getWorldMatrix(dog_id)[3]);
      stepLeashWrap(leash, handler, dog, pivots);
      buildLeashVisual(leash);
      if (Line3DComponent* visual = scene.getLine3D(rope_id, 0)) {
        visual->points = leash.visual_points;
      }
      if (Line3DComponent* simulation = scene.getLine3D(rope_id, 1)) {
        simulation->points = leash.points;
      }
    }
  });
}

void drawLine3Ds(SceneInstance& scene) {
  scene.forEachLine3D([&](EntityId, int, Line3DComponent& line) {
    if (!line.visible || line.points.size() < 2) {
      return;
    }
    const float width_px = std::max(line.width * 100.0f, 1.0f);
    for (size_t i = 0; i + 1 < line.points.size(); ++i) {
      DebugDraw::line(line.points[i], line.points[i + 1], line.color, 0.0f, width_px);
    }
    DebugDraw::markGameplayOverlay();
  });
}

void drawLeashRibbons(SceneInstance& scene) {
  scene.ensureWorldMatrices();
  ensureSceneLeash(scene);
  scene.forEachLeash([&](EntityId id, LeashComponent& leash) {
    if (!leash.enabled || scene.getLine3D(id, 0) != nullptr) {
      return;
    }
    if (leash.visual_points.size() >= 2) {
      submitLeashRibbon(leash);
      return;
    }
    LeashComponent saved = leash;
    Vec3 hand(0.0f);
    Vec3 collar(0.0f);
    leashSavedVisualLocal(hand, collar);
    const Mat4 world = scene.getWorldMatrix(id);
    saved.visual_points.clear();
    saved.visual_points.push_back(Vec3(world * Vec4(hand, 1.0f)));
    saved.visual_points.push_back(Vec3(world * Vec4(collar, 1.0f)));
    submitLeashRibbon(saved);
  });
  drawLine3Ds(scene);
}

}  // namespace Blunder
