#pragma once

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include "EASTL/span.h"

#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/scene/camera_follow_component.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/play_camera_resolve.h"
#include "runtime/function/scene/scene_instance.h"

namespace Blunder {

struct CameraPreviewTargetResult {
  bool ok{false};
  EntityId entity_id{k_invalid_entity_id};
};

/// Primary if it has a Camera; else first selected entity that has a Camera.
/// Empty selection or no Camera in selection → ok=false.
inline CameraPreviewTargetResult resolveCameraPreviewTarget(
    const SceneInstance& scene, EntityId primary_id,
    eastl::span<const EntityId> selected_ids) {
  CameraPreviewTargetResult result{};
  if (selected_ids.empty()) {
    return result;
  }
  auto has_camera = [&](EntityId id) {
    return id != k_invalid_entity_id && !scene.isTombstoned(id) &&
           scene.getCamera(id) != nullptr;
  };
  if (has_camera(primary_id)) {
    result.ok = true;
    result.entity_id = primary_id;
    return result;
  }
  for (EntityId id : selected_ids) {
    if (has_camera(id)) {
      result.ok = true;
      result.entity_id = id;
      return result;
    }
  }
  return result;
}

/// Evaluates an enabled scene-authored CameraFollowComponent into a Z-up camera
/// world matrix (look along local -Z, image up local +Y) and vertical FOV,
/// matching the runtime CameraRig follow-pose math for Edit Mode preview.
/// Returns false when follow is disabled or no active primary target exists.
inline bool resolveCameraFollowPreviewPose(const SceneInstance& scene,
                                           const CameraFollowComponent& follow,
                                           Mat4& out_world,
                                           float& out_vertical_fov_degrees,
                                           Vec3* out_aim = nullptr) {
  if (!follow.enabled || follow.primary_group.empty()) {
    return false;
  }

  EntityId primary_id = k_invalid_entity_id;
  EntityId secondary_id = k_invalid_entity_id;
  const bool need_secondary = !follow.secondary_group.empty();
  const size_t entity_count = scene.getEntityCount();
  for (size_t i = 0; i < entity_count; ++i) {
    const EntityId id = scene.getEntityIdAtIndex(i);
    if (!scene.isActiveInHierarchy(id)) {
      continue;
    }
    const Entity* entity = scene.getEntity(id);
    if (entity == nullptr) {
      continue;
    }
    if (!isValid(primary_id) && entity->isInGroup(follow.primary_group)) {
      primary_id = id;
    }
    if (need_secondary && !isValid(secondary_id) &&
        entity->isInGroup(follow.secondary_group)) {
      secondary_id = id;
    }
    if (isValid(primary_id) && (!need_secondary || isValid(secondary_id))) {
      break;
    }
  }
  if (!isValid(primary_id)) {
    return false;
  }

  const Vec3 primary_pos = Vec3(scene.getWorldMatrix(primary_id)[3]);
  float zoom = 0.0f;
  Vec3 look = primary_pos;
  if (isValid(secondary_id)) {
    const Vec3 secondary_pos = Vec3(scene.getWorldMatrix(secondary_id)[3]);
    const float separation = glm::length(primary_pos - secondary_pos);
    const float span = follow.max_tether_length - follow.zoom_out_threshold;
    if (span > 1e-6f) {
      zoom = std::clamp((separation - follow.zoom_out_threshold) / span, 0.0f, 1.0f);
    }
    const float share =
        follow.close_share + (follow.far_share - follow.close_share) * zoom;
    look = glm::mix(secondary_pos, primary_pos, share);
  }

  float arm = follow.near_arm_length +
              (follow.far_arm_length - follow.near_arm_length) * zoom;
  float pitch_deg = follow.near_pitch_degrees +
                    (follow.far_pitch_degrees - follow.near_pitch_degrees) * zoom;
  float fov_deg = follow.near_fov + (follow.far_fov - follow.near_fov) * zoom;
  if (follow.mode == "action") {
    arm *= 0.72f;
    pitch_deg = std::max(20.0f, pitch_deg - 7.0f);
    fov_deg = follow.near_fov + 4.0f;
  } else if (follow.mode == "pan") {
    arm *= 1.35f;
    pitch_deg = std::min(75.0f, pitch_deg + 8.0f);
    fov_deg = follow.far_fov + 4.0f;
  }

  const float pitch_rad = glm::radians(pitch_deg);
  const Vec3 aim(look.x, look.y, look.z + follow.look_height);
  const float horizontal = arm * std::cos(pitch_rad);
  const float height = arm * std::sin(pitch_rad);
  const Vec3 eye(aim.x, aim.y - horizontal, aim.z + height);

  const Vec3 to_aim = aim - eye;
  const float to_aim_len = glm::length(to_aim);
  if (to_aim_len <= 1e-8f) {
    return false;
  }
  const Vec3 look_dir = to_aim / to_aim_len;
  Vec3 up = kWorldUp;
  if (std::fabs(glm::dot(look_dir, up)) > 0.95f) {
    up = kWorldRight;
  }
  const Vec3 axis_x = glm::normalize(glm::cross(look_dir, up));
  const Vec3 axis_z = -look_dir;
  const Vec3 axis_y = glm::cross(axis_z, axis_x);

  Mat4 world(1.0f);
  world[0] = Vec4(axis_x, 0.0f);
  world[1] = Vec4(axis_y, 0.0f);
  world[2] = Vec4(axis_z, 0.0f);
  world[3] = Vec4(eye, 1.0f);
  out_world = world;
  out_vertical_fov_degrees = std::clamp(fov_deg, 1.0f, 170.0f);
  if (out_aim != nullptr) {
    *out_aim = aim;
  }
  return true;
}

/// Resolves an initial free Editor Viewport look-at pose from the scene's
/// authored main camera (evaluating an enabled CameraFollowComponent when
/// present). Returns false when the scene has no active authored camera so the
/// caller falls back to world-AABB framing.
inline bool resolveEditorInitialCameraLookAt(const SceneInstance& scene,
                                             float aspect, Vec3& out_eye,
                                             Vec3& out_target) {
  const ResolvedPlayCamera cam = resolvePlayCameraFromScene(scene, aspect);
  if (!cam.ok) {
    return false;
  }
  if (const CameraFollowComponent* follow = scene.getCameraFollow(cam.entity_id);
      follow != nullptr) {
    Mat4 follow_world(1.0f);
    float follow_fov = 45.0f;
    Vec3 follow_aim(0.0f);
    if (resolveCameraFollowPreviewPose(scene, *follow, follow_world, follow_fov,
                                       &follow_aim)) {
      const Vec3 follow_eye = Vec3(follow_world[3]);
      if (glm::length(follow_aim - follow_eye) > 1e-4f) {
        out_eye = follow_eye;
        out_target = follow_aim;
        return true;
      }
    }
  }

  const float forward_len = glm::length(cam.forward);
  if (forward_len <= 1e-6f) {
    return false;
  }
  const Vec3 forward = cam.forward / forward_len;
  float focus_distance = 10.0f;
  if (forward.z < -0.05f && cam.position.z > 0.0f) {
    const float ground_t = -cam.position.z / forward.z;
    focus_distance = std::clamp(ground_t, 3.0f, 25.0f);
  }
  out_eye = cam.position;
  out_target = cam.position + forward * focus_distance;
  return true;
}

inline ResolvedPlayCamera buildCameraPreviewMatrices(const SceneInstance& scene,
                                                     EntityId entity_id,
                                                     float aspect) {
  ResolvedPlayCamera empty{};
  const CameraComponent* cam = scene.getCamera(entity_id);
  if (cam == nullptr || scene.isTombstoned(entity_id)) {
    return empty;
  }
  PlayCameraResolveInput input{};
  input.entity_id = entity_id;
  input.world = scene.getWorldMatrix(entity_id);
  input.camera = *cam;
  if (const CameraFollowComponent* follow = scene.getCameraFollow(entity_id);
      follow != nullptr) {
    Mat4 follow_world(1.0f);
    float follow_fov = input.camera.vertical_fov_degrees;
    if (resolveCameraFollowPreviewPose(scene, *follow, follow_world,
                                       follow_fov)) {
      input.world = follow_world;
      input.camera.vertical_fov_degrees = follow_fov;
    }
  }
  return resolvePlayCamera(&input, 1, aspect);
}

}  // namespace Blunder
