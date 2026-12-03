#pragma once

#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/render/overlay/debug_draw_geometry.h"
#include "runtime/function/scene/camera_follow_component.h"

namespace Blunder {

inline const Vec4 kFollowCameraDebugLeashColor{1.0f, 0.82f, 0.18f, 1.0f};
inline const Vec4 kFollowCameraDebugMagnetColor{0.92f, 0.28f, 0.85f, 1.0f};
inline constexpr int kFollowCameraDebugCircleSteps = 32;
inline constexpr float kFollowCameraDebugMinRadius = 1e-3f;
inline constexpr float kFollowCameraDebugWidthPx = 2.5f;

/// Length value only. Does not run follow math or mutate the Unique.
inline float followCameraDebugLeashRadius(const CameraFollowComponent& follow,
                                          const Vec3& primary,
                                          bool has_secondary,
                                          const Vec3& secondary) {
  if (follow.leash_length_override || !has_secondary) {
    return std::max(follow.leash_length, 0.0f);
  }
  return glm::length(primary - secondary);
}

/// Leash: XY circle at the follow target plus a line to the camera.
/// Magnet: sphere rings at magnet.center when enabled.
inline void submitFollowCameraDebugDraw(const Vec3& target, const Vec3& camera,
                                        float leash_radius, bool draw_leash,
                                        const CameraMagnetZoneState& magnet) {
  if (draw_leash) {
    if (glm::length(camera - target) > kFollowCameraDebugMinRadius) {
      DebugDraw::line(target, camera, kFollowCameraDebugLeashColor, 0.0f,
                      kFollowCameraDebugWidthPx);
    }
    if (leash_radius > kFollowCameraDebugMinRadius) {
      debugDrawEmitCircle(
          target, kWorldUp, leash_radius, kFollowCameraDebugCircleSteps,
          kFollowCameraDebugLeashColor, kFollowCameraDebugWidthPx,
          [](const Vec3& a, const Vec3& b, const Vec4& color, float width) {
            DebugDraw::line(a, b, color, 0.0f, width);
          });
    }
  }
  if (magnet.enabled && magnet.radius > kFollowCameraDebugMinRadius) {
    DebugDraw::wireSphere(magnet.center, magnet.radius,
                          kFollowCameraDebugMagnetColor, 0.0f,
                          kFollowCameraDebugWidthPx);
  }
}

}  // namespace Blunder
