#include "runtime/function/editor/editor_commands.h"

#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/object.h"
#include "runtime/function/editor/inspector_add_ops.h"
#include "runtime/function/editor/inspector_animation_player_ops.h"
#include "runtime/function/editor/inspector_skeleton_modifier_ops.h"
#include "runtime/function/editor/object_active_ops.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/scene_instance.h"

namespace Blunder {
namespace {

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

void applyBehaviourProperty(Object* object, BehaviourId behaviour_id,
                            const eastl::string& key, const Variant& value) {
  if (object == nullptr) {
    return;
  }
  eastl::vector<SceneBehaviourProperty> bag;
  if (const eastl::vector<SceneBehaviourProperty>* existing =
          object->getBehaviourProperties(behaviour_id);
      existing != nullptr) {
    bag = *existing;
  }

  bool found = false;
  for (SceneBehaviourProperty& prop : bag) {
    if (prop.key == key) {
      prop.value = value;
      found = true;
      break;
    }
  }
  if (!found) {
    SceneBehaviourProperty prop;
    prop.key = key;
    prop.value = value;
    bag.push_back(eastl::move(prop));
  }
  object->setBehaviourProperties(behaviour_id, eastl::move(bag));
}

class SetEntityTransformCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  Vec3 before_position{};
  Quat before_rotation{glm::identity<Quat>()};
  Vec3 before_scale{1.0f};
  Vec3 after_position{};
  Quat after_rotation{glm::identity<Quat>()};
  Vec3 after_scale{1.0f};

  void undo() override { apply(before_position, before_rotation, before_scale); }

  void redo() override { apply(after_position, after_rotation, after_scale); }

 private:
  void apply(const Vec3& position, const Quat& rotation, const Vec3& scale) {
    if (scene == nullptr) {
      return;
    }
    Entity* entity = scene->getEntity(entity_id);
    if (entity == nullptr) {
      return;
    }
    entity->setPosition(position);
    entity->setRotation(rotation);
    entity->setScale(scale);
    scene->markTransformsDirty();
  }
};

class SetCameraComponentCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  CameraComponent before_camera{};
  CameraComponent after_camera{};

  void undo() override { apply(before_camera); }

  void redo() override { apply(after_camera); }

 private:
  void apply(const CameraComponent& camera) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    if (camera.is_main) {
      clearOtherMainCameras(*scene, entity_id);
    }
    scene->setCamera(entity_id, camera);
  }
};

class SetLightComponentCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  LightComponent before_light{};
  LightComponent after_light{};

  void undo() override { apply(before_light); }

  void redo() override { apply(after_light); }

 private:
  void apply(const LightComponent& light) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    scene->setLight(entity_id, light);
  }
};

class SetFogComponentCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  FogComponent before_fog{};
  FogComponent after_fog{};

  void undo() override { apply(before_fog); }

  void redo() override { apply(after_fog); }

 private:
  void apply(const FogComponent& fog) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    scene->setFog(entity_id, fog);
  }
};

class SetEnvironmentComponentCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  EnvironmentComponent before_env{};
  EnvironmentComponent after_env{};

  void undo() override { apply(before_env); }
  void redo() override { apply(after_env); }

 private:
  void apply(const EnvironmentComponent& env) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    scene->setEnvironment(entity_id, env);
  }
};

class SetCameraFollowComponentCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  CameraFollowComponent before_follow{};
  CameraFollowComponent after_follow{};

  void undo() override { apply(before_follow); }
  void redo() override { apply(after_follow); }

 private:
  void apply(const CameraFollowComponent& follow) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    scene->setCameraFollow(entity_id, follow);
  }
};

class SetTetherComponentCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  TetherComponent before_tether{};
  TetherComponent after_tether{};

  void undo() override { apply(before_tether); }
  void redo() override { apply(after_tether); }

 private:
  void apply(const TetherComponent& tether) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    scene->setTether(entity_id, tether);
  }
};

class SetColliderComponentCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  ColliderComponent before_collider{};
  ColliderComponent after_collider{};

  void undo() override { apply(before_collider); }
  void redo() override { apply(after_collider); }

 private:
  void apply(const ColliderComponent& collider) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    scene->setCollider(entity_id, collider);
  }
};

class SetCharacterControllerComponentCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  CharacterControllerComponent before_cct{};
  CharacterControllerComponent after_cct{};

  void undo() override { apply(before_cct); }
  void redo() override { apply(after_cct); }

 private:
  void apply(const CharacterControllerComponent& cct) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    scene->setCharacterController(entity_id, cct);
  }
};

class SetEntityGroupsCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  eastl::vector<eastl::string> before_groups;
  eastl::vector<eastl::string> after_groups;

  void undo() override { apply(before_groups); }
  void redo() override { apply(after_groups); }

 private:
  void apply(const eastl::vector<eastl::string>& groups) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    scene->setGroups(entity_id, groups);
  }
};

class SetAnimationPlayerClipBindingsCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  eastl::vector<AnimationPlayer::ClipBinding> before_bindings;
  eastl::vector<AnimationPlayer::ClipBinding> after_bindings;

  void undo() override { apply(before_bindings); }

  void redo() override { apply(after_bindings); }

 private:
  void apply(const eastl::vector<AnimationPlayer::ClipBinding>& bindings) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    Object* object = scene->ensureBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    applyClipBindingsToObject(object, bindings);
  }
};

class SetAnimationPlayerTimeScaleCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  float before_scale{1.0f};
  float after_scale{1.0f};

  eastl::string label() const override { return eastl::string("TimeScale"); }

  void undo() override { apply(before_scale); }

  void redo() override { apply(after_scale); }

 private:
  void apply(float scale) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    Object* object = scene->ensureBoundObject(entity_id);
    if (object == nullptr || !object->hasAnimationPlayer()) {
      return;
    }
    object->getAnimationPlayer()->setTimeScale(scale);
  }
};

class AlignCameraToViewCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  Vec3 before_position{};
  Quat before_rotation{glm::identity<Quat>()};
  Vec3 before_scale{1.0f};
  CameraComponent before_camera{};
  Vec3 after_position{};
  Quat after_rotation{glm::identity<Quat>()};
  Vec3 after_scale{1.0f};
  CameraComponent after_camera{};

  void undo() override {
    apply(before_position, before_rotation, before_scale, before_camera);
  }

  void redo() override {
    apply(after_position, after_rotation, after_scale, after_camera);
  }

 private:
  void apply(const Vec3& position, const Quat& rotation, const Vec3& scale,
             const CameraComponent& camera) {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    Entity* entity = scene->getEntity(entity_id);
    if (entity == nullptr) {
      return;
    }
    entity->setPosition(position);
    entity->setRotation(rotation);
    entity->setScale(scale);
    scene->markTransformsDirty();
    if (camera.is_main) {
      clearOtherMainCameras(*scene, entity_id);
    }
    scene->setCamera(entity_id, camera);
  }
};

class SoftDeleteEntityCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  eastl::string display_label{"Delete Entity"};

  eastl::string label() const override { return display_label; }

  void undo() override {
    if (scene != nullptr) {
      scene->restoreEntity(entity_id);
    }
  }

  void redo() override {
    if (scene != nullptr) {
      scene->softDeleteEntity(entity_id);
    }
  }
};

class SpawnEntityCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  eastl::string display_label{"Spawn Entity"};

  eastl::string label() const override { return display_label; }

  void undo() override {
    if (scene != nullptr) {
      scene->softDeleteEntity(entity_id);
    }
  }

  void redo() override {
    if (scene != nullptr) {
      scene->restoreEntity(entity_id);
    }
  }
};

class AddBehaviourCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  eastl::string clr_type;
  BehaviourId created_id{k_invalid_behaviour_id};

  void redo() override {
    Object* object = scene->ensureBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    if (!isValidBehaviourId(created_id)) {
      created_id = object->addBehaviour(clr_type);
    } else {
      object->restoreBehaviour(created_id, clr_type);
    }
  }

  void undo() override {
    Object* object = scene->findBoundObject(entity_id);
    if (object != nullptr) {
      object->removeBehaviour(created_id);
    }
  }
};

class RemoveBehaviourCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  BehaviourId behaviour_id{k_invalid_behaviour_id};
  size_t index_at_remove{0};
  eastl::string type_name;
  eastl::vector<SceneBehaviourProperty> properties;

  void undo() override {
    Object* object = scene->ensureBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    if (!object->restoreBehaviour(behaviour_id, type_name)) {
      return;
    }
    object->setBehaviourProperties(behaviour_id, properties);
    const size_t count = object->getBehaviourCount();
    if (count == 0) {
      return;
    }
    const size_t current_index = count - 1;
    if (current_index != index_at_remove) {
      object->moveBehaviour(current_index, index_at_remove);
    }
  }

  void redo() override {
    Object* object = scene->findBoundObject(entity_id);
    if (object != nullptr) {
      object->removeBehaviour(behaviour_id);
    }
  }
};

class ReorderBehavioursCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  size_t from_index{0};
  size_t to_index{0};

  void undo() override {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    const size_t current_index =
        from_index < to_index ? to_index - 1 : to_index;
    object->moveBehaviour(current_index, from_index);
  }

  void redo() override {
    Object* object = scene->findBoundObject(entity_id);
    if (object != nullptr) {
      object->moveBehaviour(from_index, to_index);
    }
  }
};

class SetBehaviourPropertyCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  BehaviourId behaviour_id{k_invalid_behaviour_id};
  eastl::string key;
  Variant before_value;
  Variant after_value;

  void undo() override { apply(before_value); }

  void redo() override { apply(after_value); }

 private:
  void apply(const Variant& value) {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    applyBehaviourProperty(object, behaviour_id, key, value);
  }
};

class AddSkeletonModifierCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  eastl::string type_name;
  size_t index_at_add{static_cast<size_t>(-1)};

  void redo() override {
    Object* object = scene->ensureBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    if (index_at_add != static_cast<size_t>(-1) &&
        index_at_add < object->getSkeletonModifierCount()) {
      const SkeletonModifier* existing = object->getSkeletonModifierAt(index_at_add);
      if (existing != nullptr && eastl::string(existing->getTypeName()) == type_name) {
        return;
      }
    }
    if (addSkeletonModifierByType(object, type_name) == nullptr) {
      return;
    }
    index_at_add = object->getSkeletonModifierCount() - 1;
  }

  void undo() override {
    Object* object = scene->findBoundObject(entity_id);
    if (object != nullptr && index_at_add != static_cast<size_t>(-1)) {
      object->removeSkeletonModifierAt(index_at_add);
    }
  }
};

class RemoveSkeletonModifierCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  size_t index_at_remove{0};
  SceneSkeletonModifierDef snapshot;

  void undo() override {
    Object* object = scene->ensureBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    restoreSkeletonModifierAt(scene, object, index_at_remove, snapshot);
  }

  void redo() override {
    Object* object = scene->findBoundObject(entity_id);
    if (object != nullptr) {
      object->removeSkeletonModifierAt(index_at_remove);
    }
  }
};

class ReorderSkeletonModifiersCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  size_t from_index{0};
  size_t to_index{0};

  void undo() override {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    const size_t current_index =
        from_index < to_index ? to_index - 1 : to_index;
    object->moveSkeletonModifier(current_index, from_index);
  }

  void redo() override {
    Object* object = scene->findBoundObject(entity_id);
    if (object != nullptr) {
      object->moveSkeletonModifier(from_index, to_index);
    }
  }
};

class SetSkeletonModifierEnabledCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  size_t modifier_index{0};
  bool before_enabled{true};
  bool after_enabled{true};

  void undo() override { apply(before_enabled); }

  void redo() override { apply(after_enabled); }

 private:
  void apply(bool enabled) {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    SkeletonModifier* modifier = object->getSkeletonModifierAt(modifier_index);
    if (modifier != nullptr) {
      modifier->setEnabled(enabled);
    }
  }
};

class SetSkeletonModifierDefCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  size_t modifier_index{0};
  SceneSkeletonModifierDef before_def;
  SceneSkeletonModifierDef after_def;

  void undo() override { apply(before_def); }

  void redo() override { apply(after_def); }

 private:
  void apply(const SceneSkeletonModifierDef& def) {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    applySkeletonModifierFieldsOnObject(scene, object, modifier_index, def);
  }
};

class AddUniqueAttachmentCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  AssetManager* asset_manager{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  InspectorUniqueKind kind{InspectorUniqueKind::Camera};
  InspectorUniqueAddResult created{};

  void undo() override {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    undoInspectorUniqueAdd(*scene, entity_id, created);
  }

  void redo() override {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    created = applyInspectorUniqueAdd(asset_manager, *scene, entity_id, kind);
  }
};

class RemoveUniqueAttachmentCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  AssetManager* asset_manager{nullptr};
  EntityId entity_id{k_invalid_entity_id};
  InspectorUniqueKind kind{InspectorUniqueKind::Camera};
  InspectorUniqueRemoveSnapshot snapshot{};

  void undo() override {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    undoInspectorUniqueRemove(asset_manager, *scene, entity_id, kind, snapshot);
  }

  void redo() override {
    if (scene == nullptr || !isValid(entity_id)) {
      return;
    }
    InspectorUniqueRemoveSnapshot ignored;
    applyInspectorUniqueRemove(asset_manager, *scene, entity_id, kind, ignored);
  }
};

class SetObjectActiveCommand final : public IEditorCommand {
 public:
  SceneInstance* scene{nullptr};
  eastl::vector<ObjectActiveEntry> entries;

  void undo() override { apply(true); }
  void redo() override { apply(false); }

  eastl::string label() const override {
    if (entries.size() == 1 && scene != nullptr) {
      const Entity* entity = scene->getEntity(entries[0].entity_id);
      const char* name =
          entity != nullptr && !entity->getName().empty() ? entity->getName().c_str()
                                                          : "Entity";
      return entries[0].after ? eastl::string("Active ") + name
                              : eastl::string("Inactive ") + name;
    }
    return eastl::string("Active");
  }

 private:
  void apply(bool undo) {
    if (scene == nullptr) {
      return;
    }
    for (const ObjectActiveEntry& entry : entries) {
      scene->setObjectActive(entry.entity_id, undo ? entry.before : entry.after);
    }
    refreshObjectActiveEditorUi(scene);
  }
};

}  // namespace

namespace {

void stampPlayV1(IEditorCommand& command, EntityId entity_id) {
  command.play_v1_entity_id = entity_id;
}

}  // namespace

