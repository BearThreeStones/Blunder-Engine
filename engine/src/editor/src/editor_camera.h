#pragma once

#include <cstdint>

#include <glm/vec2.hpp>

#include "runtime/core/event/event.h"
#include "runtime/core/math/geometry.h"
#include "runtime/core/math/math_types.h"
#include "runtime/function/render/i_editor_viewport_camera.h"
#include "runtime/function/render/render_view.h"

namespace Blunder {

class MouseButtonPressedEvent;
class MouseButtonReleasedEvent;
class MouseMovedEvent;
class MouseScrolledEvent;
class KeyPressedEvent;
class WindowLostFocusEvent;
class WindowSystem;

class EditorCamera final : public IEditorViewportCamera {
 public:
  using ProjectionMode = Blunder::ProjectionMode;

  explicit EditorCamera(WindowSystem* window_system);

  void onUpdate(float delta_time) override;
  void onEvent(Event& event) override;
  void requestSceneFocus() override {}
  RenderView tickViewport(float delta_time, const ViewportRect& viewport,
                          SceneInstance* /*active_scene*/,
                          bool& out_force_redraw) override {
    out_force_redraw = false;
    setViewportRect(viewport);
    onUpdate(delta_time);
    return currentRenderView();
  }
  RenderView currentRenderView() const override;

  const Mat4& getViewMatrix() const { return m_view_matrix; }
  const Mat4& getProjectionMatrix() const { return m_projection_matrix; }
  const Vec3& getPosition() const { return m_position; }
  const Vec3& getForwardDirection() const { return m_forward_direction; }
  const Vec3& getRightDirection() const { return m_right_direction; }
  const Vec3& getUpDirection() const { return m_up_direction; }
  const Vec3& getFocalPoint() const { return m_focal_point; }
  ProjectionMode getProjectionMode() const override {
    return m_target_projection_mode;
  }
  float getDistance() const { return m_distance; }
  float getYaw() const { return m_yaw; }
  float getPitch() const { return m_pitch; }
  float getVerticalFov() const { return m_vertical_fov; }
  void setVerticalFov(float vertical_fov_radians) override;
  /// Grows with orbit distance so centimetre Sponza at LOOKAT ~9000 does not
  /// collapse to depth 1 (lighting/SSAO treat that as empty sky).
  float getNearClip() const {
    return glm::max(m_near_clip, m_distance * 0.002f);
  }
  float getFarClip() const { return m_far_clip; }
  float getOrthoSize() const { return m_ortho_size; }
  float getProjectionTransitionT() const { return m_projection_transition_t; }

  bool isWindowPositionInViewport(const Vec2& window_position) const;
  bool isLogicalPositionInViewport(const Vec2& logical_position) const;
  Vec2 windowToViewportLocal(const Vec2& window_position) const;
  Vec2 logicalToViewportLocal(const Vec2& logical_position) const;
  /// Maps a window click to offscreen render-target pixel coordinates (HiDPI aware).
  glm::ivec2 windowToViewportRenderPixel(const Vec2& window_position) const;
  Vec2 viewportLocalToNdc(const Vec2& viewport_position) const;
  Ray makeRayFromWindowPosition(const Vec2& window_position) const;
  /// Slint logical window coordinates (already HiDPI-mapped). Do not pass these
  /// to makeRayFromWindowPosition — that API remaps SDL client pixels.
  Ray makeRayFromLogicalPosition(const Vec2& logical_position) const;

  void setViewportRect(const ViewportRect& rect) override;
  void setViewportRect(int32_t x, int32_t y, float logical_width,
                       float logical_height, float render_width,
                       float render_height);
  void setViewportSize(float width, float height);
  float getViewportWidth() const { return m_viewport_width; }
  float getViewportHeight() const { return m_viewport_height; }
  void setProjectionMode(ProjectionMode mode) override;
  void toggleProjectionMode() override;
  /// Unity-style view snap: click +X on the nav gizmo to look along -X, etc.
  void alignToAxisView(uint32_t axis_index, bool positive) override;
  /// Scene-view Iso: orthographic oblique (~35.26°) on the XY ground plane.
  void alignToIsometricView();
  /// Restore orbit pitch after Iso so perspective shows clear line convergence.
  void alignToDefaultPerspectiveView();
  void focusOnAABB(const AABB& bounds);
  /// Frames the bounds immediately (no smooth transition).
  void snapFocusOnAABB(const AABB& bounds) override;
  void snapPlaceInsideAABB(const AABB& bounds);
  void setLookAt(const Vec3& position, const Vec3& target) override;
  /// Immediate look-at (no smooth transition). Used by BLUNDER_EDITOR_LOOKAT.
  void snapLookAt(const Vec3& position, const Vec3& target) override;
  void placeInsideAABB(const AABB& bounds);

  /// Programmatic Viewport mapping (same as mouse). Pixel deltas / wheel
  /// match MMB origin tumble, RMB camera orbit, Shift+MMB pan, and wheel zoom.
  void orbitAroundWorldOrigin(const Vec2& mouse_delta);
  void orbitAroundCamera(const Vec2& mouse_delta);
  void panByMouseDelta(const Vec2& mouse_delta);
  void zoomByWheel(float wheel_delta);

