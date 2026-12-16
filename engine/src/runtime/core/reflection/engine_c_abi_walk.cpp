#include "runtime/core/reflection/engine_c_abi.h"

#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/line3d_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/scene/walk_drive.h"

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

}  // namespace

namespace Blunder {

namespace {
WalkDrive g_walk_drive{};
}  // namespace

WalkDrive currentWalkDrive() { return g_walk_drive; }

void setWalkDrive(const WalkDrive& drive) { g_walk_drive = drive; }

void clearWalkDrive() { g_walk_drive = WalkDrive{}; }

}  // namespace Blunder

extern "C" {

int blunder_walk_submit(const BlunderWalkDrive* drive) {
  if (drive == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  WalkDrive next{};
  next.active = true;
  next.dog_cap = drive->dog_cap;
  next.accel = drive->accel;
  next.turn_angle = drive->turn_angle;
  next.turn_full = drive->turn_full;
  next.walk_match = drive->walk_match;
  next.run_factor = drive->run_factor;
  next.move_gate = drive->move_gate;
  next.leash_max = drive->leash_max;
  next.sag_gone = drive->sag_gone;
  next.spring_power = drive->spring_power;
  next.kid_walk = drive->kid_walk;
  next.pull_start = drive->pull_start;
  next.pull_full = drive->pull_full;
  next.kid_pull_cap = drive->kid_pull_cap;
  next.slide_cap = drive->slide_cap;
  next.pull_back_past = drive->pull_back_past;
  next.yank_fall = drive->yank_fall;
  next.catch_up_distance = drive->catch_up_distance;
  next.catch_up_ramp = drive->catch_up_ramp;
  next.camera_close = drive->camera_close;
  next.camera_far = drive->camera_far;
  next.camera_zoom_near = drive->camera_zoom_near;
  next.camera_leash_max = drive->camera_leash_max;
  next.pose = drive->pose;
  next.ice = drive->ice;
  next.stick_x = drive->stick_x;
  next.stick_y = drive->stick_y;
  next.use_stick = drive->use_stick;
  next.stamina = drive->stamina;
  next.fallen = drive->fallen;
  next.use_stamina = drive->use_stamina;
  setWalkDrive(next);
  return BLUNDER_ENGINE_OK;
}

int blunder_line3d_set(BlunderObjectId id, int slot, int visible, float width,
                       float r, float g, float b, float a, int point_count,
                       const float* xyz) {
  if (slot < 0 || slot > 7 || (point_count > 0 && xyz == nullptr)) {
    return BLUNDER_ENGINE_ERROR;
  }
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const EntityId entity_id = object->getEntityId();
  Line3DComponent line{};
  if (const Line3DComponent* existing = scene->getLine3D(entity_id, slot)) {
    line = *existing;
  }
  line.visible = visible != 0;
  if (width > 0.0f) {
    line.width = width;
  }
  line.color = Vec4(r, g, b, a);
  if (point_count >= 0) {
    line.points.clear();
    line.points.reserve(static_cast<size_t>(point_count));
    for (int i = 0; i < point_count; ++i) {
      const float* p = xyz + static_cast<size_t>(i) * 3;
      line.points.push_back(Vec3(p[0], p[1], p[2]));
    }
  }
  scene->setLine3D(entity_id, slot, eastl::move(line));
  return BLUNDER_ENGINE_OK;
}

int blunder_line3d_path_length(BlunderObjectId id, int slot, float* out_length) {
  if (out_length == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_length = 0.0f;
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  SceneInstance* scene = sceneForObject(object);
  if (scene == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const Line3DComponent* line = scene->getLine3D(object->getEntityId(), slot);
  if (line == nullptr) {
    return BLUNDER_ENGINE_OK;
  }
  float length = 0.0f;
  for (size_t i = 0; i + 1 < line->points.size(); ++i) {
    length += glm::length(line->points[i + 1] - line->points[i]);
  }
  *out_length = length;
  return BLUNDER_ENGINE_OK;
}

}  // extern "C"
