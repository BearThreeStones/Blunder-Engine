#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include "runtime/core/math/math_types.h"
#include "runtime/function/render/overlay/debug_draw_geometry.h"
#include "runtime/function/render/overlay/gizmo_line_command.h"

namespace Blunder {

struct OverlayState;

struct Line3DRibbonSegment {
  Vec4 a_width{0.0f};
  Vec4 b_pad{0.0f};
  Vec4 color{1.0f};
};

/// Immediate-mode debug lines. World units, Z-up. Not authorship gizmos.
class BLUNDER_CORE_API DebugDraw final {
 public:
  static constexpr float k_default_width_px = 1.0f;
  static constexpr float k_xray_alpha = 0.22f;

  static void line(const Vec3& a, const Vec3& b, const Vec4& color,
                   float duration_s = 0.0f,
                   float width_px = k_default_width_px);
  /// Depth-tested 3D camera-facing world-space ribbon segment (width in meters).
  static void ribbonSegment(const Vec3& a, const Vec3& b, const Vec4& color,
                            float width_m = 0.03f);
  /// Depth-tested 3D camera-facing lit ribbon segment rendered into the pre-fog
  /// HDR scene buffer so it participates in volumetric fog, AgX, and LUT.
  static void litRibbonSegment(const Vec3& a, const Vec3& b, const Vec4& color,
                               float width_m = 0.03f);
  static void ray(const Vec3& origin, const Vec3& direction, const Vec4& color,
                  float duration_s = 0.0f,
                  float width_px = k_default_width_px);
  static void arrow(const Vec3& from, const Vec3& to, const Vec4& color,
                    float duration_s = 0.0f,
                    float width_px = k_default_width_px);
  static void wireBox(const Vec3& center, const Vec3& size, const Vec4& color,
                      float duration_s = 0.0f,
                      float width_px = k_default_width_px);
  static void wireSphere(const Vec3& center, float radius, const Vec4& color,
                         float duration_s = 0.0f,
                         float width_px = k_default_width_px);
  static void wireCapsule(const Vec3& a, const Vec3& b, float radius,
                          const Vec4& color, float duration_s = 0.0f,
                          float width_px = k_default_width_px);
  static void cross(const Vec3& point, float size, const Vec4& color,
                    float duration_s = 0.0f,
                    float width_px = k_default_width_px);

  /// Drop this-frame commands and tick persist. Call after the GPU record
  /// that expanded the current buffer.
  static void endFrame(float delta_time);

  static void reset();
  static uint32_t commandCount();
  static uint32_t ribbonCount();
  static const Line3DRibbonSegment* ribbonData();
  static uint32_t litRibbonCount();
  static const Line3DRibbonSegment* litRibbonData();

  /// Player host only. Editor viewports always draw.
  static void setInGameEnabled(bool enabled);
  static bool inGameEnabled();

  /// Gameplay ribbon / Line3D. Survives Player InGame-off so the rope shows.
  static void markGameplayOverlay();
  static bool gameplayOverlayActive();

  static void expandLines(GizmoLineCommandStream& out,
                          const OverlayState& state);
};

}  // namespace Blunder
