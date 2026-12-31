#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"
#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/behaviour_id.h"
#include "runtime/core/reflection/variant.h"
#include "runtime/function/editor/document_history.h"
#include "runtime/function/editor/inspector_add_ops.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/camera_follow_component.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/collider_component.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/tether_component.h"
#include "runtime/function/scene/fog_component.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/scene.h"

namespace Blunder {

class AssetManager;
class SceneInstance;

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetEntityTransformCommand(
    SceneInstance* scene, EntityId entity_id, const Vec3& before_position,
    const Quat& before_rotation, const Vec3& before_scale,
    const Vec3& after_position, const Quat& after_rotation,
    const Vec3& after_scale, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetCameraComponentCommand(
    SceneInstance* scene, EntityId entity_id, const CameraComponent& before_camera,
    const CameraComponent& after_camera, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetLightComponentCommand(
    SceneInstance* scene, EntityId entity_id, const LightComponent& before_light,
    const LightComponent& after_light, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetFogComponentCommand(
    SceneInstance* scene, EntityId entity_id, const FogComponent& before_fog,
    const FogComponent& after_fog, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetEnvironmentComponentCommand(
    SceneInstance* scene, EntityId entity_id,
    const EnvironmentComponent& before_env,
    const EnvironmentComponent& after_env, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetCameraFollowComponentCommand(
    SceneInstance* scene, EntityId entity_id,
    const CameraFollowComponent& before_follow,
    const CameraFollowComponent& after_follow,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetTetherComponentCommand(
    SceneInstance* scene, EntityId entity_id,
    const TetherComponent& before_tether, const TetherComponent& after_tether,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetColliderComponentCommand(
    SceneInstance* scene, EntityId entity_id, const ColliderComponent& before_collider,
    const ColliderComponent& after_collider, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetCharacterControllerComponentCommand(
    SceneInstance* scene, EntityId entity_id,
    const CharacterControllerComponent& before_cct,
    const CharacterControllerComponent& after_cct, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetEntityGroupsCommand(
    SceneInstance* scene, EntityId entity_id, eastl::vector<eastl::string> before_groups,
    eastl::vector<eastl::string> after_groups, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetAnimationPlayerClipBindingsCommand(
    SceneInstance* scene, EntityId entity_id,
    eastl::vector<AnimationPlayer::ClipBinding> before_bindings,
    eastl::vector<AnimationPlayer::ClipBinding> after_bindings,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetAnimationPlayerTimeScaleCommand(
    SceneInstance* scene, EntityId entity_id, float before_scale, float after_scale,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeAlignCameraToViewCommand(
    SceneInstance* scene, EntityId entity_id, const Vec3& before_position,
    const Quat& before_rotation, const Vec3& before_scale,
    const CameraComponent& before_camera, const Vec3& after_position,
    const Quat& after_rotation, const Vec3& after_scale,
    const CameraComponent& after_camera, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::string deleteEntityCommandLabel(const eastl::string& entity_name);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSoftDeleteEntityCommand(
    SceneInstance* scene, EntityId entity_id,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after,
    eastl::string label = eastl::string("Delete Entity"));

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSpawnEntityCommand(
    SceneInstance* scene, EntityId entity_id,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after,
    eastl::string label = eastl::string("Spawn Entity"));

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeAddBehaviourCommand(
    SceneInstance* scene, EntityId entity_id, const eastl::string& clr_type,
    BehaviourId created_id, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeRemoveBehaviourCommand(
    SceneInstance* scene, EntityId entity_id, BehaviourId behaviour_id,
    size_t index_at_remove, const eastl::string& type_name,
    eastl::vector<SceneBehaviourProperty> properties,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeReorderBehavioursCommand(
    SceneInstance* scene, EntityId entity_id, size_t from_index,
    size_t to_index, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetBehaviourPropertyCommand(
    SceneInstance* scene, EntityId entity_id, BehaviourId behaviour_id,
    const eastl::string& key, Variant before_value, Variant after_value,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeAddSkeletonModifierCommand(
    SceneInstance* scene, EntityId entity_id, const eastl::string& type_name,
    size_t index_at_add, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeRemoveSkeletonModifierCommand(
    SceneInstance* scene, EntityId entity_id, size_t index_at_remove,
    SceneSkeletonModifierDef snapshot, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeReorderSkeletonModifiersCommand(
    SceneInstance* scene, EntityId entity_id, size_t from_index,
    size_t to_index, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetSkeletonModifierEnabledCommand(
    SceneInstance* scene, EntityId entity_id, size_t modifier_index,
    bool before_enabled, bool after_enabled,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetSkeletonModifierDefCommand(
    SceneInstance* scene, EntityId entity_id, size_t modifier_index,
    SceneSkeletonModifierDef before_def, SceneSkeletonModifierDef after_def,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeAddUniqueAttachmentCommand(
    SceneInstance* scene, AssetManager* asset_manager, EntityId entity_id,
    InspectorUniqueKind kind, InspectorUniqueAddResult created,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeRemoveUniqueAttachmentCommand(
    SceneInstance* scene, AssetManager* asset_manager, EntityId entity_id,
    InspectorUniqueKind kind, InspectorUniqueRemoveSnapshot snapshot,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

struct ObjectActiveEntry {
  EntityId entity_id{k_invalid_entity_id};
  bool before{true};
  bool after{true};
};

BLUNDER_CORE_API eastl::unique_ptr<IEditorCommand> makeSetObjectActiveCommand(
    SceneInstance* scene, eastl::vector<ObjectActiveEntry> entries,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after);

}  // namespace Blunder
