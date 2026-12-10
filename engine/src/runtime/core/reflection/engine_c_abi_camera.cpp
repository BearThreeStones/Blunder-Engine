#include "runtime/core/reflection/engine_c_abi.h"

#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/camera_follow_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"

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

CameraFollowComponent* followForObject(Object* object, SceneInstance** out_scene,
                                       bool create) {
  SceneInstance* scene = sceneForObject(object);
  if (out_scene != nullptr) {
    *out_scene = scene;
  }
  if (scene == nullptr) {
    return nullptr;
  }
  const EntityId entity_id = object->getEntityId();
  CameraFollowComponent* follow = scene->getCameraFollow(entity_id);
  if (follow == nullptr && create) {
    scene->setCameraFollow(entity_id, CameraFollowComponent{});
    follow = scene->getCameraFollow(entity_id);
  }
  return follow;
}

EntityId entityIdFromObject(BlunderObjectId id) {
  if (id == 0) {
    return k_invalid_entity_id;
  }
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr || !object->hasEntity()) {
    return k_invalid_entity_id;
  }
  return object->getEntityId();
}

}  // namespace

extern "C" {

int blunder_object_has_camera_follow(BlunderObjectId id, int* out_value) {
  if (out_value == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_value = 0;
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = nullptr;
  if (followForObject(object, &scene, false) != nullptr) {
    *out_value = 1;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_follow_set_enabled(BlunderObjectId id, int enabled) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  CameraFollowComponent* follow = followForObject(object, nullptr, true);
  if (follow == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  follow->enabled = enabled != 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_follow_set_targets(BlunderObjectId id, BlunderObjectId primary,
                                      BlunderObjectId secondary) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  CameraFollowComponent* follow = followForObject(object, nullptr, true);
  if (follow == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  follow->primary_entity = entityIdFromObject(primary);
  follow->secondary_entity = entityIdFromObject(secondary);
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_follow_set_leash_length(BlunderObjectId id, float length) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  CameraFollowComponent* follow = followForObject(object, nullptr, true);
  if (follow == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  follow->leash_length = length;
  follow->leash_length_override = true;
  sanitizeCameraFollowComponent(*follow);
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_follow_set_hybrid_blend(BlunderObjectId id, float blend) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  CameraFollowComponent* follow = followForObject(object, nullptr, true);
  if (follow == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  follow->hybrid_blend = blend;
  sanitizeCameraFollowComponent(*follow);
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_follow_set_mode(BlunderObjectId id, int mode) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  CameraFollowComponent* follow = followForObject(object, nullptr, true);
  if (follow == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  follow->mode = static_cast<CameraFollowMode>(mode);
  sanitizeCameraFollowComponent(*follow);
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_follow_set_pan(BlunderObjectId id, float x, float y) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  CameraFollowComponent* follow = followForObject(object, nullptr, true);
  if (follow == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  follow->pan_input = Vec2(x, y);
  sanitizeCameraFollowComponent(*follow);
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_follow_set_magnet(BlunderObjectId id, int enabled, float cx,
                                     float cy, float cz, float radius, float ix,
                                     float iy, float iz, float position_override,
                                     float zoom_override) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  CameraFollowComponent* follow = followForObject(object, nullptr, true);
  if (follow == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  follow->magnet.enabled = enabled != 0;
  follow->magnet.center = Vec3(cx, cy, cz);
  follow->magnet.radius = radius;
  follow->magnet.interest = Vec3(ix, iy, iz);
  follow->magnet.position_override = position_override;
  follow->magnet.zoom_override = zoom_override;
  sanitizeCameraFollowComponent(*follow);
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_follow_set_framing(BlunderObjectId id, float close_share,
                                      float far_share, float zoom_out,
                                      float max_leash) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  CameraFollowComponent* follow = followForObject(object, nullptr, true);
  if (follow == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  follow->close_share = close_share;
  follow->far_share = far_share;
  follow->zoom_out_threshold = zoom_out;
  follow->max_leash_length = max_leash;
  sanitizeCameraFollowComponent(*follow);
  return BLUNDER_ENGINE_OK;
}

int blunder_camera_follow_set_dof_enabled(BlunderObjectId id, int enabled) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = nullptr;
  CameraFollowComponent* follow = followForObject(object, &scene, true);
  if (follow == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  follow->dof_enabled = enabled != 0;
  if (scene != nullptr && object != nullptr && object->hasEntity()) {
    if (CameraComponent* camera = scene->getCamera(object->getEntityId())) {
      camera->dof_enabled = follow->dof_enabled;
    }
  }
  return BLUNDER_ENGINE_OK;
}

}  // extern "C"
