#pragma once

#include "runtime/core/base/core_export.h"

#include <optional>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "runtime/core/math/geometry.h"
#include "runtime/core/math/math_types.h"
#include "runtime/function/render/gizmo/transform_gizmo_types.h"
#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class SceneInstance;

struct GizmoBasis {
  glm::mat4 matrix{1.0f};
  glm::vec3 origin{0.0f};
  glm::vec3 axis_x{1.0f, 0.0f, 0.0f};
  glm::vec3 axis_y{0.0f, 1.0f, 0.0f};
  glm::vec3 axis_z{0.0f, 0.0f, 1.0f};
};

BLUNDER_CORE_API GizmoBasis buildGizmoBasis(const glm::mat4& selection_world, GizmoSpace space);

/// World-space rotation from a TRS/world matrix (scale stripped from basis columns).
BLUNDER_CORE_API glm::quat worldRotationFromMatrix(const glm::mat4& world_matrix);

/// Inputs for Blender wm_gizmo_calculate_scale / ED_view3d_pixel_size_no_ui_scale.
struct TransformGizmoScaleContext {
  /// Projection only (winmat) — pixsize must not include view rotation.
  glm::mat4 projection{1.0f};
  /// Full view×projection (persmat) — pivot depth / zfac.
  glm::mat4 view_projection{1.0f};
  glm::vec3 pivot{0.0f};
  float viewport_width{1.0f};
  float viewport_height{1.0f};
  bool is_perspective{true};
  float ortho_size{10.0f};
  float gizmo_size{TransformGizmoMetrics::k_default_gizmo_size};
  float ui_scale{TransformGizmoMetrics::k_ui_scale_factor};
};

/// Blender rv3d->pixsize from winmat column lengths (view3d_draw.cc); not view×projection.
BLUNDER_CORE_API float computeViewportPixsize(const glm::mat4& projection, float viewport_width,
                             float viewport_height, bool is_perspective, float ortho_size);

/// Blender ED_view3d_pixel_size_no_ui_scale: ortho=pixsize, persp=pixsize×depth.
BLUNDER_CORE_API float computeGizmoPixelSizeNoUiScale(const TransformGizmoScaleContext& ctx);

/// Deprecated alias for computeGizmoPixelSizeNoUiScale.
BLUNDER_CORE_API float computeView3dPixelSizeNoUiScale(const TransformGizmoScaleContext& ctx);

#ifndef NDEBUG
/// Logs when Persp/Ortho group_scale ratio falls outside [0.85, 1.15].
BLUNDER_CORE_API void debugLogGizmoScaleParity(const TransformGizmoScaleContext& perspective,
                              const TransformGizmoScaleContext& orthographic);
#endif

/// Blender wm_gizmo_calculate_scale group factor (before per-handle scale_basis).
BLUNDER_CORE_API float computeGizmoGroupScale(const TransformGizmoScaleContext& ctx);

/// scale_final = scale_basis * group_scale.
BLUNDER_CORE_API float computeGizmoHandleScale(const TransformGizmoScaleContext& ctx,
                              ManipulatorAxis axis);

BLUNDER_CORE_API float computeGizmoHandleScale(float group_scale, ManipulatorAxis axis);

/// Ring segment count from on-screen radius (chord length capped in pixels).
BLUNDER_CORE_API uint32_t computeDialSides(float screen_radius_px);

/// Project a gizmo ring's local mesh radius to screen pixels (max of two axis samples).
BLUNDER_CORE_API float computeRingScreenRadiusPx(const glm::mat4& view, const glm::mat4& proj,
                                  const glm::mat4& gizmo_world, float viewport_width,
                                  float viewport_height, float mesh_radius = 1.0f);

/// Blender gizmo_get_idot: per-axis view alignment metric.
BLUNDER_CORE_API void computeGizmoIdot(const GizmoBasis& basis, const glm::vec3& camera_position,
                      const glm::vec3& pivot, float out_idot[3]);

