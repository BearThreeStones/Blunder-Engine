#include "runtime/function/render/headless_camera_math.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/scene/play_camera_resolve.h"

namespace Blunder {

namespace {

const float k_max_pitch = glm::radians(89.0f);
const float k_min_pitch = glm::radians(-89.0f);

bool hasValidRenderViewport(const ViewportRect& viewport) {
  return viewport.render_width > 0.0f && viewport.render_height > 0.0f;
}

bool isValidAabb(const AABB& bounds) {
  return bounds.min.x <= bounds.max.x && bounds.min.y <= bounds.max.y &&
         bounds.min.z <= bounds.max.z;
}

}  // namespace

RenderView fromResolvedPlayCamera(const ResolvedPlayCamera& cam,
                                  const ViewportRect& viewport) {
  RenderView rv{};
  if (!cam.ok) {
    return rv;
  }

  rv.valid = true;
  rv.view = cam.view;
  rv.projection = cam.projection;
  rv.position = cam.position;
  rv.forward = cam.forward;
  rv.right = Vec3(cam.view[0][0], cam.view[1][0], cam.view[2][0]);
  rv.up = Vec3(cam.view[0][1], cam.view[1][1], cam.view[2][1]);
  rv.distance = 6.0f;
  rv.focal_point = cam.position + cam.forward * rv.distance;
  rv.near_clip = cam.near_clip;
  rv.far_clip = cam.far_clip;
  rv.vertical_fov = cam.vertical_fov_radians;
  rv.ortho_size = k_headless_camera_default_ortho_size;
  rv.projection_mode = ProjectionMode::perspective;
  rv.projection_transition_t = 0.0f;
  rv.viewport = viewport;
  return rv;
}

bool parseLookatEnv(const char* env, Vec3& out_eye, Vec3& out_target) {
  if (env == nullptr || env[0] == '\0') {
    return false;
  }
  float values[6] = {};
  if (std::sscanf(env, "%f,%f,%f,%f,%f,%f", &values[0], &values[1], &values[2],
                  &values[3], &values[4], &values[5]) != 6) {
    return false;
  }
  out_eye = Vec3(values[0], values[1], values[2]);
  out_target = Vec3(values[3], values[4], values[5]);
  return true;
}

float computeDynamicNearClip(float base_near_clip, float distance) {
  return glm::max(base_near_clip,
                  distance * k_headless_camera_near_distance_scale);
}

HeadlessOrbitBasis computeOrbitDirectionVectors(float pitch, float yaw) {
  HeadlessOrbitBasis basis{};
  basis.forward.x = std::cos(pitch) * std::cos(yaw);
  basis.forward.y = std::cos(pitch) * std::sin(yaw);
  basis.forward.z = std::sin(pitch);
  basis.forward = glm::normalize(basis.forward);
  basis.right = glm::normalize(glm::cross(basis.forward, kWorldUp));
  basis.up = glm::normalize(glm::cross(basis.right, basis.forward));
  return basis;
}

Mat4 computeEditorProjectionMatrix(float render_width, float render_height,
                                   float vertical_fov, float distance,
                                   float near_clip, float far_clip,
                                   float projection_transition_t) {
  const float aspect = render_width / render_height;

  Mat4 persp = glm::perspectiveZO(vertical_fov, aspect, near_clip, far_clip);
  persp[1][1] *= -1.0f;

  const float half_fov_tan = std::tan(vertical_fov * 0.5f);
  const float target_ortho_size =
      2.0f * distance * std::max(half_fov_tan, 1e-4f);
  const float ortho_half_h = target_ortho_size * 0.5f;
  const float ortho_half_w = ortho_half_h * aspect;
  Mat4 ortho = glm::orthoZO(-ortho_half_w, ortho_half_w, -ortho_half_h,
                            ortho_half_h, near_clip, far_clip);
  ortho[1][1] *= -1.0f;

  const float t = projection_transition_t;
  const float smooth_t = t * t * (3.0f - 2.0f * t);
  return (1.0f - smooth_t) * persp + smooth_t * ortho;
}

RenderView computeLookAtRenderView(const Vec3& eye, const Vec3& target,
                                   const HeadlessCameraParams& params,
                                   float* out_pitch, float* out_yaw) {
  RenderView rv{};
  if (!hasValidRenderViewport(params.viewport)) {
    return rv;
  }

  const float distance = glm::distance(eye, target);
  if (distance < 1e-4f) {
    return rv;
  }

  const Vec3 raw_forward = (target - eye) / distance;
  const float pitch = std::clamp(
      std::asin(std::clamp(raw_forward.z, -1.0f, 1.0f)), k_min_pitch,
      k_max_pitch);
  const float yaw = std::atan2(raw_forward.y, raw_forward.x);

  const HeadlessOrbitBasis basis = computeOrbitDirectionVectors(pitch, yaw);
  const Vec3 focal_point = target;
  const Vec3 position = focal_point - basis.forward * distance;
  const Mat4 view = glm::lookAt(position, focal_point, basis.up);
  const float near_clip = computeDynamicNearClip(params.base_near_clip, distance);
  const Mat4 projection = computeEditorProjectionMatrix(
      params.viewport.render_width, params.viewport.render_height,
      params.vertical_fov, distance, near_clip, params.far_clip,
      params.projection_transition_t);

  if (out_pitch != nullptr) {
    *out_pitch = pitch;
  }
  if (out_yaw != nullptr) {
    *out_yaw = yaw;
  }

  rv.view = view;
  rv.projection = projection;
  rv.position = position;
  rv.forward = basis.forward;
  rv.right = basis.right;
  rv.up = basis.up;
  rv.focal_point = focal_point;
  rv.distance = distance;
  rv.near_clip = near_clip;
  rv.far_clip = params.far_clip;
  rv.vertical_fov = params.vertical_fov;
  rv.ortho_size = params.ortho_size;
  rv.projection_mode = params.projection_mode;
  rv.projection_transition_t = params.projection_transition_t;
  rv.viewport = params.viewport;
  rv.valid = true;
  return rv;
}

RenderView computeLookAtRenderView(const Vec3& eye, const Vec3& target,
                                   const ViewportRect& viewport) {
  HeadlessCameraParams params{};
  params.viewport = viewport;
  return computeLookAtRenderView(eye, target, params);
}

RenderView computeWorldAabbRenderView(const AABB& bounds,
                                      const HeadlessCameraParams& params,
                                      float* out_pitch, float* out_yaw) {
  RenderView rv{};
  if (!hasValidRenderViewport(params.viewport) || !isValidAabb(bounds)) {
    return rv;
  }

  const Vec3 extents = bounds.extents();
  const Vec3 center = bounds.center();
  const Vec3 size = bounds.size();
  const float radius = glm::length(extents);
  const Vec3 focal_point = center;

  float distance = 0.5f;
  float pitch = glm::radians(-28.0f);
  const bool large_scene = glm::max(size.x, size.y) > 8.0f;
  if (large_scene) {
    distance = std::max(radius * 3.4f, 6.0f);
    pitch = glm::radians(-32.0f);
  } else {
    const float aspect = std::max(
        params.viewport.render_width /
            std::max(params.viewport.render_height, 1e-4f),
        1e-4f);
    const float half_v = std::max(params.vertical_fov * 0.5f, 1e-4f);
    const float half_h = std::atan(std::tan(half_v) * aspect);
    const float max_half =
        std::max({extents.x, extents.y, extents.z, 1e-4f});
    const float dist_v = max_half / std::tan(half_v);
    const float dist_h = max_half / std::tan(half_h);
    distance = std::max(std::max(dist_v, dist_h) * 1.25f, 0.5f);
    pitch = glm::radians(-28.0f);
  }
  float yaw = glm::radians(-48.0f);

  HeadlessOrbitBasis basis = computeOrbitDirectionVectors(pitch, yaw);
  Vec3 position = focal_point - basis.forward * distance;
  Mat4 view = glm::lookAt(position, focal_point, basis.up);

  for (int attempt = 0; attempt < 8 && bounds.contains(position); ++attempt) {
    distance *= 1.2f;
    basis = computeOrbitDirectionVectors(pitch, yaw);
    position = focal_point - basis.forward * distance;
    view = glm::lookAt(position, focal_point, basis.up);
  }

  const float min_eye_z =
      large_scene ? bounds.min.z + glm::max(size.z * 0.12f, 2.0f)
                  : bounds.min.z + glm::max(size.z * 0.35f, radius * 0.6f);
  if (position.z < min_eye_z) {
    position.z = min_eye_z;
    const Vec3 to_focal = focal_point - position;
    distance = glm::length(to_focal);
    if (distance > 1e-4f) {
      const Vec3 forward = to_focal / distance;
      pitch = std::clamp(std::asin(std::clamp(forward.z, -1.0f, 1.0f)),
                         k_min_pitch, k_max_pitch);
      yaw = std::atan2(forward.y, forward.x);
      basis = computeOrbitDirectionVectors(pitch, yaw);
      position = focal_point - basis.forward * distance;
      view = glm::lookAt(position, focal_point, basis.up);
    }
  }

  const float near_clip = computeDynamicNearClip(params.base_near_clip, distance);
  const Mat4 projection = computeEditorProjectionMatrix(
      params.viewport.render_width, params.viewport.render_height,
      params.vertical_fov, distance, near_clip, params.far_clip,
      params.projection_transition_t);

  if (out_pitch != nullptr) {
    *out_pitch = pitch;
  }
  if (out_yaw != nullptr) {
    *out_yaw = yaw;
  }

  rv.view = view;
  rv.projection = projection;
  rv.position = position;
  rv.forward = basis.forward;
  rv.right = basis.right;
  rv.up = basis.up;
  rv.focal_point = focal_point;
  rv.distance = distance;
  rv.near_clip = near_clip;
  rv.far_clip = params.far_clip;
  rv.vertical_fov = params.vertical_fov;
  rv.ortho_size = params.ortho_size;
  rv.projection_mode = params.projection_mode;
  rv.projection_transition_t = params.projection_transition_t;
  rv.viewport = params.viewport;
  rv.valid = true;
  return rv;
}

RenderView computeWorldAabbRenderView(const AABB& bounds,
                                      const ViewportRect& viewport) {
  HeadlessCameraParams params{};
  params.viewport = viewport;
  return computeWorldAabbRenderView(bounds, params);
}

}  // namespace Blunder
