#pragma once

#include <algorithm>

#include "EASTL/string.h"

namespace Blunder {

/// Scene-authored generic camera follow rig settings attached to a Camera entity.
struct CameraFollowComponent final {
  bool enabled{true};
  float hybrid_blend{1.0f};
  float smoothing{3.0f};
  float near_arm_length{8.625f};
  float far_arm_length{12.9375f};
  float near_pitch_degrees{40.0f};
  float far_pitch_degrees{52.0f};
  float near_fov{42.0f};
  float far_fov{38.0f};
  float look_height{0.55f};
  float zoom_out_threshold{2.0f};
  float max_tether_length{6.0f};
  float close_share{0.4f};
  float far_share{1.2f};
  float pan_limit{2.0f};
  bool dof_enabled{true};
  float dof_transition{2.0f};
  float dof_amount{0.55f};
  eastl::string mode{"follow"};
  eastl::string primary_group;
  eastl::string secondary_group;
};

inline void sanitizeCameraFollowComponent(CameraFollowComponent& follow) {
  follow.hybrid_blend = std::clamp(follow.hybrid_blend, 0.0f, 1.0f);
  follow.smoothing = std::max(follow.smoothing, 0.0f);
  follow.near_arm_length = std::max(follow.near_arm_length, 0.1f);
  follow.far_arm_length = std::max(follow.far_arm_length, follow.near_arm_length);
  follow.near_pitch_degrees = std::clamp(follow.near_pitch_degrees, 1.0f, 89.0f);
  follow.far_pitch_degrees = std::clamp(follow.far_pitch_degrees, 1.0f, 89.0f);
  follow.near_fov = std::clamp(follow.near_fov, 5.0f, 150.0f);
  follow.far_fov = std::clamp(follow.far_fov, 5.0f, 150.0f);
  follow.zoom_out_threshold = std::max(follow.zoom_out_threshold, 0.0f);
  follow.max_tether_length =
      std::max(follow.max_tether_length, follow.zoom_out_threshold + 0.01f);
  follow.pan_limit = std::max(follow.pan_limit, 0.0f);
  follow.dof_transition = std::max(follow.dof_transition, 0.01f);
  follow.dof_amount = std::clamp(follow.dof_amount, 0.0f, 1.0f);
  if (follow.mode != "follow" && follow.mode != "action" && follow.mode != "pan") {
    follow.mode = "follow";
  }
}

inline bool cameraFollowComponentsEqual(const CameraFollowComponent& a,
                                        const CameraFollowComponent& b) {
  return a.enabled == b.enabled && a.hybrid_blend == b.hybrid_blend &&
         a.smoothing == b.smoothing &&
         a.near_arm_length == b.near_arm_length &&
         a.far_arm_length == b.far_arm_length &&
         a.near_pitch_degrees == b.near_pitch_degrees &&
         a.far_pitch_degrees == b.far_pitch_degrees &&
         a.near_fov == b.near_fov && a.far_fov == b.far_fov &&
         a.look_height == b.look_height &&
         a.zoom_out_threshold == b.zoom_out_threshold &&
         a.max_tether_length == b.max_tether_length &&
         a.close_share == b.close_share && a.far_share == b.far_share &&
         a.pan_limit == b.pan_limit && a.dof_enabled == b.dof_enabled &&
         a.dof_transition == b.dof_transition &&
         a.dof_amount == b.dof_amount && a.mode == b.mode &&
         a.primary_group == b.primary_group &&
         a.secondary_group == b.secondary_group;
}

}  // namespace Blunder
