#pragma once

#include <cstdint>

#include <glm/vec2.hpp>

#include "runtime/core/math/geometry.h"
#include "runtime/core/math/math_types.h"
#include "runtime/function/render/render_view.h"

namespace Blunder {

/// Clip NDC for a pointer in viewport-local pixels (origin = top-left).
inline Vec2 viewportLocalToClipNdc(const Vec2& local, float width, float height) {
  if (width <= 0.0f || height <= 0.0f) {
    return Vec2(0.0f, 0.0f);
  }
  const float normalized_x = local.x / width;
  const float normalized_y = local.y / height;
  // Vulkan framebuffer row 0 is the top of the image (NDC y = -1). Pointer
  // Y=0 is that same top — OpenGL's (1 - 2*ny) would invert ground follow.
  return Vec2(normalized_x * 2.0f - 1.0f, normalized_y * 2.0f - 1.0f);
}

/// Slint logical window position -> viewport-local pixels (no HiDPI remap).
inline Vec2 logicalToViewportLocal(const Vec2& logical, const Vec2& origin) {
  return Vec2(logical.x - origin.x, logical.y - origin.y);
}

inline bool isLogicalPositionInViewport(const Vec2& logical, const Vec2& origin,
                                        float logical_width, float logical_height) {
  if (logical_width <= 0.0f || logical_height <= 0.0f) {
    return true;
  }
  return logical.x >= origin.x && logical.x <= origin.x + logical_width &&
         logical.y >= origin.y && logical.y <= origin.y + logical_height;
}

inline bool isViewportRectReady(const ViewportRect& rect) {
  return rect.render_width > 0.0f && rect.render_height > 0.0f;
}

inline Vec2 windowPositionToLogical(const Vec2& window_position,
                                    const Vec2& window_to_logical_scale) {
  return Vec2(window_position.x * window_to_logical_scale.x,
              window_position.y * window_to_logical_scale.y);
}

inline bool isLogicalPositionInViewport(const Vec2& logical,
                                        const ViewportRect& rect) {
  if (!isViewportRectReady(rect)) {
    return true;
  }
  return isLogicalPositionInViewport(
      logical,
      Vec2(static_cast<float>(rect.origin_x), static_cast<float>(rect.origin_y)),
      rect.logical_width, rect.logical_height);
}

inline bool isWindowPositionInViewport(const Vec2& window_position,
                                       const ViewportRect& rect,
                                       const Vec2& window_to_logical_scale,
                                       bool has_window = true) {
  if (!has_window || !isViewportRectReady(rect)) {
    return true;
  }
  const Vec2 logical =
      windowPositionToLogical(window_position, window_to_logical_scale);
  const float min_x = static_cast<float>(rect.origin_x);
  const float min_y = static_cast<float>(rect.origin_y);
  const float max_x = min_x + rect.render_width;
  const float max_y = min_y + rect.render_height;
  return logical.x >= min_x && logical.x <= max_x && logical.y >= min_y &&
         logical.y <= max_y;
}

inline bool isWindowPositionInViewport(const Vec2& window_position,
                                       const ViewportRect& rect) {
  return isWindowPositionInViewport(window_position, rect,
                                    rect.window_to_logical_scale,
                                    rect.has_window);
}

inline Vec2 logicalToViewportLocal(const Vec2& logical,
                                   const ViewportRect& rect) {
  if (!isViewportRectReady(rect)) {
    return logical;
  }
  return logicalToViewportLocal(
      logical, Vec2(static_cast<float>(rect.origin_x),
                    static_cast<float>(rect.origin_y)));
}

inline Vec2 windowToViewportLocal(const Vec2& window_position,
                                  const ViewportRect& rect,
                                  const Vec2& window_to_logical_scale) {
  if (!isViewportRectReady(rect)) {
    return window_position;
  }
  const Vec2 logical =
      windowPositionToLogical(window_position, window_to_logical_scale);
  return Vec2(logical.x - static_cast<float>(rect.origin_x),
              logical.y - static_cast<float>(rect.origin_y));
}

inline Vec2 windowToViewportLocal(const Vec2& window_position,
                                  const ViewportRect& rect) {
  return windowToViewportLocal(window_position, rect,
                               rect.window_to_logical_scale);
}

inline Vec2 viewportLocalToNdc(const Vec2& viewport_position,
                               const ViewportRect& rect) {
  return viewportLocalToClipNdc(viewport_position, rect.logical_width,
                                rect.logical_height);
}

inline glm::ivec2 viewportLocalToRenderPixel(const Vec2& local,
                                             const ViewportRect& rect) {
  if (!isViewportRectReady(rect) || rect.logical_width <= 0.0f ||
      rect.logical_height <= 0.0f) {
    return glm::ivec2(static_cast<int32_t>(local.x),
                      static_cast<int32_t>(local.y));
  }
  const float scale_x = rect.render_width / rect.logical_width;
  const float scale_y = rect.render_height / rect.logical_height;
  return glm::ivec2(static_cast<int32_t>(local.x * scale_x),
                    static_cast<int32_t>(local.y * scale_y));
}

inline glm::ivec2 windowToViewportRenderPixel(
    const Vec2& window_position, const ViewportRect& rect,
    const Vec2& window_to_logical_scale) {
  return viewportLocalToRenderPixel(
      windowToViewportLocal(window_position, rect, window_to_logical_scale),
      rect);
}

inline glm::ivec2 windowToViewportRenderPixel(const Vec2& window_position,
                                              const ViewportRect& rect) {
  return windowToViewportRenderPixel(window_position, rect,
                                     rect.window_to_logical_scale);
}

inline Ray unprojectViewportRay(const Vec2& ndc, const Mat4& view,
                                const Mat4& projection,
                                const Vec3& camera_position, bool orthographic) {
  const Mat4 inverse_view_projection = glm::inverse(projection * view);
  Vec4 near_world = inverse_view_projection * Vec4(ndc.x, ndc.y, 0.0f, 1.0f);
  Vec4 far_world = inverse_view_projection * Vec4(ndc.x, ndc.y, 1.0f, 1.0f);
  near_world /= near_world.w;
  far_world /= far_world.w;

  const Vec3 near_point(near_world.x, near_world.y, near_world.z);
  const Vec3 far_point(far_world.x, far_world.y, far_world.z);
  const Vec3 direction = glm::normalize(far_point - near_point);
  if (orthographic) {
    return Ray{near_point, direction};
  }
  return Ray{camera_position, direction};
}

inline Ray makeRayFromLogicalPosition(const Vec2& logical_position,
                                      const RenderView& view) {
  return unprojectViewportRay(
      viewportLocalToNdc(logicalToViewportLocal(logical_position, view.viewport),
                         view.viewport),
      view.view, view.projection, view.position,
      view.projection_mode == ProjectionMode::orthographic);
}

inline Ray makeRayFromWindowPosition(const Vec2& window_position,
                                     const RenderView& view,
                                     const Vec2& window_to_logical_scale) {
  return unprojectViewportRay(
      viewportLocalToNdc(
          windowToViewportLocal(window_position, view.viewport,
                                window_to_logical_scale),
          view.viewport),
      view.view, view.projection, view.position,
      view.projection_mode == ProjectionMode::orthographic);
}

inline Ray makeRayFromWindowPosition(const Vec2& window_position,
                                     const RenderView& view) {
  return makeRayFromWindowPosition(window_position, view,
                                   view.viewport.window_to_logical_scale);
}

}  // namespace Blunder