BLUNDER_CORE_API glm::mat4 gizmoHandleMatrix(const GizmoBasis& basis, ManipulatorAxis axis,
                            float uniform_scale);

BLUNDER_CORE_API glm::mat4 gizmoScaleBoxMatrix(const GizmoBasis& basis, ManipulatorAxis axis,
                              float uniform_scale);

BLUNDER_CORE_API glm::vec3 scaleHandleWorldCenter(const GizmoBasis& basis, ManipulatorAxis axis,
                                 float handle_scale);

BLUNDER_CORE_API Vec3 applyScaleDrag(const Vec3& scale_at_drag_start, ManipulatorAxis axis, float factor);

/// Blender draw_prepare view-aligned center (TH_GIZMO_VIEW_ALIGN circle).
BLUNDER_CORE_API glm::mat4 gizmoViewAlignedCenterMatrix(const GizmoBasis& basis, float uniform_scale,
                                       const glm::vec3& camera_position);

/// Blender dial3d_gizmo clip plane: normal toward camera, through pivot + bias.
BLUNDER_CORE_API glm::vec4 buildDialClipPlane(const glm::vec3& pivot, const glm::vec3& camera_position,
                             float pixel_size);

/// Closest point on infinite line (origin + t * direction).
BLUNDER_CORE_API glm::vec3 closestPointOnLine(const glm::vec3& origin, const glm::vec3& direction,
                             const glm::vec3& point);

/// Ray-line closest approach; returns line parameter t.
BLUNDER_CORE_API std::optional<float> rayLineParameter(const Ray& ray, const glm::vec3& line_origin,
                                      const glm::vec3& line_direction);

/// Intersect ray with plane; optional clamp to finite quad in plane.
BLUNDER_CORE_API std::optional<glm::vec3> intersectRayPlane(const Ray& ray, const Plane& plane);

BLUNDER_CORE_API std::optional<glm::vec3> intersectRayPlaneQuad(const Ray& ray, const glm::vec3& center,
                                               const glm::vec3& axis_u,
                                               const glm::vec3& axis_v, float half_extent);

/// Closest distance between a ray (s >= 0) and a finite segment [a, b].
BLUNDER_CORE_API float distanceRayToSegment(const Ray& ray, const glm::vec3& a, const glm::vec3& b);

BLUNDER_CORE_API glm::vec3 worldTranslationDelta(const GizmoBasis& basis, ManipulatorAxis axis,
                                const glm::vec3& drag_start_world,
                                const glm::vec3& current_world);

BLUNDER_CORE_API glm::mat4 gizmoDialMatrix(const GizmoBasis& basis, ManipulatorAxis axis,
                          float uniform_scale);

BLUNDER_CORE_API std::optional<glm::vec3> intersectRayWithAxisPlane(const Ray& ray,
                                                    const glm::vec3& pivot,
                                                    const glm::vec3& axis);

BLUNDER_CORE_API float signedAngleOnRotationPlane(const glm::vec3& axis, const glm::vec3& pivot,
                                 const glm::vec3& reference, const glm::vec3& point);

/// Angle in dial mesh space [0, 2π) for a point on the rotation plane.
BLUNDER_CORE_API float rotationDialMeshAngle(const GizmoBasis& basis, ManipulatorAxis axis,
                            const glm::vec3& point_on_plane);

BLUNDER_CORE_API float wrapAngle(float radians);

/// Applies rotation drag delta to entity local quaternion (handles global/local + parent).
BLUNDER_CORE_API Quat applyRotationDrag(const Quat& rotation_at_drag_start, ManipulatorAxis axis,
                       const glm::vec3& world_axis, float angle_delta, GizmoSpace space,
                       const Quat& parent_world_rotation);

BLUNDER_CORE_API Quat parentWorldRotation(SceneInstance& scene, EntityId entity_id);

}  // namespace Blunder