eastl::unique_ptr<IEditorCommand> makeSetEntityTransformCommand(
    SceneInstance* scene, EntityId entity_id, const Vec3& before_position,
    const Quat& before_rotation, const Vec3& before_scale,
    const Vec3& after_position, const Quat& after_rotation,
    const Vec3& after_scale, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetEntityTransformCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_position = before_position;
  command->before_rotation = before_rotation;
  command->before_scale = before_scale;
  command->after_position = after_position;
  command->after_rotation = after_rotation;
  command->after_scale = after_scale;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetCameraComponentCommand(
    SceneInstance* scene, EntityId entity_id, const CameraComponent& before_camera,
    const CameraComponent& after_camera, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetCameraComponentCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_camera = before_camera;
  command->after_camera = after_camera;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetLightComponentCommand(
    SceneInstance* scene, EntityId entity_id, const LightComponent& before_light,
    const LightComponent& after_light, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetLightComponentCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_light = before_light;
  command->after_light = after_light;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetFogComponentCommand(
    SceneInstance* scene, EntityId entity_id, const FogComponent& before_fog,
    const FogComponent& after_fog, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetFogComponentCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_fog = before_fog;
  command->after_fog = after_fog;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetEnvironmentComponentCommand(
    SceneInstance* scene, EntityId entity_id,
    const EnvironmentComponent& before_env,
    const EnvironmentComponent& after_env, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetEnvironmentComponentCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_env = before_env;
  command->after_env = after_env;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetCameraFollowComponentCommand(
    SceneInstance* scene, EntityId entity_id,
    const CameraFollowComponent& before_follow,
    const CameraFollowComponent& after_follow,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetCameraFollowComponentCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_follow = before_follow;
  command->after_follow = after_follow;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetTetherComponentCommand(
    SceneInstance* scene, EntityId entity_id,
    const TetherComponent& before_tether, const TetherComponent& after_tether,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetTetherComponentCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_tether = before_tether;
  command->after_tether = after_tether;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetColliderComponentCommand(
    SceneInstance* scene, EntityId entity_id, const ColliderComponent& before_collider,
    const ColliderComponent& after_collider, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetColliderComponentCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_collider = before_collider;
  command->after_collider = after_collider;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetCharacterControllerComponentCommand(
    SceneInstance* scene, EntityId entity_id,
    const CharacterControllerComponent& before_cct,
    const CharacterControllerComponent& after_cct, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetCharacterControllerComponentCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_cct = before_cct;
  command->after_cct = after_cct;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetEntityGroupsCommand(
    SceneInstance* scene, EntityId entity_id, eastl::vector<eastl::string> before_groups,
    eastl::vector<eastl::string> after_groups, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetEntityGroupsCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_groups = eastl::move(before_groups);
  command->after_groups = eastl::move(after_groups);
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetAnimationPlayerClipBindingsCommand(
    SceneInstance* scene, EntityId entity_id,
    eastl::vector<AnimationPlayer::ClipBinding> before_bindings,
    eastl::vector<AnimationPlayer::ClipBinding> after_bindings,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetAnimationPlayerClipBindingsCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_bindings = eastl::move(before_bindings);
  command->after_bindings = eastl::move(after_bindings);
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetAnimationPlayerTimeScaleCommand(
    SceneInstance* scene, EntityId entity_id, float before_scale, float after_scale,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetAnimationPlayerTimeScaleCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_scale = before_scale;
  command->after_scale = after_scale;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeAlignCameraToViewCommand(
    SceneInstance* scene, EntityId entity_id, const Vec3& before_position,
    const Quat& before_rotation, const Vec3& before_scale,
    const CameraComponent& before_camera, const Vec3& after_position,
    const Quat& after_rotation, const Vec3& after_scale,
    const CameraComponent& after_camera, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<AlignCameraToViewCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->before_position = before_position;
  command->before_rotation = before_rotation;
  command->before_scale = before_scale;
  command->before_camera = before_camera;
  command->after_position = after_position;
  command->after_rotation = after_rotation;
  command->after_scale = after_scale;
  command->after_camera = after_camera;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::string deleteEntityCommandLabel(const eastl::string& entity_name) {
  if (entity_name.empty()) {
    return eastl::string("Delete Entity");
  }
  return eastl::string("Delete ") + entity_name;
}

eastl::unique_ptr<IEditorCommand> makeSoftDeleteEntityCommand(
    SceneInstance* scene, EntityId entity_id,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after,
    eastl::string label) {
  auto command = eastl::make_unique<SoftDeleteEntityCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  command->display_label = eastl::move(label);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSpawnEntityCommand(
    SceneInstance* scene, EntityId entity_id,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after,
    eastl::string label) {
  auto command = eastl::make_unique<SpawnEntityCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  command->display_label = eastl::move(label);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeAddBehaviourCommand(
    SceneInstance* scene, EntityId entity_id, const eastl::string& clr_type,
    BehaviourId created_id, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<AddBehaviourCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->clr_type = clr_type;
  command->created_id = created_id;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeRemoveBehaviourCommand(
    SceneInstance* scene, EntityId entity_id, BehaviourId behaviour_id,
    size_t index_at_remove, const eastl::string& type_name,
    eastl::vector<SceneBehaviourProperty> properties,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<RemoveBehaviourCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->behaviour_id = behaviour_id;
  command->index_at_remove = index_at_remove;
  command->type_name = type_name;
  command->properties = eastl::move(properties);
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeReorderBehavioursCommand(
    SceneInstance* scene, EntityId entity_id, size_t from_index,
    size_t to_index, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<ReorderBehavioursCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->from_index = from_index;
  command->to_index = to_index;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetBehaviourPropertyCommand(
    SceneInstance* scene, EntityId entity_id, BehaviourId behaviour_id,
    const eastl::string& key, Variant before_value, Variant after_value,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetBehaviourPropertyCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->behaviour_id = behaviour_id;
  command->key = key;
  command->before_value = eastl::move(before_value);
  command->after_value = eastl::move(after_value);
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeAddSkeletonModifierCommand(
    SceneInstance* scene, EntityId entity_id, const eastl::string& type_name,
    size_t index_at_add, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<AddSkeletonModifierCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->type_name = type_name;
  command->index_at_add = index_at_add;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeRemoveSkeletonModifierCommand(
    SceneInstance* scene, EntityId entity_id, size_t index_at_remove,
    SceneSkeletonModifierDef snapshot, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<RemoveSkeletonModifierCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->index_at_remove = index_at_remove;
  command->snapshot = eastl::move(snapshot);
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeReorderSkeletonModifiersCommand(
    SceneInstance* scene, EntityId entity_id, size_t from_index,
    size_t to_index, SelectionSnapshot selection_before,
    SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<ReorderSkeletonModifiersCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->from_index = from_index;
  command->to_index = to_index;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetSkeletonModifierEnabledCommand(
    SceneInstance* scene, EntityId entity_id, size_t modifier_index,
    bool before_enabled, bool after_enabled,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetSkeletonModifierEnabledCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->modifier_index = modifier_index;
  command->before_enabled = before_enabled;
  command->after_enabled = after_enabled;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetSkeletonModifierDefCommand(
    SceneInstance* scene, EntityId entity_id, size_t modifier_index,
    SceneSkeletonModifierDef before_def, SceneSkeletonModifierDef after_def,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetSkeletonModifierDefCommand>();
  command->scene = scene;
  command->entity_id = entity_id;
  command->modifier_index = modifier_index;
  command->before_def = eastl::move(before_def);
  command->after_def = eastl::move(after_def);
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeAddUniqueAttachmentCommand(
    SceneInstance* scene, AssetManager* asset_manager, EntityId entity_id,
    InspectorUniqueKind kind, InspectorUniqueAddResult created,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<AddUniqueAttachmentCommand>();
  command->scene = scene;
  command->asset_manager = asset_manager;
  command->entity_id = entity_id;
  command->kind = kind;
  command->created = created;
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeRemoveUniqueAttachmentCommand(
    SceneInstance* scene, AssetManager* asset_manager, EntityId entity_id,
    InspectorUniqueKind kind, InspectorUniqueRemoveSnapshot snapshot,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<RemoveUniqueAttachmentCommand>();
  command->scene = scene;
  command->asset_manager = asset_manager;
  command->entity_id = entity_id;
  command->kind = kind;
  command->snapshot = eastl::move(snapshot);
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  stampPlayV1(*command, entity_id);
  return command;
}

eastl::unique_ptr<IEditorCommand> makeSetObjectActiveCommand(
    SceneInstance* scene, eastl::vector<ObjectActiveEntry> entries,
    SelectionSnapshot selection_before, SelectionSnapshot selection_after) {
  auto command = eastl::make_unique<SetObjectActiveCommand>();
  command->scene = scene;
  command->entries = eastl::move(entries);
  command->selection_before = selection_before;
  command->selection_after = selection_after;
  if (!command->entries.empty()) {
    stampPlayV1(*command, command->entries.front().entity_id);
    command->play_v1_entity_ids.clear();
    command->play_v1_entity_ids.reserve(command->entries.size());
    for (const ObjectActiveEntry& entry : command->entries) {
      command->play_v1_entity_ids.push_back(entry.entity_id);
    }
  }
  return command;
}

}  // namespace Blunder
