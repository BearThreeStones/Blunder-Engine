#include "runtime/function/scene/playtest_status.h"

#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/camera_follow_component.h"
#include "runtime/function/scene/leash_apply.h"
#include "runtime/function/scene/leash_component.h"
#include "runtime/function/scene/scene_instance.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace Blunder {

namespace {

constexpr int kNoteCap = 180;

char g_note[kNoteCap] = {};

struct SpeedSample {
  EntityId id{k_invalid_entity_id};
  Vec3 pos{0.0f};
  bool init{false};
};

float horizontalSpeed(SpeedSample& sample, EntityId id, const Vec3& pos, float dt) {
  float speed = 0.0f;
  if (sample.init && sample.id == id && dt > 1e-4f) {
    const float dx = pos.x - sample.pos.x;
    const float dy = pos.y - sample.pos.y;
    speed = std::sqrt(dx * dx + dy * dy) / dt;
    speed = std::min(speed, 20.0f);
  }
  sample.id = id;
  sample.pos = pos;
  sample.init = true;
  return speed;
}

bool findGroupMember(const SceneInstance& scene, const char* group, EntityId& out_id,
                     Vec3& out_pos) {
  bool found = false;
  scene.forEachEntity([&](EntityId id, const Entity&) {
    if (found || !scene.isActiveInHierarchy(id) || !scene.isInGroup(id, group)) {
      return;
    }
    out_id = id;
    out_pos = Vec3(scene.getWorldMatrix(id)[3]);
    found = true;
  });
  return found;
}

int countSnappedPivots(const LeashComponent& leash) {
  int count = 0;
  for (EntityId id : leash.snapped) {
    if (isValid(id)) {
      ++count;
    }
  }
  return count;
}

const char* terrainLabel(TerrainKind kind) {
  switch (kind) {
    case TerrainKind::Ice:
      return "Ice";
    case TerrainKind::Snow:
      return "Snow";
    case TerrainKind::None:
    default:
      return "Gnd";
  }
}

#if defined(_WIN32)
bool asyncDown(int vk) {
  return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

void cycleCameraMode(SceneInstance& scene) {
  scene.forEachCameraFollow([&](EntityId, CameraFollowComponent& follow) {
    switch (follow.mode) {
      case CameraFollowMode::Follow:
        follow.mode = CameraFollowMode::Action;
        break;
      case CameraFollowMode::Action:
        follow.mode = CameraFollowMode::Pan;
        break;
      case CameraFollowMode::Pan:
      default:
        follow.mode = CameraFollowMode::Follow;
        break;
    }
  });
}

void toggleDof(SceneInstance& scene) {
  scene.forEachCameraFollow([&](EntityId id, CameraFollowComponent& follow) {
    follow.dof_enabled = !follow.dof_enabled;
    if (CameraComponent* camera = scene.getCamera(id)) {
      camera->dof_enabled = follow.dof_enabled;
    }
  });
}
#endif

}  // namespace

eastl::string formatPlaytestStatus(const PlaytestNumbers& numbers) {
  const char* rope = "slack";
  if (numbers.dragging) {
    rope = "drag";
  } else if (numbers.pull > 0.05f) {
    rope = "pull";
  }
  char buf[192];
  std::snprintf(
      buf, sizeof(buf),
      "%s d%.1f k%.1f L%.1f/%.0f s%.1f %s p%d | %s dof%d mag%d",
      numbers.terrain != nullptr ? numbers.terrain : "Gnd", numbers.dog_speed,
      numbers.kid_speed, numbers.leash_len, numbers.leash_max, numbers.stamina, rope,
      numbers.pivots, numbers.has_cam && numbers.cam_mode != nullptr ? numbers.cam_mode : "-",
      numbers.dof ? 1 : 0, numbers.magnet ? 1 : 0);
  return eastl::string(buf);
}

void setPlaytestNote(const char* text) {
  if (text == nullptr) {
    g_note[0] = '\0';
    return;
  }
  std::snprintf(g_note, sizeof(g_note), "%s", text);
}

const char* playtestNote() { return g_note; }

eastl::string collectPlaytestStatus(SceneInstance& scene, float dt) {
  static SpeedSample dog_sample;
  static SpeedSample kid_sample;

  PlaytestNumbers numbers{};
  EntityId dog_id = k_invalid_entity_id;
  EntityId kid_id = k_invalid_entity_id;
  Vec3 dog{0.0f};
  Vec3 kid{0.0f};
  bool has_dog = false;
  bool has_kid = false;

  scene.forEachLeash([&](EntityId, const LeashComponent& leash) {
    if (!leash.enabled || numbers.has_leash) {
      return;
    }
    numbers.has_leash = true;
    numbers.leash_len = leash.path_length;
    numbers.leash_max = leash.max_length;
    numbers.stamina = leash.stamina;
    numbers.pull = leash.pull_factor;
    numbers.dragging = leash.dragging;
    numbers.pivots = countSnappedPivots(leash);
    if (isValid(leash.dog_entity)) {
      dog_id = leash.dog_entity;
      dog = Vec3(scene.getWorldMatrix(dog_id)[3]);
      has_dog = scene.getEntity(dog_id) != nullptr;
    }
    if (isValid(leash.handler_entity)) {
      kid_id = leash.handler_entity;
      kid = Vec3(scene.getWorldMatrix(kid_id)[3]);
      has_kid = scene.getEntity(kid_id) != nullptr;
    }
  });

  if (!has_dog) {
    has_dog = findGroupMember(scene, "Chocomel", dog_id, dog);
  }
  if (!has_kid) {
    has_kid = findGroupMember(scene, "Pinda", kid_id, kid);
  }
  if (has_dog) {
    numbers.dog_speed = horizontalSpeed(dog_sample, dog_id, dog, dt);
    numbers.terrain = terrainLabel(probeTerrain(scene, dog));
  }
  if (has_kid) {
    numbers.kid_speed = horizontalSpeed(kid_sample, kid_id, kid, dt);
  }

  scene.forEachCameraFollow([&](EntityId, const CameraFollowComponent& follow) {
    if (!follow.enabled || numbers.has_cam) {
      return;
    }
    numbers.has_cam = true;
    numbers.cam_mode = cameraFollowModeJson(follow.mode);
    numbers.dof = follow.dof_enabled;
    numbers.magnet = follow.magnet.enabled;
  });
  return formatPlaytestStatus(numbers);
}

void pollPlaytestHotkeys(SceneInstance& scene, bool focused) {
#if defined(_WIN32)
  static bool debug_draw_ready = false;
  if (!debug_draw_ready) {
    debug_draw_ready = true;
    DebugDraw::setInGameEnabled(true);
  }

  static bool was_f6 = false;
  static bool was_f7 = false;
  static bool was_f8 = false;
  const bool f6 = asyncDown(VK_F6);
  const bool f7 = asyncDown(VK_F7);
  const bool f8 = asyncDown(VK_F8);
  if (focused && f6 && !was_f6) {
    cycleCameraMode(scene);
  }
  if (focused && f7 && !was_f7) {
    toggleDof(scene);
  }
  if (focused && f8 && !was_f8) {
    DebugDraw::setInGameEnabled(!DebugDraw::inGameEnabled());
  }
  was_f6 = f6;
  was_f7 = f7;
  was_f8 = f8;
#else
  (void)scene;
  (void)focused;
#endif
}

}  // namespace Blunder
