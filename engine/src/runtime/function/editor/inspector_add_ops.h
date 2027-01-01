#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/object/animation_player.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/camera_follow_component.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/collider_component.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/tether_component.h"
#include "runtime/function/scene/fog_component.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class AssetManager;
class Object;
class SceneInstance;

enum class InspectorUniqueKind {
  Camera,
  CameraFollow,
  Tether,
  Light,
  Fog,
  Environment,
  Collider,
  CharacterController,
  Skeleton,
  AnimationPlayer,
  AnimationTree,
};

struct InspectorUniqueAddResult {
  bool created_object{false};
  bool created_skeleton{false};
  bool created_player{false};
  bool created_tree{false};
  bool created_camera{false};
  bool created_camera_follow{false};
  bool created_tether{false};
  bool created_light{false};
  bool created_fog{false};
  bool created_environment{false};
  bool created_collider{false};
  bool created_character_controller{false};
  bool already_present{false};
};

struct InspectorUniqueRemoveSnapshot {
  CameraComponent camera{};
  CameraFollowComponent camera_follow{};
  TetherComponent tether{};
  LightComponent light{};
  FogComponent fog{};
  EnvironmentComponent environment{};
  ColliderComponent collider{};
  CharacterControllerComponent character_controller{};
  eastl::vector<AnimationPlayer::ClipBinding> player_clips;
  eastl::string tree_asset_guid;
  bool tree_active{false};
};

BLUNDER_CORE_API bool parseInspectorUniqueKind(const eastl::string& name,
                              InspectorUniqueKind& out_kind);

BLUNDER_CORE_API bool isSkeletonRemoveBlocked(const Object* object);

BLUNDER_CORE_API InspectorUniqueAddResult applyInspectorUniqueAdd(
    AssetManager* asset_manager, SceneInstance& scene, EntityId entity_id,
    InspectorUniqueKind kind);

BLUNDER_CORE_API void undoInspectorUniqueAdd(SceneInstance& scene, EntityId entity_id,
                            const InspectorUniqueAddResult& created);

BLUNDER_CORE_API bool applyInspectorUniqueRemove(AssetManager* asset_manager, SceneInstance& scene,
                                EntityId entity_id, InspectorUniqueKind kind,
                                InspectorUniqueRemoveSnapshot& out_snapshot);

BLUNDER_CORE_API void undoInspectorUniqueRemove(AssetManager* asset_manager, SceneInstance& scene,
                               EntityId entity_id, InspectorUniqueKind kind,
                               const InspectorUniqueRemoveSnapshot& snapshot);

BLUNDER_CORE_API bool applyInspectorAddClip(
    SceneInstance& scene, EntityId entity_id,
    eastl::vector<AnimationPlayer::ClipBinding>& out_before,
    eastl::vector<AnimationPlayer::ClipBinding>& out_after);

/// Append one complete Clip Binding (logical name + GUID). Rejects dual-empty
/// and duplicate logical names.
BLUNDER_CORE_API bool applyInspectorAddClipBinding(
    SceneInstance& scene, EntityId entity_id, const eastl::string& clip_name,
    const eastl::string& clip_guid,
    eastl::vector<AnimationPlayer::ClipBinding>& out_before,
    eastl::vector<AnimationPlayer::ClipBinding>& out_after);

/// Retarget row Asset Reference; keeps logical name. Rejects dual-empty GUID.
BLUNDER_CORE_API bool applyInspectorRetargetClipBinding(
    SceneInstance& scene, EntityId entity_id, size_t index,
    const eastl::string& clip_guid,
    eastl::vector<AnimationPlayer::ClipBinding>& out_before,
    eastl::vector<AnimationPlayer::ClipBinding>& out_after);

/// Content Browser drop onto Player clip list: `drop_target` >=0 retarget,
/// -1 append (stem default), -2 miss (no-op).
BLUNDER_CORE_API bool applyInspectorAnimationClipDrop(
    SceneInstance& scene, EntityId entity_id, int drop_target,
    const eastl::string& clip_stem, const eastl::string& clip_guid,
    eastl::vector<AnimationPlayer::ClipBinding>& out_before,
    eastl::vector<AnimationPlayer::ClipBinding>& out_after);

BLUNDER_CORE_API bool applyInspectorRemoveClip(
    SceneInstance& scene, EntityId entity_id, size_t index,
    eastl::vector<AnimationPlayer::ClipBinding>& out_before,
    eastl::vector<AnimationPlayer::ClipBinding>& out_after);

}  // namespace Blunder
