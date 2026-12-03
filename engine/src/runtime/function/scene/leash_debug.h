#pragma once

#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/scene/leash_component.h"
#include "runtime/function/scene/leash_rig.h"

namespace Blunder {

/// Godot VisualLeashLine color Color(1, 0.341333, 0.24).
inline const Vec4 kLeashRibbonColor{1.0f, 0.341333f, 0.24f, 1.0f};
inline constexpr float kLeashRibbonWidthPx = 3.0f;

/// Line3D/ribbon: center polyline plus left/right edges at ribbon_width.
inline void submitLeashRibbon(const LeashComponent& leash) {
  const eastl::vector<Vec3>& points =
      leash.visual_points.size() >= 2 ? leash.visual_points : leash.points;
  if (points.size() < 2) {
    return;
  }
  const float half = 0.5f * leash.ribbon_width;
  auto emit = [](const Vec3& a, const Vec3& b) {
    if (glm::length(a - b) <= 1e-4f) {
      return;
    }
    DebugDraw::line(a, b, kLeashRibbonColor, 0.0f, kLeashRibbonWidthPx);
  };
  for (size_t i = 0; i + 1 < points.size(); ++i) {
    const Vec3 a = points[i];
    const Vec3 b = points[i + 1];
    emit(a, b);
    Vec3 dir = b - a;
    dir.z = 0.0f;
    const float len = glm::length(dir);
    if (len <= 1e-4f || half <= 1e-4f) {
      continue;
    }
    dir /= len;
    const Vec3 side(-dir.y, dir.x, 0.0f);
    emit(a + side * half, b + side * half);
    emit(a - side * half, b - side * half);
  }
  DebugDraw::markGameplayOverlay();
}

}  // namespace Blunder
