#include "runtime/function/scene/leash_apply.h"

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/coordinate_system.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/function/global/engine_host_mode.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/leash_debug.h"
#include "runtime/function/scene/leash_rig.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/terrain_speed.h"
#include "runtime/function/scene/walk_drive.h"
#include "runtime/platform/input/gameplay_input.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/asset_manager/asset_manager_gltf.h"
#include "runtime/resource/asset_registry/asset_registry.h"

#include <cgltf.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cstring>
#include <filesystem>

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

void decomposeEngineMatrix(const Mat4& local, Vec3& position, Quat& rotation, Vec3& scale) {
  position = Vec3(local[3]);
  Vec3 basis_x(local[0]);
  Vec3 basis_y(local[1]);
  Vec3 basis_z(local[2]);
  scale = Vec3(glm::length(basis_x), glm::length(basis_y), glm::length(basis_z));
  constexpr float k_epsilon = 1.0e-8f;
  if (scale.x > k_epsilon) {
    basis_x /= scale.x;
  }
  if (scale.y > k_epsilon) {
    basis_y /= scale.y;
  }
  if (scale.z > k_epsilon) {
    basis_z /= scale.z;
  }
  Mat3 rotation_matrix(basis_x, basis_y, basis_z);
  if (glm::determinant(rotation_matrix) < 0.0f) {
    scale.z = -scale.z;
    basis_z = -basis_z;
    rotation_matrix = Mat3(basis_x, basis_y, basis_z);
  }
  rotation = glm::normalize(glm::quat_cast(rotation_matrix));
}

struct PropLeashPivot {
  eastl::string name;
  Vec3 position{0.0f};
  Quat rotation{glm::identity<Quat>()};
  Vec3 scale{1.0f};
};

const eastl::vector<PropLeashPivot>& pivotsInGltf(const eastl::string& gltf_source) {
  struct CacheEntry {
    eastl::string source;
    eastl::vector<PropLeashPivot> pivots;
  };
  static eastl::vector<CacheEntry> cache;
  for (const CacheEntry& entry : cache) {
    if (entry.source == gltf_source) {
      return entry.pivots;
    }
  }

  CacheEntry created;
  created.source = gltf_source;
  AssetManager* assets = g_runtime_global_context.m_asset_manager.get();
  GltfImportDocument document{};
  if (assets != nullptr && assets->openGltfImportDocument(gltf_source, document)) {
    if (document.data != nullptr) {
      for (cgltf_size i = 0; i < document.data->nodes_count; ++i) {
        const cgltf_node* node = &document.data->nodes[i];
        if (node->name == nullptr ||
            !looksLikeLeashPivotName(eastl::string(node->name))) {
          continue;
        }
        cgltf_float raw[16];
        cgltf_node_transform_world(node, raw);
        Mat4 gltf_world(1.0f);
        std::memcpy(glm::value_ptr(gltf_world), raw, sizeof(raw));
        PropLeashPivot pivot;
        pivot.name = node->name;
        decomposeEngineMatrix(similarityGltfToEngine(gltf_world), pivot.position,
                              pivot.rotation, pivot.scale);
        created.pivots.push_back(eastl::move(pivot));
      }
    }
    assets->closeGltfImportDocument(document);
  }
  cache.push_back(eastl::move(created));
  return cache.back().pivots;
}

bool childHasName(const SceneInstance& scene, EntityId parent, const eastl::string& name) {
  bool found = false;
  scene.forEachChild(parent, [&](EntityId, const Entity& entity) {
    if (entity.getName() == name) {
      found = true;
    }
  });
  return found;
}

eastl::string meshSourceKey(const MeshRendererComponent& renderer) {
  if (renderer.mesh && !renderer.mesh->getVirtualPath().empty()) {
    return renderer.mesh->getVirtualPath();
  }
  return renderer.pending_mesh_key;
}

