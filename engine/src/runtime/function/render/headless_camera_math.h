#pragma once

#include "runtime/core/base/core_export.h"
#include "runtime/core/math/geometry.h"
#include "runtime/core/math/math_types.h"
#include "runtime/function/render/render_view.h"

namespace Blunder {

inline constexpr float k_headless_camera_default_fov_radians =
    0.7853981633974483f;  // glm::radians(45.0f)
inline constexpr float k_headless_camera_default_base_near = 0.1f;
inline constexpr float k_headless_camera_default_far = 100000.0f;
inline constexpr float k_headless_camera_default_ortho_size = 10.0f;
inline constexpr float k_headless_camera_near_distance_scale = 0.002f;

struct HeadlessCameraParams {
  ViewportRect viewport{};
  float vertical_fov{glm::radians(45.0f)};
  float base_near_clip{k_headless_camera_default_base_near};
  float far_clip{k_headless_camera_default_far};
  float ortho_size{k_headless_camera_default_ortho_size};
  ProjectionMode projection_mode{ProjectionMode::perspective};
  float projection_transition_t{0.0f};
};

struct HeadlessOrbitBasis {
  Vec3 forward{0.0f, 0.0f, -1.0f};
  Vec3 right{1.0f, 0.0f, 0.0f};
  Vec3 up{0.0f, 0.0f, 1.0f};
};

/// Parses "ex,ey,ez,tx,ty,tz" via std::sscanf("%f,%f,%f,%f,%f,%f") == 6.
BLUNDER_CORE_API bool parseLookatEnv(const char* env, Vec3& out_eye, Vec3& out_target);

/// Dynamic near clip: glm::max(base_near_clip, distance * 0.002f).
BLUNDER_CORE_API float computeDynamicNearClip(float base_near_clip, float distance);

/// Z-up orthonormal basis from pitch/yaw.
BLUNDER_CORE_API HeadlessOrbitBasis computeOrbitDirectionVectors(float pitch, float yaw);

/// Projection matrix with Vulkan Y-flip and perspective/ortho cubic transition
/// (glm::perspectiveZO / glm::orthoZO, [1][1] *= -1.0f, smooth_t = t*t*(3-2*t)).
BLUNDER_CORE_API Mat4 computeEditorProjectionMatrix(float render_width, float render_height,
                                                    float vertical_fov, float distance,
                                                    float near_clip, float far_clip,
                                                    float projection_transition_t = 0.0f);

/// Pure look-at view computation matching EditorCamera::snapLookAt.
BLUNDER_CORE_API RenderView computeLookAtRenderView(const Vec3& eye, const Vec3& target,
                                                    const HeadlessCameraParams& params = {},
                                                    float* out_pitch = nullptr,
                                                    float* out_yaw = nullptr);

BLUNDER_CORE_API RenderView computeLookAtRenderView(const Vec3& eye, const Vec3& target,
                                                    const ViewportRect& viewport);

/// Pure world-AABB framing view computation matching EditorCamera::snapFocusOnAABB,
/// recomputing near_clip and projection after retreat and min_eye_z lift.
BLUNDER_CORE_API RenderView computeWorldAabbRenderView(const AABB& bounds,
                                                       const HeadlessCameraParams& params = {},
                                      float* out_pitch = nullptr,
                                      float* out_yaw = nullptr);

BLUNDER_CORE_API RenderView computeWorldAabbRenderView(const AABB& bounds,
                                                       const ViewportRect& viewport);

}  // namespace Blunder
