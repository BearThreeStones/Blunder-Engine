#include "runtime/function/editor/inspector_add_ops.h"

#include <cstddef>

#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/function/editor/inspector_animation_player_ops.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/skeleton_from_gltf.h"

namespace Blunder {
namespace {

bool sceneHasMainCamera(const SceneInstance& scene) {
  bool found = false;
  scene.forEachCamera([&](EntityId, const CameraComponent& camera) {
    if (camera.is_main) {
      found = true;
    }
  });
  return found;
}

void clearOtherMainCameras(SceneInstance& scene, EntityId keep_id) {
  scene.forEachCamera([&](EntityId entity_id, const CameraComponent& camera) {
    if (entity_id == keep_id || !camera.is_main) {
      return;
    }
    CameraComponent updated = camera;
    updated.is_main = false;
    scene.setCamera(entity_id, eastl::move(updated));
  });
}

void ensureSkeletonHydrated(AssetManager* asset_manager, SceneInstance& scene,
                            EntityId entity_id, Object* object,
                            InspectorUniqueAddResult& result) {
  if (object == nullptr || object->hasSkeleton()) {
    return;
  }
  Skeleton* skeleton = object->ensureSkeleton();
  result.created_skeleton = true;
  if (skeleton != nullptr) {
    hydrateSkeletonFromEntityMesh(asset_manager, scene, entity_id, *skeleton);
  }
}

}  // namespace

bool parseInspectorUniqueKind(const eastl::string& name,
                              InspectorUniqueKind& out_kind) {
  if (name == "Camera") {
    out_kind = InspectorUniqueKind::Camera;
    return true;
  }
  if (name == "CameraFollow") {
    out_kind = InspectorUniqueKind::CameraFollow;
    return true;
  }
  if (name == "Tether" || name == "Leash") {
    out_kind = InspectorUniqueKind::Tether;
    return true;
  }
  if (name == "Light") {
    out_kind = InspectorUniqueKind::Light;
    return true;
  }
  if (name == "Fog") {
    out_kind = InspectorUniqueKind::Fog;
    return true;
  }
  if (name == "Environment") {
    out_kind = InspectorUniqueKind::Environment;
    return true;
  }
  if (name == "Collider") {
    out_kind = InspectorUniqueKind::Collider;
    return true;
  }
  if (name == "CharacterController") {
    out_kind = InspectorUniqueKind::CharacterController;
    return true;
  }
  if (name == "Skeleton") {
    out_kind = InspectorUniqueKind::Skeleton;
    return true;
  }
  if (name == "AnimationPlayer") {
    out_kind = InspectorUniqueKind::AnimationPlayer;
    return true;
  }
  if (name == "AnimationTree") {
    out_kind = InspectorUniqueKind::AnimationTree;
    return true;
  }
  return false;
}

bool isSkeletonRemoveBlocked(const Object* object) {
  if (object == nullptr) {
    return false;
  }
  return object->hasAnimationPlayer() || object->hasAnimationTree() ||
         object->getSkeletonModifierCount() > 0;
}

InspectorUniqueAddResult applyInspectorUniqueAdd(
    AssetManager* asset_manager, SceneInstance& scene, EntityId entity_id,
    InspectorUniqueKind kind) {
  InspectorUniqueAddResult result{};
  if (!isValid(entity_id) || scene.getEntity(entity_id) == nullptr) {
    return result;
  }

  if (kind == InspectorUniqueKind::Camera) {
    if (scene.getCamera(entity_id) != nullptr) {
      result.already_present = true;
      return result;
    }
    CameraComponent camera;
    camera.is_main = !sceneHasMainCamera(scene);
    if (camera.is_main) {
      clearOtherMainCameras(scene, entity_id);
    }
    scene.setCamera(entity_id, camera);
    result.created_camera = true;
    return result;
  }

  if (kind == InspectorUniqueKind::Light) {
    if (scene.getLight(entity_id) != nullptr) {
      result.already_present = true;
      return result;
    }
    scene.setLight(entity_id, LightComponent{});
    result.created_light = true;
    return result;
  }

  if (kind == InspectorUniqueKind::Fog) {
    if (scene.getFog(entity_id) != nullptr) {
      result.already_present = true;
      return result;
    }
    scene.setFog(entity_id, FogComponent{});
    result.created_fog = true;
    return result;
  }

  if (kind == InspectorUniqueKind::Environment) {
    if (scene.getEnvironment(entity_id) != nullptr) {
      result.already_present = true;
      return result;
    }
    scene.setEnvironment(entity_id, EnvironmentComponent{});
    result.created_environment = true;
    return result;
  }

  if (kind == InspectorUniqueKind::CameraFollow) {
    if (scene.getCameraFollow(entity_id) != nullptr) {
      result.already_present = true;
      return result;
    }
    scene.setCameraFollow(entity_id, CameraFollowComponent{});
    result.created_camera_follow = true;
    return result;
  }

  if (kind == InspectorUniqueKind::Tether) {
    if (scene.getTether(entity_id) != nullptr) {
      result.already_present = true;
      return result;
    }
    scene.setTether(entity_id, TetherComponent{});
    result.created_tether = true;
    return result;
  }

  if (kind == InspectorUniqueKind::Collider) {
    if (scene.getCollider(entity_id) != nullptr) {
      result.already_present = true;
      return result;
    }
    scene.setCollider(entity_id, ColliderComponent{});
    result.created_collider = true;
    return result;
  }

  if (kind == InspectorUniqueKind::CharacterController) {
    if (scene.getCharacterController(entity_id) != nullptr) {
      result.already_present = true;
      return result;
    }
    scene.setCharacterController(entity_id, CharacterControllerComponent{});
    result.created_character_controller = true;
    return result;
  }

  const bool had_object = scene.findBoundObject(entity_id) != nullptr;
  Object* object = scene.ensureBoundObject(entity_id);
  if (object == nullptr) {
    return result;
  }
  result.created_object = !had_object;

  if (kind == InspectorUniqueKind::Skeleton) {
    if (object->hasSkeleton()) {
      result.already_present = true;
      result.created_object = false;
      return result;
    }
    ensureSkeletonHydrated(asset_manager, scene, entity_id, object, result);
    return result;
  }

  if (kind == InspectorUniqueKind::AnimationPlayer) {
    if (object->hasAnimationPlayer()) {
      result.already_present = true;
      result.created_object = false;
      return result;
    }
    ensureSkeletonHydrated(asset_manager, scene, entity_id, object, result);
    object->ensureAnimationPlayer();
    result.created_player = true;
    return result;
  }

  if (kind == InspectorUniqueKind::AnimationTree) {
    if (object->hasAnimationTree()) {
      result.already_present = true;
      result.created_object = false;
      return result;
    }
    if (!object->hasAnimationPlayer()) {
      ensureSkeletonHydrated(asset_manager, scene, entity_id, object, result);
      object->ensureAnimationPlayer();
      result.created_player = true;
    }
    AnimationTree* tree = object->ensureAnimationTree();
    if (tree != nullptr) {
      tree->setActive(false);
      tree->setAssetGuid(eastl::string{});
    }
    result.created_tree = true;
  }

  return result;
}

void undoInspectorUniqueAdd(SceneInstance& scene, EntityId entity_id,
                            const InspectorUniqueAddResult& created) {
  if (created.created_camera) {
    scene.clearCamera(entity_id);
  }
  if (created.created_camera_follow) {
    scene.clearCameraFollow(entity_id);
  }
  if (created.created_tether) {
    scene.clearTether(entity_id);
  }
  if (created.created_light) {
    scene.clearLight(entity_id);
  }
  if (created.created_fog) {
    scene.clearFog(entity_id);
  }
  if (created.created_environment) {
    scene.clearEnvironment(entity_id);
  }
  if (created.created_collider) {
    scene.clearCollider(entity_id);
  }
  if (created.created_character_controller) {
    scene.clearCharacterController(entity_id);
  }

  Object* object = scene.findBoundObject(entity_id);
  if (object != nullptr) {
    if (created.created_tree) {
      object->clearAnimationTree();
    }
    if (created.created_player) {
      object->clearAnimationPlayer();
    }
    if (created.created_skeleton) {
      object->clearSkeleton();
    }
  }

  if (created.created_object) {
    scene.releaseBoundObject(entity_id);
  }
}

bool applyInspectorUniqueRemove(AssetManager* /*asset_manager*/, SceneInstance& scene,
                                EntityId entity_id, InspectorUniqueKind kind,
                                InspectorUniqueRemoveSnapshot& out_snapshot) {
  out_snapshot = {};
  if (kind == InspectorUniqueKind::Camera) {
    const CameraComponent* camera = scene.getCamera(entity_id);
    if (camera == nullptr) {
      return false;
    }
    out_snapshot.camera = *camera;
    scene.clearCamera(entity_id);
    return true;
  }

  if (kind == InspectorUniqueKind::Light) {
    const LightComponent* light = scene.getLight(entity_id);
    if (light == nullptr) {
      return false;
    }
    out_snapshot.light = *light;
    scene.clearLight(entity_id);
    return true;
  }

  if (kind == InspectorUniqueKind::Fog) {
    const FogComponent* fog = scene.getFog(entity_id);
    if (fog == nullptr) {
      return false;
    }
    out_snapshot.fog = *fog;
    scene.clearFog(entity_id);
    return true;
  }

  if (kind == InspectorUniqueKind::Environment) {
    const EnvironmentComponent* env = scene.getEnvironment(entity_id);
    if (env == nullptr) {
      return false;
    }
    out_snapshot.environment = *env;
    scene.clearEnvironment(entity_id);
    return true;
  }

  if (kind == InspectorUniqueKind::CameraFollow) {
    const CameraFollowComponent* follow = scene.getCameraFollow(entity_id);
    if (follow == nullptr) {
      return false;
    }
    out_snapshot.camera_follow = *follow;
    scene.clearCameraFollow(entity_id);
    return true;
  }

  if (kind == InspectorUniqueKind::Tether) {
    const TetherComponent* tether = scene.getTether(entity_id);
    if (tether == nullptr) {
      return false;
    }
    out_snapshot.tether = *tether;
    scene.clearTether(entity_id);
    return true;
  }

  if (kind == InspectorUniqueKind::Collider) {
    const ColliderComponent* collider = scene.getCollider(entity_id);
    if (collider == nullptr) {
      return false;
    }
    out_snapshot.collider = *collider;
    scene.clearCollider(entity_id);
    return true;
  }

  if (kind == InspectorUniqueKind::CharacterController) {
    const CharacterControllerComponent* cct = scene.getCharacterController(entity_id);
    if (cct == nullptr) {
      return false;
    }
    out_snapshot.character_controller = *cct;
    scene.clearCharacterController(entity_id);
    return true;
  }

  Object* object = scene.findBoundObject(entity_id);
  if (object == nullptr) {
    return false;
  }

  if (kind == InspectorUniqueKind::Skeleton) {
    if (!object->hasSkeleton() || isSkeletonRemoveBlocked(object)) {
      return false;
    }
    object->clearSkeleton();
    return true;
  }

  if (kind == InspectorUniqueKind::AnimationPlayer) {
    if (!object->hasAnimationPlayer()) {
      return false;
    }
    out_snapshot.player_clips = object->getAnimationPlayer()->getClipBindings();
    object->clearAnimationPlayer();
    return true;
  }

  if (kind == InspectorUniqueKind::AnimationTree) {
    if (!object->hasAnimationTree()) {
      return false;
    }
    out_snapshot.tree_asset_guid = object->getAnimationTree()->getAssetGuid();
    out_snapshot.tree_active = object->getAnimationTree()->isActive();
    object->clearAnimationTree();
    return true;
  }

  return false;
}

void undoInspectorUniqueRemove(AssetManager* asset_manager, SceneInstance& scene,
                               EntityId entity_id, InspectorUniqueKind kind,
                               const InspectorUniqueRemoveSnapshot& snapshot) {
  if (kind == InspectorUniqueKind::Camera) {
    scene.setCamera(entity_id, snapshot.camera);
    return;
  }
  if (kind == InspectorUniqueKind::CameraFollow) {
    scene.setCameraFollow(entity_id, snapshot.camera_follow);
    return;
  }
  if (kind == InspectorUniqueKind::Tether) {
    scene.setTether(entity_id, snapshot.tether);
    return;
  }
  if (kind == InspectorUniqueKind::Light) {
    scene.setLight(entity_id, snapshot.light);
    return;
  }
  if (kind == InspectorUniqueKind::Fog) {
    scene.setFog(entity_id, snapshot.fog);
    return;
  }
  if (kind == InspectorUniqueKind::Environment) {
    scene.setEnvironment(entity_id, snapshot.environment);
    return;
  }
  if (kind == InspectorUniqueKind::Collider) {
    scene.setCollider(entity_id, snapshot.collider);
    return;
  }
  if (kind == InspectorUniqueKind::CharacterController) {
    scene.setCharacterController(entity_id, snapshot.character_controller);
    return;
  }

  Object* object = scene.ensureBoundObject(entity_id);
  if (object == nullptr) {
    return;
  }

  if (kind == InspectorUniqueKind::Skeleton) {
    Skeleton* skeleton = object->ensureSkeleton();
    if (skeleton != nullptr) {
      hydrateSkeletonFromEntityMesh(asset_manager, scene, entity_id, *skeleton);
    }
    return;
  }

  if (kind == InspectorUniqueKind::AnimationPlayer) {
    applyClipBindingsToObject(object, snapshot.player_clips);
    return;
  }

  if (kind == InspectorUniqueKind::AnimationTree) {
    AnimationTree* tree = object->ensureAnimationTree();
    if (tree != nullptr) {
      tree->setAssetGuid(snapshot.tree_asset_guid);
      tree->setActive(snapshot.tree_active);
    }
  }
}

bool applyInspectorAddClip(
    SceneInstance& scene, EntityId entity_id,
    eastl::vector<AnimationPlayer::ClipBinding>& out_before,
    eastl::vector<AnimationPlayer::ClipBinding>& out_after) {
  // Empty drafts are not a product path (clip-binding-authorship). Add clip
  // must open an AnimationClip picker and append a complete binding — see
  // applyInspectorAddClipBinding.
  (void)scene;
  (void)entity_id;
  out_before.clear();
  out_after.clear();
  return false;
}

bool applyInspectorAddClipBinding(
    SceneInstance& scene, EntityId entity_id, const eastl::string& clip_name,
    const eastl::string& clip_guid,
    eastl::vector<AnimationPlayer::ClipBinding>& out_before,
    eastl::vector<AnimationPlayer::ClipBinding>& out_after) {
  Object* object = scene.findBoundObject(entity_id);
  if (object == nullptr || !object->hasAnimationPlayer()) {
    return false;
  }
  if (clip_name.empty() && clip_guid.empty()) {
    return false;
  }
  out_before = clipBindingsFromObject(object);
  out_after = out_before;
  AnimationPlayer::ClipBinding binding{};
  binding.name = clip_name;
  binding.guid = clip_guid;
  out_after.push_back(eastl::move(binding));
  if (!clipBindingLogicalNamesUnique(
          sanitizeClipBindingsDiscardDualEmpty(out_after))) {
    out_after = out_before;
    return false;
  }
  if (!applyClipBindingsToObject(object, out_after)) {
    out_after = out_before;
    return false;
  }
  out_after = sanitizeClipBindingsDiscardDualEmpty(out_after);
  return true;
}

bool applyInspectorRetargetClipBinding(
    SceneInstance& scene, EntityId entity_id, size_t index,
    const eastl::string& clip_guid,
    eastl::vector<AnimationPlayer::ClipBinding>& out_before,
    eastl::vector<AnimationPlayer::ClipBinding>& out_after) {
  Object* object = scene.findBoundObject(entity_id);
  if (object == nullptr || !object->hasAnimationPlayer()) {
    return false;
  }
  if (clip_guid.empty()) {
    return false;
  }
  out_before = clipBindingsFromObject(object);
  if (index >= out_before.size()) {
    return false;
  }
  out_after = out_before;
  out_after[index].guid = clip_guid;
  if (!applyClipBindingsToObject(object, out_after)) {
    out_after = out_before;
    return false;
  }
  out_after = sanitizeClipBindingsDiscardDualEmpty(out_after);
  return true;
}

bool applyInspectorAnimationClipDrop(
    SceneInstance& scene, EntityId entity_id, int drop_target,
    const eastl::string& clip_stem, const eastl::string& clip_guid,
    eastl::vector<AnimationPlayer::ClipBinding>& out_before,
    eastl::vector<AnimationPlayer::ClipBinding>& out_after) {
  out_before.clear();
  out_after.clear();
  if (clip_guid.empty() || drop_target == k_animation_clip_drop_miss) {
    return false;
  }
  if (drop_target == k_animation_clip_drop_append) {
    return applyInspectorAddClipBinding(scene, entity_id, clip_stem, clip_guid,
                                        out_before, out_after);
  }
  if (drop_target < 0) {
    return false;
  }
  return applyInspectorRetargetClipBinding(
      scene, entity_id, static_cast<size_t>(drop_target), clip_guid, out_before,
      out_after);
}

bool applyInspectorRemoveClip(
    SceneInstance& scene, EntityId entity_id, size_t index,
    eastl::vector<AnimationPlayer::ClipBinding>& out_before,
    eastl::vector<AnimationPlayer::ClipBinding>& out_after) {
  Object* object = scene.findBoundObject(entity_id);
  if (object == nullptr || !object->hasAnimationPlayer()) {
    return false;
  }
  out_before = clipBindingsFromObject(object);
  if (index >= out_before.size()) {
    return false;
  }
  out_after = out_before;
  out_after.erase(out_after.begin() + static_cast<ptrdiff_t>(index));
  if (!applyClipBindingsToObject(object, out_after)) {
    out_after = out_before;
    return false;
  }
  return true;
}

}  // namespace Blunder
