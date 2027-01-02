#include "runtime/core/reflection/engine_c_abi.h"

#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/camera_follow_component.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/tether_component.h"
#include "runtime/function/scene/play_camera_resolve.h"
#include "runtime/platform/input/gameplay_input.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/scene/world_content_component.h"

#include "EASTL/sort.h"
#include "EASTL/vector.h"

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>

using namespace Blunder;

namespace {

SceneInstance* activeScene() {
  if (!g_runtime_global_context.m_scene_system) {
    return nullptr;
  }
  return g_runtime_global_context.m_scene_system->getActiveInstance();
}

SceneInstance* sceneForObject(Object* object) {
  SceneInstance* scene = activeScene();
  if (scene == nullptr || object == nullptr || !object->hasEntity()) {
    return nullptr;
  }
  if (scene->getEntity(object->getEntityId()) == nullptr) {
    return nullptr;
  }
  return scene;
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

int blunder_object_set_world_position(BlunderObjectId id, float x, float y, float z) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  setWorldPosition(*scene, object->getEntityId(), Vec3(x, y, z));
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_set_view(BlunderObjectId id, float fov_degrees, float near_clip,
                            float far_clip, int dof_enabled, float dof_near,
                            float dof_transition, float dof_amount) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  CameraComponent* camera = scene->getCamera(object->getEntityId());
  if (camera == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  camera->vertical_fov_degrees = std::clamp(fov_degrees, 1.0f, 170.0f);
  if (near_clip >= 0.0f) {
    camera->near_clip = std::max(near_clip, 1e-4f);
    camera->far_clip = std::max(far_clip, camera->near_clip + 1e-3f);
  }
  camera->dof_enabled = dof_enabled != 0;
  camera->dof_near_distance = std::max(dof_near, 0.0f);
  camera->dof_transition = std::max(dof_transition, 1e-3f);
  camera->dof_amount = std::clamp(dof_amount, 0.0f, 1.0f);
  return BLUNDER_ENGINE_OK;
}

namespace {

void copyCString(const eastl::string& src, char* dst, int cap) {
  if (dst == nullptr || cap <= 0) {
    return;
  }
  const size_t n = std::min(src.size(), static_cast<size_t>(cap - 1));
  if (n > 0) {
    std::memcpy(dst, src.data(), n);
  }
  dst[n] = '\0';
}

}  // namespace

int blunder_camera_get_view(BlunderObjectId id, float* out_fov_degrees,
                            float* out_near_clip, float* out_far_clip,
                            int* out_dof_enabled, float* out_dof_near,
                            float* out_dof_transition, float* out_dof_amount) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const CameraComponent* camera = scene->getCamera(object->getEntityId());
  if (camera == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  if (out_fov_degrees != nullptr) *out_fov_degrees = camera->vertical_fov_degrees;
  if (out_near_clip != nullptr) *out_near_clip = camera->near_clip;
  if (out_far_clip != nullptr) *out_far_clip = camera->far_clip;
  if (out_dof_enabled != nullptr) *out_dof_enabled = camera->dof_enabled ? 1 : 0;
  if (out_dof_near != nullptr) *out_dof_near = camera->dof_near_distance;
  if (out_dof_transition != nullptr) *out_dof_transition = camera->dof_transition;
  if (out_dof_amount != nullptr) *out_dof_amount = camera->dof_amount;
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_get_follow(BlunderObjectId id, float* out_floats_16,
                              int* out_flags_2, char* out_mode, int mode_cap,
                              char* out_primary_group, int primary_cap,
                              char* out_secondary_group, int secondary_cap) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const CameraFollowComponent* follow =
      scene->getCameraFollow(object->getEntityId());
  if (follow == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  if (out_floats_16 != nullptr) {
    out_floats_16[0] = follow->hybrid_blend;
    out_floats_16[1] = follow->smoothing;
    out_floats_16[2] = follow->near_arm_length;
    out_floats_16[3] = follow->far_arm_length;
    out_floats_16[4] = follow->near_pitch_degrees;
    out_floats_16[5] = follow->far_pitch_degrees;
    out_floats_16[6] = follow->near_fov;
    out_floats_16[7] = follow->far_fov;
    out_floats_16[8] = follow->look_height;
    out_floats_16[9] = follow->zoom_out_threshold;
    out_floats_16[10] = follow->max_tether_length;
    out_floats_16[11] = follow->close_share;
    out_floats_16[12] = follow->far_share;
    out_floats_16[13] = follow->pan_limit;
    out_floats_16[14] = follow->dof_transition;
    out_floats_16[15] = follow->dof_amount;
  }
  if (out_flags_2 != nullptr) {
    out_flags_2[0] = follow->enabled ? 1 : 0;
    out_flags_2[1] = follow->dof_enabled ? 1 : 0;
  }
  copyCString(follow->mode, out_mode, mode_cap);
  copyCString(follow->primary_group, out_primary_group, primary_cap);
  copyCString(follow->secondary_group, out_secondary_group, secondary_cap);
  return BLUNDER_ENGINE_OK;
}

int blunder_tether_get_config(BlunderObjectId id, float* out_floats_7,
                             int* out_flags_2, char* out_primary_group,
                             int primary_cap, char* out_handler_group,
                             int handler_cap, char* out_pivot_group,
                             int pivot_cap, char* out_anchor_entity,
                             int anchor_cap) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const TetherComponent* tether = scene->getTether(object->getEntityId());
  if (tether == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  if (out_floats_7 != nullptr) {
    out_floats_7[0] = tether->max_length;
    out_floats_7[1] = tether->locking_threshold;
    out_floats_7[2] = tether->ribbon_width;
    out_floats_7[3] = tether->fixed_height;
    out_floats_7[4] = tether->color.x;
    out_floats_7[5] = tether->color.y;
    out_floats_7[6] = tether->color.z;
  }
  if (out_flags_2 != nullptr) {
    out_flags_2[0] = tether->enabled ? 1 : 0;
    out_flags_2[1] = tether->start_secured ? 1 : 0;
  }
  copyCString(tether->primary_group, out_primary_group, primary_cap);
  copyCString(tether->handler_group, out_handler_group, handler_cap);
  copyCString(tether->pivot_group, out_pivot_group, pivot_cap);
  copyCString(tether->secured_anchor_entity, out_anchor_entity, anchor_cap);
  return BLUNDER_ENGINE_OK;
}

int blunder_gameplay_input_get_frame_id(uint64_t* out_frame_id) {
  if (out_frame_id == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_frame_id = gameplayInputState().frameId();
  return BLUNDER_ENGINE_OK;
}

int blunder_gameplay_input_get_settings(float* out_floats_4,
                                        char* out_cursor_mode, int mode_cap) {
  const ProjectInputSettings& settings = GameShell::instance().inputSettings();
  if (out_floats_4 != nullptr) {
    out_floats_4[0] = settings.virtual_stick_inner_deadzone;
    out_floats_4[1] = settings.virtual_stick_outer_deadzone;
    out_floats_4[2] = settings.mouse_sensitivity;
    out_floats_4[3] = settings.pan_smoothing;
  }
  copyCString(settings.cursor_mode, out_cursor_mode, mode_cap);
  return BLUNDER_ENGINE_OK;
}

int blunder_scene_create_object(const char* name, float x, float y, float z, float qx,
                                float qy, float qz, float qw, float sx, float sy,
                                float sz, BlunderObjectId* out_id) {
  if (out_id != nullptr) {
    *out_id = 0;
  }
  SceneInstance* scene = activeScene();
  if (scene == nullptr || name == nullptr || name[0] == '\0' || out_id == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const EntityId id = scene->createEntity(eastl::string(name), Vec3(x, y, z),
                                          Quat(qw, qx, qy, qz), Vec3(sx, sy, sz));
  if (!isValid(id)) {
    return BLUNDER_ENGINE_ERROR;
  }
  Object* object = scene->ensureBoundObject(id);
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_id = static_cast<BlunderObjectId>(object->getId());
  return BLUNDER_ENGINE_OK;
}

int blunder_label3d_show(BlunderObjectId id, const char* text, float height,
                         float duration) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  Label3DComponent label{};
  if (Label3DComponent* existing = scene->getLabel3D(object->getEntityId())) {
    label = *existing;
  }
  label.text = text != nullptr ? text : "";
  label.visible = !label.text.empty();
  label.height = height;
  label.age = 0.0f;
  label.duration = std::max(duration, 0.0f);
  scene->setLabel3D(object->getEntityId(), eastl::move(label));
  return BLUNDER_ENGINE_OK;
}

int blunder_character_controller_move_displacement(BlunderObjectId id, float x, float y,
                                                   float z) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  PhysicsManager* physics = g_runtime_global_context.m_physics_manager.get();
  if (scene == nullptr || physics == nullptr ||
      scene->getCharacterController(object->getEntityId()) == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return physics->moveAndSlide(*scene, object->getEntityId(), Vec3(x, y, z))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_game_shell_get_state(int* out_screen, int* out_ending, float* out_blend) {
  if (out_screen == nullptr || out_ending == nullptr || out_blend == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const GameShell& shell = GameShell::instance();
  *out_screen = static_cast<int>(shell.screen());
  *out_ending = shell.endingActive() ? 1 : 0;
  *out_blend = shell.endingBlend();
  return BLUNDER_ENGINE_OK;
}

int blunder_game_shell_command(int op, float dt) {
  GameShell& shell = GameShell::instance();
  if (op == 1) {
    shell.triggerEnding();
    return BLUNDER_ENGINE_OK;
  }
  if (op == 0) {
    shell.advanceEnding(dt);
    return BLUNDER_ENGINE_OK;
  }
  return BLUNDER_ENGINE_ERROR;
}

int blunder_object_get_bone_world_transform(BlunderObjectId id,
                                            const char* bone_name,
                                            float* out_pos_3,
                                            float* out_rot_4) {
  if (bone_name == nullptr || bone_name[0] == '\0') {
    return BLUNDER_ENGINE_ERROR;
  }
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  Skeleton* skeleton = object->getSkeleton();
  if (skeleton == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const int bone_index = skeleton->findBoneIndex(eastl::string(bone_name));
  if (bone_index < 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  const Mat4 obj_world = scene->getWorldMatrix(object->getEntityId());
  const Mat4 bone_local =
      skeleton->getBoneGlobalPoseMatrix(static_cast<size_t>(bone_index));
  const Mat4 bone_world = obj_world * bone_local;
  if (out_pos_3 != nullptr) {
    out_pos_3[0] = bone_world[3].x;
    out_pos_3[1] = bone_world[3].y;
    out_pos_3[2] = bone_world[3].z;
  }
  if (out_rot_4 != nullptr) {
    const Vec3 sx_v(bone_world[0]);
    const Vec3 sy_v(bone_world[1]);
    const Vec3 sz_v(bone_world[2]);
    const float sx = std::max(glm::length(sx_v), 1e-6f);
    const float sy = std::max(glm::length(sy_v), 1e-6f);
    const float sz = std::max(glm::length(sz_v), 1e-6f);
    const Mat3 rot_m(sx_v / sx, sy_v / sy, sz_v / sz);
    const Quat q = glm::normalize(glm::quat_cast(rot_m));
    out_rot_4[0] = q.x;
    out_rot_4[1] = q.y;
    out_rot_4[2] = q.z;
    out_rot_4[3] = q.w;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_object_get_bone_world_rest_transform(BlunderObjectId id,
                                                 const char* bone_name,
                                                 float* out_pos_3,
                                                 float* out_rot_4) {
  if (bone_name == nullptr || bone_name[0] == '\0') {
    return BLUNDER_ENGINE_ERROR;
  }
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  Skeleton* skeleton = object->getSkeleton();
  if (skeleton == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const int bone_index = skeleton->findBoneIndex(eastl::string(bone_name));
  if (bone_index < 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  const Mat4 obj_world = scene->getWorldMatrix(object->getEntityId());
  const Mat4 bone_local =
      skeleton->getBoneGlobalRestMatrix(static_cast<size_t>(bone_index));
  const Mat4 bone_world = obj_world * bone_local;
  if (out_pos_3 != nullptr) {
    out_pos_3[0] = bone_world[3].x;
    out_pos_3[1] = bone_world[3].y;
    out_pos_3[2] = bone_world[3].z;
  }
  if (out_rot_4 != nullptr) {
    const Vec3 sx_v(bone_world[0]);
    const Vec3 sy_v(bone_world[1]);
    const Vec3 sz_v(bone_world[2]);
    const float sx = std::max(glm::length(sx_v), 1e-6f);
    const float sy = std::max(glm::length(sy_v), 1e-6f);
    const float sz = std::max(glm::length(sz_v), 1e-6f);
    const Mat3 rot_m(sx_v / sx, sy_v / sy, sz_v / sz);
    const Quat q = glm::normalize(glm::quat_cast(rot_m));
    out_rot_4[0] = q.x;
    out_rot_4[1] = q.y;
    out_rot_4[2] = q.z;
    out_rot_4[3] = q.w;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_cycle_debug_override(char* out_name, int name_cap,
                                        float* out_fov_degrees) {
  SceneInstance* scene = activeScene();
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  eastl::vector<EntityId> cams;
  scene->forEachCamera([&](EntityId entity_id, const CameraComponent&) {
    if (scene->isActiveInHierarchy(entity_id)) {
      cams.push_back(entity_id);
    }
  });
  if (cams.empty()) {
    return BLUNDER_ENGINE_ERROR;
  }
  eastl::sort(cams.begin(), cams.end(), [](EntityId a, EntityId b) {
    return entitySlotIndex(a) < entitySlotIndex(b);
  });
  const EntityId current = getDebugCameraOverrideEntityId();
  size_t next_idx = 0;
  bool found = false;
  if (isValid(current)) {
    for (size_t i = 0; i < cams.size(); ++i) {
      if (cams[i] == current) {
        next_idx = (i + 1) % cams.size();
        found = true;
        break;
      }
    }
  }
  if (!found) {
    // Advance past the currently active `is_main` camera on first F7 press.
    for (size_t i = 0; i < cams.size(); ++i) {
      if (const CameraComponent* c = scene->getCamera(cams[i]);
          c != nullptr && c->is_main) {
        next_idx = (i + 1) % cams.size();
        break;
      }
    }
  }
  const EntityId chosen = cams[next_idx];
  setDebugCameraOverrideEntityId(chosen);
  if (const Entity* entity = scene->getEntity(chosen)) {
    copyCString(entity->getName(), out_name, name_cap);
  } else {
    copyCString(eastl::string(), out_name, name_cap);
  }
  if (out_fov_degrees != nullptr) {
    const CameraComponent* c = scene->getCamera(chosen);
    *out_fov_degrees = c != nullptr ? c->vertical_fov_degrees : 45.0f;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_get_debug_override(int* out_active, char* out_name,
                                      int name_cap, float* out_fov_degrees) {
  const EntityId id = getDebugCameraOverrideEntityId();
  SceneInstance* scene = activeScene();
  const bool active = isValid(id) && scene != nullptr &&
                      scene->isActiveInHierarchy(id) &&
                      scene->getCamera(id) != nullptr;
  if (out_active != nullptr) {
    *out_active = active ? 1 : 0;
  }
  if (active) {
    if (const Entity* entity = scene->getEntity(id)) {
      copyCString(entity->getName(), out_name, name_cap);
    } else {
      copyCString(eastl::string(), out_name, name_cap);
    }
    if (out_fov_degrees != nullptr) {
      *out_fov_degrees = scene->getCamera(id)->vertical_fov_degrees;
    }
  } else {
    copyCString(eastl::string(), out_name, name_cap);
    if (out_fov_degrees != nullptr) {
      *out_fov_degrees = 0.0f;
    }
  }
  return BLUNDER_ENGINE_OK;
}