  void acquireInteractionLock(ViewportCameraLockReason reason) override {
    const size_t idx = static_cast<size_t>(reason);
    if (idx < 3u) {
      ++m_interaction_lock_counts[idx];
    }
  }
  void releaseInteractionLock(ViewportCameraLockReason reason) override {
    const size_t idx = static_cast<size_t>(reason);
    if (idx < 3u && m_interaction_lock_counts[idx] > 0u) {
      --m_interaction_lock_counts[idx];
    }
  }
  void setInteractionLocked(bool locked) {
    m_interaction_lock_counts[static_cast<size_t>(
        ViewportCameraLockReason::external)] = locked ? 1u : 0u;
  }
  bool isInteractionLocked() const override {
    return (m_interaction_lock_counts[0] + m_interaction_lock_counts[1] +
            m_interaction_lock_counts[2]) > 0u;
  }

  /// True while the user is actively manipulating the viewport (MMB origin
  /// orbit, RMB camera-pivot orbit, Shift+MMB pan, or scroll zoom). Does not
  /// include WASD fly; that is gated in onUpdate.
  bool isViewportInteracting() const override;

 private:
  enum class InteractionMode : uint32_t {
    none = 0,
    pan,
    orbit_origin,
    orbit_camera,
  };

  bool onMouseButtonPressed(MouseButtonPressedEvent& event);
  bool onMouseButtonReleased(MouseButtonReleasedEvent& event);
  bool onMouseMoved(MouseMovedEvent& event);
  bool onMouseScrolled(MouseScrolledEvent& event);
  bool onKeyPressed(KeyPressedEvent& event);
  bool onWindowLostFocus(WindowLostFocusEvent& event);

  void beginMouseCapture();
  void endMouseCapture();
  Vec2 getCurrentCursorWindowPosition() const;
  bool isViewportReady() const;
  bool isCursorInViewport() const;
  bool shiftHeld() const;
  InteractionMode desiredMouseMode() const;
  void setInteractionMode(InteractionMode mode);
  /// Arm MMB world-origin tumble without re-aiming or moving the eye.
  void beginOrbitAroundOrigin();
  void applyOrbitAroundFocal(const Vec2& mouse_delta);
  /// Tumble eye + look-at around world (0,0,0) from the current pose.
  void applyOrbitAroundWorldOrigin(const Vec2& mouse_delta);
  void applyOrbitAroundCamera(const Vec2& mouse_delta);
  void applyKeyboardFlyMovement(float delta_time, const bool* keyboard_state);
  void updateDirectionVectors();
  void pan();
  void zoom();
  void startParamAnimation(const Vec3& target_focal_point,
                           float target_distance,
                           float target_pitch,
                           float target_yaw);

  void updateViewMatrix();
  void updateProjectionMatrix();

  WindowSystem* m_window_system{nullptr};

  // Core state (actively modified)
  Vec3 m_focal_point{0.0f, 0.0f, 0.0f};
  float m_distance{18.0f};
  float m_pitch{glm::radians(30.0f)};
  float m_yaw{glm::radians(45.0f)};

  // Derived state (calculated every frame)
  Vec3 m_position{0.0f, 0.0f, 0.0f};
  Vec3 m_forward_direction{0.0f, 0.0f, -1.0f};
  Vec3 m_right_direction{1.0f, 0.0f, 0.0f};
  Vec3 m_up_direction{0.0f, 0.0f, 1.0f};
  Mat4 m_view_matrix{1.0f};
  Mat4 m_projection_matrix{1.0f};

  float m_viewport_width{1280.0f};
  float m_viewport_height{720.0f};
  float m_viewport_logical_width{1280.0f};
  float m_viewport_logical_height{720.0f};
  int32_t m_viewport_origin_x{0};
  int32_t m_viewport_origin_y{0};
  float m_vertical_fov{glm::radians(45.0f)};
  float m_near_clip{0.1f};
  /// Was 1000. Viewport uses this for perspective; 1000 clips centimetre Sponza
  /// to a roof slab once dolly exceeds that. 100000 covers max orbit + AABB.
  float m_far_clip{100000.0f};
  float m_ortho_size{10.0f};
  ProjectionMode m_projection_mode{ProjectionMode::perspective};
  InteractionMode m_interaction_mode{InteractionMode::none};
  bool m_right_drag_started_in_viewport{false};
  bool m_middle_drag_started_in_viewport{false};
  uint32_t m_interaction_lock_counts[3]{0u, 0u, 0u};
  bool m_viewport_scroll_signal{false};
  bool m_clear_viewport_scroll_signal{false};

  Vec2 m_mouse_delta_accumulator{0.0f, 0.0f};
  float m_scroll_delta_accumulator{0.0f};
  Vec2 m_last_mouse_position{0.0f, 0.0f};
  bool m_has_last_mouse_position{false};

  // Transition/interpolation states
  ProjectionMode m_target_projection_mode{ProjectionMode::perspective};
  float m_projection_transition_t{0.0f}; // 0.0 = perspective, 1.0 = orthographic

  bool m_is_animating_params{false};
  float m_param_transition_time{0.0f};
  float m_param_transition_duration{0.4f};
  Vec3 m_start_focal_point{0.0f};
  Vec3 m_target_focal_point{0.0f};
  float m_start_distance{18.0f};
  float m_target_distance{18.0f};
  float m_start_pitch{0.0f};
  float m_target_pitch{0.0f};
  float m_start_yaw{0.0f};
  float m_target_yaw{0.0f};
};

}  // namespace Blunder
