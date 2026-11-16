#include "runtime/core/reflection/engine_c_abi.h"

#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/scene/world_content_component.h"

#include <glm/gtc/matrix_inverse.hpp>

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

int blunder_line3d_set(BlunderObjectId id, int visible, float width, float r, float g,
                       float b, float a, int point_count, const float* xyz) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr || point_count < 0 || (point_count > 0 && xyz == nullptr)) {
    return BLUNDER_ENGINE_ERROR;
  }
  Line3DComponent line{};
  if (const Line3DComponent* existing = scene->getLine3D(object->getEntityId())) {
    line = *existing;
  }
  line.visible = visible != 0;
  line.width = width;
  line.color = Vec4(r, g, b, a);
  line.points.clear();
  line.points.reserve(static_cast<size_t>(point_count));
  for (int i = 0; i < point_count; ++i) {
    const float* p = xyz + static_cast<size_t>(i) * 3;
    line.points.push_back(Vec3(p[0], p[1], p[2]));
  }
  scene->setLine3D(object->getEntityId(), eastl::move(line));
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