/// Library props keep HLP-leash_point inside the glTF. The flattened scene
/// stores one mesh entity, so the name scan never sees those nodes.
void spawnPropLeashPivots(SceneInstance& scene) {
  if (g_runtime_global_context.hostMode() != EngineHostMode::Player) {
    return;
  }
  AssetManager* assets = g_runtime_global_context.m_asset_manager.get();
  if (assets == nullptr) {
    return;
  }
  eastl::vector<EntityId> meshes;
  scene.forEachMeshRenderer([&](EntityId id, const MeshRendererComponent&) {
    meshes.push_back(id);
  });
  for (EntityId id : meshes) {
    const Entity* entity = scene.getEntity(id);
    const MeshRendererComponent* renderer = scene.getMeshRenderer(id);
    if (entity == nullptr || renderer == nullptr) {
      continue;
    }
    eastl::string key = meshSourceKey(*renderer);
    eastl::string gltf;
    if (!assets->resolveGltfSourcePath(key, gltf) &&
        g_runtime_global_context.m_asset_registry) {
      const eastl::string resolved =
          assets->resolveGuidPath(key, *g_runtime_global_context.m_asset_registry);
      if (!resolved.empty()) {
        assets->resolveGltfSourcePath(resolved, gltf);
      }
    }
    if (gltf.empty()) {
      continue;
    }
    const std::filesystem::path gltf_path(gltf.c_str());
    const eastl::string stem(gltf_path.stem().string().c_str());
    if (stem.size() < 3 || entity->getName().find(stem) == eastl::string::npos) {
      continue;
    }
    const eastl::vector<PropLeashPivot> pivots = pivotsInGltf(gltf);
    for (const PropLeashPivot& pivot : pivots) {
      if (childHasName(scene, id, pivot.name)) {
        continue;
      }
      scene.createEntity(pivot.name, pivot.position, pivot.rotation, pivot.scale, id);
    }
  }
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
    if (std::strcmp(tree->getCurrentStateName().c_str(), state) != 0) {
      tree->travel(state);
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
  const Vec3 before = Vec3(scene.getWorldMatrix(id)[3]);
  CharacterControllerComponent* controller = scene.getCharacterController(id);
  if (controller != nullptr) {
    if (PhysicsManager* physics = g_runtime_global_context.m_physics_manager.get()) {
      if (physics->moveAndSlide(scene, id, delta)) {
        const Vec3 after = Vec3(scene.getWorldMatrix(id)[3]);
        const float want = glm::length(Vec2(delta.x, delta.y));
        const float got = glm::length(Vec2(after.x - before.x, after.y - before.y));
        // A floor hit can eat a short step and leave the kid at speed 0.
        // A wall still blocks; do not tunnel through it.
        if (got >= want * 0.5f || controller->on_wall) {
          return;
        }
      }
    }
  }
  setWorldPosition(scene, id, before + delta);
}

void holdDogOnLeash(SceneInstance& scene, EntityId dog_id, LeashComponent& leash,
                    const Vec3& dog) {
  if (!isValid(dog_id) || leash.points.size() < 2 ||
      leash.path_length <= leash.max_length + 1.0e-3f) {
    return;
  }
  const float excess = leash.path_length - leash.max_length;
  const Vec3 anchor = leash.points[leash.points.size() - 2];
  Vec3 to(anchor.x - dog.x, anchor.y - dog.y, 0.0f);
  const float reach = glm::length(to);
  if (reach < 1.0e-5f) {
    return;
  }
  applyLeashDelta(scene, dog_id, (to / reach) * std::min(excess, reach));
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
  spawnPropLeashPivots(scene);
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
  // A hitch must not integrate a multi-second step. A 10 Hz frame is 0.1 s
  // and still has to travel the full meters per second, so it is split below.
  float remain = delta_time;
  if (remain > 0.1f) {
    remain = 0.1f;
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
  ChocomelMoveStep step{};
  while (remain > 1.0e-6f) {
    const float dt = remain > 0.05f ? 0.05f : remain;
    remain -= dt;
    step = stepChocomelMove(cct->move_plan, cct->move_heading, stick, drive.dog_cap, dt,
                            rates);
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
    applyLeashDelta(scene, dog_id, Vec3(step.moved.x, step.moved.y, 0.0f) * dt +
                                       Vec3(0.0f, 0.0f, vz * dt));
    scene.ensureWorldMatrices();
  }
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
    auto takeLineEnds = [&](int slot) {
      const Line3DComponent* line = scene.getLine3D(rope_id, slot);
      if (line == nullptr || line->points.size() < 2) {
        return;
      }
      handler = line->points.front();
      dog = line->points.back();
      line_ends = true;
    };
    // The script writes a straight preview before this tick. Once both
    // characters exist, their live positions are the rope. The preview is
    // one frame behind the walk and was keeping the kid from being pulled.
    if (!has_dog || !has_handler) {
      takeLineEnds(1);
      if (!line_ends) {
        takeLineEnds(0);
      }
      if (!line_ends && leash.ends_set) {
        handler = leash.end_a;
        dog = leash.end_b;
      } else if (!line_ends) {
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
      sanitizeLeashComponent(leash);
    }

    eastl::vector<LeashPivotSample> pivots;
    collectLeashPivots(scene, leash.pivot_group, pivots);
    const Vec3 dog_motion =
        leash.prev_initialized ? dog - leash.prev_dog : Vec3(0.0f);
    Vec3 command_motion = dog_motion;
    if (const CharacterControllerComponent* cct = scene.getCharacterController(dog_id)) {
      command_motion = Vec3(cct->velocity.x, cct->velocity.y, 0.0f) * delta_time;
    }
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
        leash, handler, dog, dog_motion, command_motion, delta_time,
        leashMoveFromDrive(drive));
    applyLeashDelta(scene, handler_id, forces.handler_delta);
    applyLeashDelta(scene, dog_id, forces.dog_delta);
    if (CharacterControllerComponent* kid = scene.getCharacterController(handler_id)) {
      const float inv_dt = 1.0f / std::max(delta_time, 1.0e-4f);
      kid->velocity.x = forces.handler_delta.x * inv_dt;
      kid->velocity.y = forces.handler_delta.y * inv_dt;
    }
    if (glm::length(forces.handler_delta) > 1e-6f ||
        glm::length(forces.dog_delta) > 1e-6f) {
      scene.ensureWorldMatrices();
      handler = Vec3(scene.getWorldMatrix(handler_id)[3]);
      dog = Vec3(scene.getWorldMatrix(dog_id)[3]);
      stepLeashWrap(leash, handler, dog, pivots);
      buildLeashVisual(leash);
    }
    for (int hold = 0; hold < 4 && leash.path_length > leash.max_length + 1.0e-3f;
         ++hold) {
      holdDogOnLeash(scene, dog_id, leash, dog);
      scene.ensureWorldMatrices();
      dog = Vec3(scene.getWorldMatrix(dog_id)[3]);
      stepLeashWrap(leash, handler, dog, pivots);
      buildLeashVisual(leash);
    }
    if (Line3DComponent* visual = scene.getLine3D(rope_id, 0)) {
      visual->points = leash.visual_points;
    }
    if (Line3DComponent* simulation = scene.getLine3D(rope_id, 1)) {
      simulation->points = leash.points;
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
