#pragma once

#include "EASTL/string.h"

#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/entity_id.h"

#include <algorithm>
#include <cstdint>

namespace Blunder {

/// Play-mode follow rig. Godot GameCamera FOLLOW / DIRECTED, Unity Cinemachine
/// Body+Aim mix, Unreal SpringArm TargetArmLength + CameraLag.
enum class CameraFollowMode : uint8_t {
  Follow = 0,
  Action = 1,
  Pan = 2,
};

struct CameraMagnetZoneState final {
  bool enabled{false};
  Vec3 center{0.0f};
  float radius{4.0f};
  Vec3 interest{0.0f};
  float position_override{0.8f};
  float zoom_override{0.5f};
};

struct CameraFollowComponent final {
  bool enabled{true};
  /// 0 = hard follow (Unreal lag off). 1 = lagged/spring (Godot lerp / Cinemachine
  /// damping / Unreal CameraLag).
  float hybrid_blend{1.0f};
  float smoothing{3.0f};
  float near_arm_length{8.625f};
  float far_arm_length{12.9375f};
  float near_pitch_degrees{40.0f};
  float far_pitch_degrees{52.0f};
  float near_fov_degrees{42.0f};
  float far_fov_degrees{38.0f};
  float look_height{0.55f};
  float zoom_out_threshold{2.0f};
  /// Share reaches far_share at this separation. Walk leash max is 6 m.
  float max_leash_length{6.0f};
  float close_share{0.4f};
  float far_share{1.2f};
  float pan_limit{0.5f};
  bool dof_enabled{true};
  float dof_transition{2.0f};
  float dof_amount{0.55f};
  CameraFollowMode mode{CameraFollowMode::Follow};
  eastl::string primary_group;
  eastl::string secondary_group;

  EntityId primary_entity{k_invalid_entity_id};
  EntityId secondary_entity{k_invalid_entity_id};
  float leash_length{0.0f};
  bool leash_length_override{false};
  Vec2 pan_input{0.0f, 0.0f};
  CameraMagnetZoneState magnet{};

  Vec3 lagged_look_at{0.0f};
  float lagged_zoom{0.0f};
  bool lag_initialized{false};
};

inline void sanitizeCameraFollowComponent(CameraFollowComponent& follow) {
  follow.hybrid_blend = std::clamp(follow.hybrid_blend, 0.0f, 1.0f);
  follow.smoothing = std::max(follow.smoothing, 0.0f);
  follow.near_arm_length = std::max(follow.near_arm_length, 0.05f);
  follow.far_arm_length = std::max(follow.far_arm_length, 0.05f);
  follow.near_pitch_degrees = std::clamp(follow.near_pitch_degrees, -89.0f, 89.0f);
  follow.far_pitch_degrees = std::clamp(follow.far_pitch_degrees, -89.0f, 89.0f);
  follow.near_fov_degrees = std::clamp(follow.near_fov_degrees, 1.0f, 170.0f);
  follow.far_fov_degrees = std::clamp(follow.far_fov_degrees, 1.0f, 170.0f);
  follow.zoom_out_threshold = std::max(follow.zoom_out_threshold, 0.0f);
  follow.max_leash_length = std::max(follow.max_leash_length, follow.zoom_out_threshold);
  follow.pan_limit = std::max(follow.pan_limit, 0.0f);
  follow.dof_transition = std::max(follow.dof_transition, 1e-3f);
  follow.dof_amount = std::clamp(follow.dof_amount, 0.0f, 1.0f);
  follow.leash_length = std::max(follow.leash_length, 0.0f);
  follow.magnet.radius = std::max(follow.magnet.radius, 1e-3f);
  follow.magnet.position_override = std::clamp(follow.magnet.position_override, 0.0f, 1.0f);
  follow.magnet.zoom_override = std::clamp(follow.magnet.zoom_override, 0.0f, 1.5f);
  follow.pan_input.x = std::clamp(follow.pan_input.x, -1.0f, 1.0f);
  follow.pan_input.y = std::clamp(follow.pan_input.y, -1.0f, 1.0f);
  if (follow.mode != CameraFollowMode::Follow && follow.mode != CameraFollowMode::Action &&
      follow.mode != CameraFollowMode::Pan) {
    follow.mode = CameraFollowMode::Follow;
  }
}

inline const char* cameraFollowModeJson(CameraFollowMode mode) {
  switch (mode) {
    case CameraFollowMode::Action:
      return "action";
    case CameraFollowMode::Pan:
      return "pan";
    case CameraFollowMode::Follow:
    default:
      return "follow";
  }
}

inline bool cameraFollowModeFromJson(const eastl::string& text, CameraFollowMode& out) {
  if (text == "action") {
    out = CameraFollowMode::Action;
    return true;
  }
  if (text == "pan") {
    out = CameraFollowMode::Pan;
    return true;
  }
  if (text == "follow") {
    out = CameraFollowMode::Follow;
    return true;
  }
  return false;
}

}  // namespace Blunder
