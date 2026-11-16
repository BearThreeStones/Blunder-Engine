#pragma once

#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/scene/leash_component.h"
#include "runtime/function/scene/leash_rig.h"

namespace Blunder {

/// Godot VisualLeashLine color Color(1, 0.341333, 0.24).
inline const Vec4 kLeashRibbonColor{1.0f, 0.341333f, 0.24f, 1.0f};
inline constexpr float kLeashRibbonWidthPx = 3.0f;

/// Godot VisualLeashLine saved segment, Y-up (x, y, z) → engine (x, -z, y).
inline void leashSavedVisualLocal(Vec3& hand, Vec3& collar) {
  hand = Vec3(-0.135f, 0.0f, 1.635f);
  collar = Vec3(0.28f, -3.03f, 0.24f);
}

/// Visual rope only. The simulation polyline (`points`) stays hidden.
inline void submitLeashRibbon(const LeashComponent& leash) {
  const eastl::vector<Vec3>& points = leash.visual_points;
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
