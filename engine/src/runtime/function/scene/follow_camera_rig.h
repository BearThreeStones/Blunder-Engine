#pragma once

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "runtime/core/math/coordinate_system.h"
#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/camera_follow_component.h"

namespace Blunder {

struct FollowCameraPose final {
  Vec3 eye{0.0f};
  Quat rotation{glm::identity<Quat>()};
  Vec3 look_at{0.0f};
  float fov_degrees{42.0f};
  float dof_near_distance{5.25f};
  float zoom_factor{0.0f};
  float arm_length{8.625f};
};

inline float followRemapClamped(float value, float in_a, float in_b, float out_a,
                                float out_b) {
  if (std::fabs(in_b - in_a) < 1e-8f) {
    return out_a;
  }
  const float t = std::clamp((value - in_a) / (in_b - in_a), 0.0f, 1.0f);
  return out_a + (out_b - out_a) * t;
}

inline Vec3 followLerp(const Vec3& a, const Vec3& b, float t) {
  return a + (b - a) * t;
}

/// 0 = hard follow, 1 = lagged/spring. Godot lerp vs Unreal CameraLag vs
/// Cinemachine Transposer damping.
inline Vec3 hybridFollow(const Vec3& hard, const Vec3& lagged, float blend) {
  return followLerp(hard, lagged, std::clamp(blend, 0.0f, 1.0f));
}

inline float followSmoothAlpha(float smoothing, float dt) {
  return std::clamp(smoothing * std::max(dt, 0.0f), 0.0f, 1.0f);
}

/// Leash-length zoom factor. Distance value only — not a leash gameplay mode.
inline float leashZoomFactor(float leash_length, float zoom_out_threshold,
                             float max_leash_length) {
  return followRemapClamped(leash_length, zoom_out_threshold, max_leash_length, 0.0f,
                            1.0f);
}

inline float magnetPullFactor(float distance, float radius) {
  if (radius <= 1e-6f) {
    return 0.0f;
  }
  return followRemapClamped(distance / radius, 1.0f, 0.75f, 0.0f, 0.8f);
}

inline Vec3 applyMagnetLookAt(const Vec3& look_at, const CameraMagnetZoneState& zone,
                              const Vec3& subject) {
  if (!zone.enabled) {
    return look_at;
  }
  const Vec3 center(zone.center.x, zone.center.y, 0.0f);
  const Vec3 subject_flat(subject.x, subject.y, 0.0f);
  const float factor = magnetPullFactor(glm::length(center - subject_flat), zone.radius);
  return followLerp(look_at, zone.interest, factor * zone.position_override);
}

inline float applyMagnetZoom(float zoom, const CameraMagnetZoneState& zone,
                             const Vec3& subject) {
  if (!zone.enabled) {
    return zoom;
  }
  const Vec3 center(zone.center.x, zone.center.y, 0.0f);
  const Vec3 subject_flat(subject.x, subject.y, 0.0f);
  const float factor = magnetPullFactor(glm::length(center - subject_flat), zone.radius);
  return zoom + (factor - zoom) * std::clamp(zone.zoom_override, 0.0f, 1.0f);
}

/// Godot CameraAttributesPractical near DOF: farther subjects push near-blur out.
inline float evaluateDofNearDistance(float camera_to_subject) {
  const float factor = followRemapClamped(camera_to_subject, 6.0f, 12.0f, 0.0f, 1.0f);
  return 5.25f + (8.5f - 5.25f) * factor;
}

/// Unreal/Godot SpringArm: boom behind world -Y, pitched up +Z.
inline Vec3 springArmEye(const Vec3& look_at, float arm_length, float pitch_radians) {
  const float horizontal = arm_length * std::cos(pitch_radians);
  const float height = arm_length * std::sin(pitch_radians);
  return look_at + Vec3(0.0f, -horizontal, height);
}

/// Play camera looks along local -Z, image up local +Y (play_camera_resolve).
inline Quat lookRotationNegZ(const Vec3& eye, const Vec3& target) {
  Vec3 look = target - eye;
  const float len = glm::length(look);
  if (len < 1e-8f) {
    return glm::identity<Quat>();
  }
  look /= len;
  Vec3 up = kWorldUp;
  if (std::fabs(glm::dot(look, up)) > 0.95f) {
    up = kWorldRight;
  }
  const Vec3 axis_x = glm::normalize(glm::cross(look, up));
  const Vec3 axis_z = -look;
  const Vec3 axis_y = glm::cross(axis_z, axis_x);
  Mat3 basis(1.0f);
  basis[0] = axis_x;
  basis[1] = axis_y;
  basis[2] = axis_z;
  return glm::normalize(glm::quat_cast(basis));
}

inline Vec3 characterLookAt(const Vec3& primary, bool has_secondary, const Vec3& secondary,
                            float zoom_factor, float close_share, float far_share) {
  if (!has_secondary) {
    return primary;
  }
  const float share = close_share + (far_share - close_share) * zoom_factor;
  return followLerp(secondary, primary, share);
}

inline FollowCameraPose stepFollowCamera(CameraFollowComponent& follow,
                                         const Vec3& primary, bool has_secondary,
                                         const Vec3& secondary, float dt) {
  sanitizeCameraFollowComponent(follow);

  float leash = follow.leash_length;
  if (!follow.leash_length_override && has_secondary) {
    leash = glm::length(primary - secondary);
  }

  float zoom = leashZoomFactor(leash, follow.zoom_out_threshold, follow.max_leash_length);
  Vec3 look_at =
      characterLookAt(primary, has_secondary, secondary, zoom, follow.close_share,
                      follow.far_share);
  look_at = applyMagnetLookAt(look_at, follow.magnet, primary);
  zoom = applyMagnetZoom(zoom, follow.magnet, primary);

  const bool action = follow.mode == CameraFollowMode::Action;
  const float hybrid = action ? 0.0f : follow.hybrid_blend;
  if (!follow.lag_initialized || action) {
    follow.lagged_look_at = look_at;
    follow.lagged_zoom = zoom;
    follow.lag_initialized = true;
  } else {
    const float alpha = followSmoothAlpha(follow.smoothing, dt);
    follow.lagged_look_at = followLerp(follow.lagged_look_at, look_at, alpha);
    follow.lagged_zoom = follow.lagged_zoom + (zoom - follow.lagged_zoom) * alpha;
  }

  const Vec3 framed = hybridFollow(look_at, follow.lagged_look_at, hybrid);
  const float framed_zoom = follow.lagged_zoom + (zoom - follow.lagged_zoom) * (1.0f - hybrid);

  float arm = follow.near_arm_length +
              (follow.far_arm_length - follow.near_arm_length) * framed_zoom;
  const float pitch = glm::radians(
      follow.near_pitch_degrees +
      (follow.far_pitch_degrees - follow.near_pitch_degrees) * framed_zoom);
  const float fov =
      follow.near_fov_degrees +
      (follow.far_fov_degrees - follow.near_fov_degrees) * framed_zoom;

  Vec3 aim = framed;
  aim.z += follow.look_height;

  if (has_secondary) {
    // Horizontal reach misses a kid who is closer to the camera: they land
    // on the bottom edge while the dog stays centered. Grow the arm until
    // both bodies sit inside the frame, including a docked 4:3 view.
    const float half_v = glm::radians(fov) * 0.5f;
    const float half_h = std::atan(std::tan(half_v) * (4.0f / 3.0f));
    const float limit_v = half_v * 0.72f;
    const float limit_h = half_h * 0.72f;
    auto inside = [&](float arm_try, const Vec3& world) {
      const Vec3 eye_try = springArmEye(aim, arm_try, pitch);
      const Quat rot = lookRotationNegZ(eye_try, aim);
      const Mat3 basis = glm::mat3_cast(rot);
      const Vec3 to = world - eye_try;
      const float depth = glm::dot(to, -basis[2]);
      if (depth < 0.25f) {
        return false;
      }
      const float ax = std::atan(std::fabs(glm::dot(to, basis[0])) / depth);
      const float ay = std::atan(std::fabs(glm::dot(to, basis[1])) / depth);
      return ax <= limit_h && ay <= limit_v;
    };
    auto framed_ok = [&](float arm_try) {
      const Vec3 up(0.0f, 0.0f, 1.1f);
      return inside(arm_try, primary) && inside(arm_try, primary + up) &&
             inside(arm_try, secondary) && inside(arm_try, secondary + up);
    };
    for (int grow = 0; grow < 10 && !framed_ok(arm); ++grow) {
      arm *= 1.2f;
    }
    arm = std::min(arm, 48.0f);
  }

  Vec3 eye = springArmEye(aim, arm, pitch);

  if (!action && (follow.mode == CameraFollowMode::Pan ||
                  follow.mode == CameraFollowMode::Follow)) {
    const Quat basis_rot = lookRotationNegZ(eye, aim);
    const Mat3 basis = glm::mat3_cast(basis_rot);
    const Vec3 pan =
        (basis[0] * follow.pan_input.x + basis[1] * follow.pan_input.y) * follow.pan_limit;
    eye += pan;
    aim += pan;
  }

  FollowCameraPose pose;
  pose.eye = eye;
  pose.look_at = aim;
  pose.rotation = lookRotationNegZ(eye, aim);
  pose.fov_degrees = fov;
  pose.zoom_factor = framed_zoom;
  pose.arm_length = arm;
  pose.dof_near_distance = evaluateDofNearDistance(glm::length(eye - aim));
  return pose;
}

}  // namespace Blunder
