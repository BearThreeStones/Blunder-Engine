#include "runtime/function/render/editor_camera.h"

#include <algorithm>
#include <cstdio>

#include <SDL3/SDL.h>
#include "runtime/core/debug/input_present_trace.h"
#include "runtime/function/slint/window_pointer_map.h"
#include <SDL3/SDL_scancode.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/mat3x3.hpp>

#include "runtime/core/math/coordinate_system.h"
#include "runtime/core/math/geometry.h"
#include "runtime/core/event/application_event.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/event/key_event.h"
#include "runtime/core/event/mouse_event.h"
#include "runtime/function/render/viewport_unproject.h"
#include "runtime/platform/window/window_system.h"
#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/editor/selection_focus_bounds.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"

namespace Blunder {

namespace {

constexpr float k_pan_speed = 0.0015f;
constexpr float k_free_look_rotate_speed = 0.0025f;
constexpr float k_free_look_move_speed = 6.0f;
constexpr float k_free_look_sprint_multiplier = 3.0f;
constexpr float k_dolly_speed = 1.2f;
constexpr float k_min_orbit_distance = 0.05f;
/// Was 2000 (metre editor). Centimetre Sponza spans ~3800; 2000 leaves the
/// camera inside the roof. 50000 frames the whole building with margin.
constexpr float k_max_orbit_distance = 50000.0f;
constexpr float k_min_ortho_size = 0.1f;
constexpr float k_max_ortho_size = 50000.0f;
const float k_max_pitch = glm::radians(89.0f);
const float k_min_pitch = glm::radians(-89.0f);

bool wantsMouseCapture(const WindowSystem* window_system,
                       bool right_drag_started_in_viewport,
                       bool middle_drag_started_in_viewport) {
  if (!window_system) {
    return false;
  }
  return (window_system->isMouseButtonDown(SDL_BUTTON_RIGHT) &&
          right_drag_started_in_viewport) ||
         (window_system->isMouseButtonDown(SDL_BUTTON_MIDDLE) &&
          middle_drag_started_in_viewport);
}

void invalidateGpuDrivenHiZAfterCameraSnap() {
  if (g_runtime_global_context.m_render_system) {
    g_runtime_global_context.m_render_system->invalidateGpuDrivenOcclusion();
    // Zero-copy idle skip treats a non-interactive camera jump as
    // "camera-only" and keeps presenting the previous origin-grid image.
    g_runtime_global_context.m_render_system->requestViewportRedraw();
  }
}

}  // namespace

EditorCamera::EditorCamera(WindowSystem* window_system)
    : m_window_system(window_system) {
  updateProjectionMatrix();
  updateViewMatrix();
}

void EditorCamera::onUpdate(float delta_time) {
  if (m_clear_viewport_scroll_signal) {
    m_viewport_scroll_signal = false;
    m_clear_viewport_scroll_signal = false;
  }

  // engine_player only. Editor Play keeps fly; do not copy this lock there.
  if (g_runtime_global_context.hostMode() == EngineHostMode::Player) {
    m_mouse_delta_accumulator = Vec2(0.0f, 0.0f);
    m_scroll_delta_accumulator = 0.0f;
    return;
  }

  if (m_interaction_locked) {
    m_mouse_delta_accumulator = Vec2(0.0f, 0.0f);
    m_scroll_delta_accumulator = 0.0f;
    return;
  }

  if (m_window_system) {
    const bool right_mouse_down =
        m_window_system->isMouseButtonDown(SDL_BUTTON_RIGHT);
    const bool middle_mouse_down =
        m_window_system->isMouseButtonDown(SDL_BUTTON_MIDDLE);

    if (!right_mouse_down) {
      m_right_drag_started_in_viewport = false;
    }

    if (!middle_mouse_down) {
      m_middle_drag_started_in_viewport = false;
    }

    setInteractionMode(desiredMouseMode());

    const bool want_capture =
        wantsMouseCapture(m_window_system, m_right_drag_started_in_viewport,
                          m_middle_drag_started_in_viewport);
    if (want_capture && !m_window_system->getFocusMode()) {
      beginMouseCapture();
    } else if (!want_capture && m_window_system->getFocusMode()) {
      endMouseCapture();
    }
  }

  if (m_interaction_mode == InteractionMode::pan) {
    m_is_animating_params = false;
    pan();
  }
  if (m_window_system != nullptr) {
    const bool* keyboard_state = SDL_GetKeyboardState(nullptr);
    if (keyboard_state && m_interaction_mode != InteractionMode::none) {
      m_is_animating_params = false;
      applyKeyboardFlyMovement(delta_time, keyboard_state);
    }
  }

  // Update projection transition progress
  const float proj_duration = 0.4f;
  bool proj_dirty = false;
  if (m_target_projection_mode == ProjectionMode::orthographic) {
    if (m_projection_transition_t < 1.0f) {
      m_projection_transition_t += delta_time / proj_duration;
      if (m_projection_transition_t >= 1.0f) {
        m_projection_transition_t = 1.0f;
        m_projection_mode = ProjectionMode::orthographic;
      }
      proj_dirty = true;
    }
  } else {
    if (m_projection_transition_t > 0.0f) {
      m_projection_transition_t -= delta_time / proj_duration;
      if (m_projection_transition_t <= 0.0f) {
        m_projection_transition_t = 0.0f;
        m_projection_mode = ProjectionMode::perspective;
      }
      proj_dirty = true;
    }
  }

  // Update parameter transitions
  bool view_dirty = false;
  if (m_is_animating_params) {
    m_param_transition_time += delta_time;
    float t = m_param_transition_time / m_param_transition_duration;
    if (t >= 1.0f) {
      t = 1.0f;
      m_is_animating_params = false;
    }

    const float smooth_t = t * t * (3.0f - 2.0f * t); // Cubic ease-in-out

    m_focal_point = glm::mix(m_start_focal_point, m_target_focal_point, smooth_t);
    m_distance = glm::mix(m_start_distance, m_target_distance, smooth_t);

    float pitch_diff = m_target_pitch - m_start_pitch;
    m_pitch = m_start_pitch + pitch_diff * smooth_t;

    float yaw_diff = m_target_yaw - m_start_yaw;
    while (yaw_diff < -glm::pi<float>()) yaw_diff += glm::two_pi<float>();
    while (yaw_diff > glm::pi<float>()) yaw_diff -= glm::two_pi<float>();
    m_yaw = m_start_yaw + yaw_diff * smooth_t;

    if (m_projection_mode == ProjectionMode::orthographic || m_target_projection_mode == ProjectionMode::orthographic) {
      const float half_fov_tan = std::tan(m_vertical_fov * 0.5f);
      m_ortho_size = 2.0f * m_distance * std::max(half_fov_tan, 1e-4f);
      m_ortho_size = std::clamp(m_ortho_size, k_min_ortho_size, k_max_ortho_size);
      proj_dirty = true;
    }

    view_dirty = true;
  }

  const bool had_scroll = std::abs(m_scroll_delta_accumulator) > 0.0f;
  zoom();
  if (had_scroll) {
    m_viewport_scroll_signal = true;
    m_clear_viewport_scroll_signal = true;
  }

  updateViewMatrix();

  if (proj_dirty) {
    updateProjectionMatrix();
  }
}

void EditorCamera::onEvent(Event& event) {
  // engine_player only. Editor Play keeps fly; do not copy a lock there.
  if (g_runtime_global_context.hostMode() == EngineHostMode::Player) {
    return;
  }
  if (m_interaction_locked) {
    return;
  }
  EventDispatcher dispatcher(event);
  dispatcher.dispatch<MouseButtonPressedEvent>(
    [this](MouseButtonPressedEvent& e) { return onMouseButtonPressed(e); });
  dispatcher.dispatch<MouseButtonReleasedEvent>(
    [this](MouseButtonReleasedEvent& e) { return onMouseButtonReleased(e); });
  dispatcher.dispatch<MouseMovedEvent>(
      [this](MouseMovedEvent& e) { return onMouseMoved(e); });
  dispatcher.dispatch<MouseScrolledEvent>(
      [this](MouseScrolledEvent& e) { return onMouseScrolled(e); });
  dispatcher.dispatch<KeyPressedEvent>(
      [this](KeyPressedEvent& e) { return onKeyPressed(e); });
  dispatcher.dispatch<WindowLostFocusEvent>(
      [this](WindowLostFocusEvent& e) { return onWindowLostFocus(e); });
}

bool EditorCamera::onMouseButtonPressed(MouseButtonPressedEvent& event) {
  const Vec2 mouse_position =
      event.hasMousePosition() ? Vec2(event.getX(), event.getY())
                               : getCurrentCursorWindowPosition();
  const bool in_viewport = isWindowPositionInViewport(mouse_position);

  if (event.getMouseButton() == SDL_BUTTON_RIGHT) {
    m_right_drag_started_in_viewport = in_viewport;
    if (in_viewport) {
      m_mouse_delta_accumulator = Vec2(0.0f, 0.0f);
      setInteractionMode(InteractionMode::orbit_camera);
      // Hide the cursor on the next onUpdate. Do not enable SDL relative
      // mouse mode from the press handler (it flushes MOTION and has stalled
      // HWND present until mouse-up).
    }
  } else if (event.getMouseButton() == SDL_BUTTON_MIDDLE) {
    m_middle_drag_started_in_viewport = in_viewport;
    m_mouse_delta_accumulator = Vec2(0.0f, 0.0f);
    m_last_mouse_position = mouse_position;
    m_has_last_mouse_position = in_viewport;
    if (in_viewport && m_interaction_mode != InteractionMode::orbit_camera) {
      setInteractionMode(shiftHeld() ? InteractionMode::pan
                                     : InteractionMode::orbit_origin);
    }
  }

  return false;
}

bool EditorCamera::onMouseButtonReleased(MouseButtonReleasedEvent& event) {
  if (event.getMouseButton() == SDL_BUTTON_RIGHT) {
    m_right_drag_started_in_viewport = false;
  } else if (event.getMouseButton() == SDL_BUTTON_MIDDLE) {
    m_middle_drag_started_in_viewport = false;
    m_mouse_delta_accumulator = Vec2(0.0f, 0.0f);
    m_has_last_mouse_position = false;
  }

  setInteractionMode(desiredMouseMode());
  if (m_window_system &&
      !wantsMouseCapture(m_window_system, m_right_drag_started_in_viewport,
                         m_middle_drag_started_in_viewport)) {
    endMouseCapture();
  }

  return false;
}

bool EditorCamera::onMouseMoved(MouseMovedEvent& event) {
  const bool right_orbit =
      m_right_drag_started_in_viewport &&
      (m_window_system == nullptr ||
       m_window_system->isMouseButtonDown(SDL_BUTTON_RIGHT));
  if (right_orbit) {
    setInteractionMode(InteractionMode::orbit_camera);
    applyOrbitAroundCamera(Vec2(event.getDeltaX(), event.getDeltaY()));
    return false;
  }

  const bool middle_drag =
      m_middle_drag_started_in_viewport &&
      (m_window_system == nullptr ||
       m_window_system->isMouseButtonDown(SDL_BUTTON_MIDDLE));
  if (middle_drag) {
    if (shiftHeld()) {
      setInteractionMode(InteractionMode::pan);
      m_mouse_delta_accumulator += Vec2(event.getDeltaX(), event.getDeltaY());
    } else {
      setInteractionMode(InteractionMode::orbit_origin);
      applyOrbitAroundWorldOrigin(Vec2(event.getDeltaX(), event.getDeltaY()));
    }
    return false;
  }

  const Vec2 current_mouse_position(event.getX(), event.getY());
  if (isWindowPositionInViewport(current_mouse_position)) {
    m_last_mouse_position = current_mouse_position;
    m_has_last_mouse_position = true;
  } else {
    m_has_last_mouse_position = false;
  }

  return false;
}

bool EditorCamera::onMouseScrolled(MouseScrolledEvent& event) {
  const Vec2 mouse_position =
      event.hasMousePosition() ? Vec2(event.getMouseX(), event.getMouseY())
                               : getCurrentCursorWindowPosition();
  if (!isWindowPositionInViewport(mouse_position)) {
    return false;
  }

  m_scroll_delta_accumulator += event.getYOffset();
  m_viewport_scroll_signal = true;
  return false;
}

bool EditorCamera::isViewportInteracting() const {
  if (m_interaction_locked) {
    return false;
  }
  if (m_interaction_mode != InteractionMode::none) {
    return true;
  }
  if (m_viewport_scroll_signal) {
    return true;
  }
  return false;
}

bool EditorCamera::onKeyPressed(KeyPressedEvent& event) {
  if (event.isRepeat()) {
    return false;
  }

  if (event.getKeyCode() == SDLK_F) {
    if (g_runtime_global_context.m_scene_system != nullptr) {
      SceneInstance* active_scene =
          g_runtime_global_context.m_scene_system->getActiveInstance();
      if (active_scene != nullptr) {
        active_scene->ensureWorldMatrices();

        AABB focus_bounds{};
        bool have_focus = false;
        if (g_runtime_global_context.m_editor_selection != nullptr &&
            g_runtime_global_context.m_editor_selection->hasSelection()) {
          have_focus = computeSelectionFocusBounds(
              *active_scene,
              g_runtime_global_context.m_editor_selection->getSelectedIds(),
              focus_bounds);
        }

        // No selection (or empty bounds): frame the whole scene, as before.
        if (!have_focus) {
          if (!active_scene->hasWorldBounds()) {
            active_scene->rebuildWorldBoundsFromMeshes();
          }
          if (active_scene->hasWorldBounds()) {
            focus_bounds = active_scene->getWorldBounds();
            have_focus = true;
          }
        }

        if (have_focus) {
          snapFocusOnAABB(focus_bounds);
          return true;
        }
      }
    }
  }

  return false;
}

bool EditorCamera::onWindowLostFocus(WindowLostFocusEvent& event) {
  (void)event;

  endMouseCapture();

  m_interaction_mode = InteractionMode::none;
  m_right_drag_started_in_viewport = false;
  m_middle_drag_started_in_viewport = false;
  m_mouse_delta_accumulator = Vec2(0.0f, 0.0f);
  m_scroll_delta_accumulator = 0.0f;
  m_has_last_mouse_position = false;
  return false;
}

bool EditorCamera::isWindowPositionInViewport(
    const Vec2& window_position) const {
  if (!m_window_system || !isViewportReady()) {
    return true;
  }

  const eastl::array<float, 2> logical =
      mapWindowPointerToLogical(m_window_system, window_position.x, window_position.y);
  const float min_x = static_cast<float>(m_viewport_origin_x);
  const float min_y = static_cast<float>(m_viewport_origin_y);
  const float max_x = min_x + m_viewport_width;
  const float max_y = min_y + m_viewport_height;
  return logical[0] >= min_x && logical[0] <= max_x && logical[1] >= min_y &&
         logical[1] <= max_y;
}

Vec2 EditorCamera::windowToViewportLocal(const Vec2& window_position) const {
  if (!isViewportReady()) {
    return window_position;
  }

  const eastl::array<float, 2> logical =
      mapWindowPointerToLogical(m_window_system, window_position.x, window_position.y);
  return Vec2(logical[0] - static_cast<float>(m_viewport_origin_x),
              logical[1] - static_cast<float>(m_viewport_origin_y));
}

bool EditorCamera::isLogicalPositionInViewport(
    const Vec2& logical_position) const {
  if (!isViewportReady()) {
    return true;
  }
  return Blunder::isLogicalPositionInViewport(
      logical_position,
      Vec2(static_cast<float>(m_viewport_origin_x),
           static_cast<float>(m_viewport_origin_y)),
      m_viewport_logical_width, m_viewport_logical_height);
}

Vec2 EditorCamera::logicalToViewportLocal(const Vec2& logical_position) const {
  if (!isViewportReady()) {
    return logical_position;
  }
  return Blunder::logicalToViewportLocal(
      logical_position, Vec2(static_cast<float>(m_viewport_origin_x),
                             static_cast<float>(m_viewport_origin_y)));
}

Vec2 EditorCamera::viewportLocalToNdc(const Vec2& viewport_position) const {
  return viewportLocalToClipNdc(viewport_position, m_viewport_logical_width,
                                m_viewport_logical_height);
}

glm::ivec2 EditorCamera::windowToViewportRenderPixel(
    const Vec2& window_position) const {
  const Vec2 local = windowToViewportLocal(window_position);
  if (!isViewportReady() || m_viewport_logical_width <= 0.0f ||
      m_viewport_logical_height <= 0.0f) {
    return glm::ivec2(static_cast<int32_t>(local.x),
                      static_cast<int32_t>(local.y));
  }

  const float scale_x = m_viewport_width / m_viewport_logical_width;
  const float scale_y = m_viewport_height / m_viewport_logical_height;
  return glm::ivec2(static_cast<int32_t>(local.x * scale_x),
                    static_cast<int32_t>(local.y * scale_y));
}

Ray EditorCamera::makeRayFromWindowPosition(const Vec2& window_position) const {
  return unprojectViewportRay(
      viewportLocalToNdc(windowToViewportLocal(window_position)), m_view_matrix,
      m_projection_matrix, m_position,
      m_projection_mode == ProjectionMode::orthographic);
}

Ray EditorCamera::makeRayFromLogicalPosition(const Vec2& logical_position) const {
  return unprojectViewportRay(
      viewportLocalToNdc(logicalToViewportLocal(logical_position)),
      m_view_matrix, m_projection_matrix, m_position,
      m_projection_mode == ProjectionMode::orthographic);
}

void EditorCamera::setViewportRect(const int32_t x, const int32_t y,
                                   const float logical_width,
                                   const float logical_height,
                                   const float render_width,
                                   const float render_height) {
  m_viewport_origin_x = x;
  m_viewport_origin_y = y;
  if (logical_width > 0.0f && logical_height > 0.0f) {
    m_viewport_logical_width = logical_width;
    m_viewport_logical_height = logical_height;
  }
  setViewportSize(render_width, render_height);
}

void EditorCamera::setViewportSize(float width, float height) {
  if (width <= 0.0f || height <= 0.0f) {
    return;
  }

  m_viewport_width = width;
  m_viewport_height = height;
  updateProjectionMatrix();
}

void EditorCamera::setVerticalFov(float vertical_fov_radians) {
  m_vertical_fov = vertical_fov_radians;
  updateProjectionMatrix();
}

void EditorCamera::setProjectionMode(ProjectionMode mode) {
  if (m_target_projection_mode == mode) {
    return;
  }

  const float half_fov_tan = std::tan(m_vertical_fov * 0.5f);
  if (mode == ProjectionMode::orthographic) {
    // Match the visible world height from the current perspective orbit.
    const float visible_height =
        2.0f * m_distance * std::max(half_fov_tan, 1e-4f);
    m_ortho_size = std::clamp(visible_height, 0.5f, k_max_ortho_size);
  }

  m_target_projection_mode = mode;
  updateProjectionMatrix();

  LOG_INFO("[EditorCamera] projection mode transition started to {} (distance={:.2f}, ortho_size={:.2f})",
           m_target_projection_mode == ProjectionMode::perspective ? "perspective"
                                                                   : "orthographic",
           m_distance, m_ortho_size);
}

void EditorCamera::toggleProjectionMode() {
  setProjectionMode(m_target_projection_mode == ProjectionMode::perspective
                        ? ProjectionMode::orthographic
                        : ProjectionMode::perspective);
}

void EditorCamera::startParamAnimation(const Vec3& target_focal_point,
                                       float target_distance,
                                       float target_pitch,
                                       float target_yaw) {
  m_is_animating_params = true;
  m_param_transition_time = 0.0f;
  m_param_transition_duration = 0.4f;

  m_start_focal_point = m_focal_point;
  m_target_focal_point = target_focal_point;

  m_start_distance = m_distance;
  m_target_distance = target_distance;

  m_start_pitch = m_pitch;
  m_target_pitch = target_pitch;

  m_start_yaw = m_yaw;
  m_target_yaw = target_yaw;
}

void EditorCamera::alignToAxisView(uint32_t axis_index, bool positive) {
  if (axis_index > 2) {
    return;
  }

  Vec3 world_axis(0.0f);
  world_axis[static_cast<int>(axis_index)] = 1.0f;
  const Vec3 view_forward = positive ? -world_axis : world_axis;

  float target_pitch = std::asin(std::clamp(view_forward.z, -1.0f, 1.0f));
  float target_yaw = std::atan2(view_forward.y, view_forward.x);
  target_pitch = std::clamp(target_pitch, k_min_pitch, k_max_pitch);

  startParamAnimation(m_focal_point, m_distance, target_pitch, target_yaw);
  setProjectionMode(ProjectionMode::orthographic); // Switch smoothly to ortho view

  static constexpr const char* k_axis_names[3] = {"X", "Y", "Z"};
  LOG_INFO("[EditorCamera] aligned smoothly to {}{} axis view",
           positive ? "+" : "-", k_axis_names[axis_index]);
}

void EditorCamera::alignToIsometricView() {
  // Classic dimetric elevation on Z-up XY ground (Unity scene-view Iso).
  constexpr float k_iso_elevation = 0.615479709686432f;  // atan(sqrt(2)) ≈ 35.264°
  float target_yaw = glm::radians(45.0f);
  float target_pitch = -k_iso_elevation;
  target_pitch = std::clamp(target_pitch, k_min_pitch, k_max_pitch);

  startParamAnimation(m_focal_point, m_distance, target_pitch, target_yaw);
  LOG_INFO("[EditorCamera] aligned smoothly to isometric view (yaw=45°, pitch={:.1f}°)",
           glm::degrees(target_pitch));
}

void EditorCamera::alignToDefaultPerspectiveView() {
  // Keep yaw; reset elevation to editor default (+30°) so Persp ≠ Iso oblique.
  const float k_default_pitch = glm::radians(30.0f);
  float target_pitch = k_default_pitch;
  target_pitch = std::clamp(target_pitch, k_min_pitch, k_max_pitch);

  startParamAnimation(m_focal_point, m_distance, target_pitch, m_yaw);
  LOG_INFO("[EditorCamera] aligned smoothly to default perspective view (pitch={:.1f}°)",
           glm::degrees(target_pitch));
}

void EditorCamera::beginMouseCapture() {
  if (!m_window_system) {
    return;
  }

  m_window_system->setFocusMode(true);
  traceInputPresent("capture-begin", "{\"relative\":0}");
}

void EditorCamera::endMouseCapture() {
  if (!m_window_system) {
    return;
  }

  m_window_system->setFocusMode(false);
  traceInputPresent("capture-end", "{\"relative\":0}");
}

Vec2 EditorCamera::getCurrentCursorWindowPosition() const {
  float cursor_x = 0.0f;
  float cursor_y = 0.0f;
  SDL_GetMouseState(&cursor_x, &cursor_y);
  return Vec2(cursor_x, cursor_y);
}

bool EditorCamera::isViewportReady() const {
  return m_viewport_width > 0.0f && m_viewport_height > 0.0f;
}

bool EditorCamera::isCursorInViewport() const {
  return isWindowPositionInViewport(getCurrentCursorWindowPosition());
}

bool EditorCamera::shiftHeld() const {
  return (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
}

EditorCamera::InteractionMode EditorCamera::desiredMouseMode() const {
  const bool right_down =
      m_right_drag_started_in_viewport &&
      (m_window_system == nullptr ||
       m_window_system->isMouseButtonDown(SDL_BUTTON_RIGHT));
  if (right_down) {
    return InteractionMode::orbit_camera;
  }
  const bool middle_down =
      m_middle_drag_started_in_viewport &&
      (m_window_system == nullptr ||
       m_window_system->isMouseButtonDown(SDL_BUTTON_MIDDLE));
  if (middle_down) {
    return shiftHeld() ? InteractionMode::pan : InteractionMode::orbit_origin;
  }
  return InteractionMode::none;
}

void EditorCamera::setInteractionMode(InteractionMode mode) {
  if (mode == m_interaction_mode) {
    return;
  }
  m_mouse_delta_accumulator = Vec2(0.0f, 0.0f);
  m_has_last_mouse_position = false;
  m_interaction_mode = mode;
  if (mode == InteractionMode::orbit_origin) {
    beginOrbitAroundOrigin();
  }
}

void EditorCamera::beginOrbitAroundOrigin() {
  // Keep the current eye and look-at. Re-aiming at (0,0,0) here framed the
  // origin-grid gizmo cluster on button-down even though drag should tumble
  // around world origin from wherever the camera already is.
  m_is_animating_params = false;
}

void EditorCamera::applyOrbitAroundWorldOrigin(const Vec2& mouse_delta) {
  if (mouse_delta.x == 0.0f && mouse_delta.y == 0.0f) {
    return;
  }

  m_is_animating_params = false;
  const Vec3 old_right = m_right_direction;
  const Vec3 old_up = m_up_direction;
  const Vec3 old_forward = m_forward_direction;
  m_yaw -= mouse_delta.x * k_free_look_rotate_speed;
  m_pitch -= mouse_delta.y * k_free_look_rotate_speed;
  m_pitch = std::clamp(m_pitch, k_min_pitch, k_max_pitch);
  updateDirectionVectors();

  const Mat3 old_basis(old_right, old_up, -old_forward);
  const Mat3 new_basis(m_right_direction, m_up_direction, -m_forward_direction);
  const Mat3 rotate_around_origin = new_basis * glm::transpose(old_basis);
  m_focal_point = rotate_around_origin * m_focal_point;

  char data[176];
  std::snprintf(data, sizeof(data),
                "{\"dx\":%.2f,\"dy\":%.2f,\"yaw\":%.4f,\"pitch\":%.4f,"
                "\"pivot\":\"world-origin\"}",
                mouse_delta.x, mouse_delta.y, m_yaw, m_pitch);
  traceInputPresent("orbit-delta", data);
}

void EditorCamera::applyOrbitAroundFocal(const Vec2& mouse_delta) {
  if (mouse_delta.x == 0.0f && mouse_delta.y == 0.0f) {
    return;
  }

  m_is_animating_params = false;
  m_yaw -= mouse_delta.x * k_free_look_rotate_speed;
  m_pitch -= mouse_delta.y * k_free_look_rotate_speed;
  m_pitch = std::clamp(m_pitch, k_min_pitch, k_max_pitch);
  updateDirectionVectors();
  char data[160];
  std::snprintf(data, sizeof(data),
                "{\"dx\":%.2f,\"dy\":%.2f,\"yaw\":%.4f,\"pitch\":%.4f}",
                mouse_delta.x, mouse_delta.y, m_yaw, m_pitch);
  traceInputPresent("orbit-delta", data);
}

void EditorCamera::applyOrbitAroundCamera(const Vec2& mouse_delta) {
  if (mouse_delta.x == 0.0f && mouse_delta.y == 0.0f) {
    return;
  }

  m_is_animating_params = false;
  const Vec3 pivot = m_position;
  m_yaw -= mouse_delta.x * k_free_look_rotate_speed;
  m_pitch -= mouse_delta.y * k_free_look_rotate_speed;
  m_pitch = std::clamp(m_pitch, k_min_pitch, k_max_pitch);
  updateDirectionVectors();
  m_focal_point = pivot + m_forward_direction * m_distance;
  updateViewMatrix();
  char data[176];
  std::snprintf(
      data, sizeof(data),
      "{\"dx\":%.2f,\"dy\":%.2f,\"yaw\":%.4f,\"pitch\":%.4f,\"pivot\":\"camera\"}",
      mouse_delta.x, mouse_delta.y, m_yaw, m_pitch);
  traceInputPresent("orbit-delta", data);
}

void EditorCamera::updateDirectionVectors() {
  const Vec3 world_up = kWorldUp;
  m_forward_direction.x = cos(m_pitch) * cos(m_yaw);
  m_forward_direction.y = cos(m_pitch) * sin(m_yaw);
  m_forward_direction.z = sin(m_pitch);
  m_forward_direction = glm::normalize(m_forward_direction);

  m_right_direction = glm::normalize(glm::cross(m_forward_direction, world_up));
  m_up_direction = glm::normalize(glm::cross(m_right_direction, m_forward_direction));
}

void EditorCamera::applyKeyboardFlyMovement(float delta_time,
                                          const bool* keyboard_state) {
  if (m_interaction_locked || !keyboard_state) {
    return;
  }

  const Vec3 world_up = kWorldUp;
  float move_speed = k_free_look_move_speed;
  if (keyboard_state[SDL_SCANCODE_LSHIFT] ||
      keyboard_state[SDL_SCANCODE_RSHIFT]) {
    move_speed *= k_free_look_sprint_multiplier;
  }

  Vec3 movement(0.0f, 0.0f, 0.0f);
  if (keyboard_state[SDL_SCANCODE_W]) {
    movement += m_forward_direction;
  }
  if (keyboard_state[SDL_SCANCODE_S]) {
    movement -= m_forward_direction;
  }
  if (keyboard_state[SDL_SCANCODE_D]) {
    movement += m_right_direction;
  }
  if (keyboard_state[SDL_SCANCODE_A]) {
    movement -= m_right_direction;
  }
  if (keyboard_state[SDL_SCANCODE_E]) {
    movement += world_up;
  }
  if (keyboard_state[SDL_SCANCODE_Q]) {
    movement -= world_up;
  }

  if (movement == Vec3(0.0f, 0.0f, 0.0f)) {
    return;
  }

  m_focal_point += glm::normalize(movement) * move_speed * delta_time;
}

void EditorCamera::pan() {
  m_is_animating_params = false; // Interrupted by pan
  const float distance_factor =
      m_projection_mode == ProjectionMode::orthographic
          ? std::max(m_ortho_size, 1.0f)
          : std::max(m_distance, 1.0f);
  const float pan_scale = k_pan_speed * distance_factor;
  const float pan_x = -m_mouse_delta_accumulator.x * pan_scale;
  const float pan_y = m_mouse_delta_accumulator.y * pan_scale;
  m_focal_point += m_right_direction * pan_x;
  m_focal_point += m_up_direction * pan_y;
  m_mouse_delta_accumulator = Vec2(0.0f, 0.0f);
}

void EditorCamera::zoom() {
  if (m_scroll_delta_accumulator == 0.0f) {
    return;
  }

  m_is_animating_params = false; // Interrupted by zoom
  const float zoom_factor = 1.0f - m_scroll_delta_accumulator * 0.1f;
  m_distance *= std::max(zoom_factor, 0.01f);
  m_distance = std::clamp(m_distance, k_min_orbit_distance, k_max_orbit_distance);

  if (m_projection_mode == ProjectionMode::orthographic) {
    const float half_fov_tan = std::tan(m_vertical_fov * 0.5f);
    m_ortho_size = 2.0f * m_distance * std::max(half_fov_tan, 1e-4f);
    m_ortho_size = std::clamp(m_ortho_size, k_min_ortho_size, k_max_ortho_size);
    updateProjectionMatrix();
  }
  m_scroll_delta_accumulator = 0.0f;
}

void EditorCamera::updateViewMatrix() {
  updateDirectionVectors();
  m_position = m_focal_point - m_forward_direction * m_distance;
  m_view_matrix = glm::lookAt(m_position, m_focal_point, m_up_direction);
}

void EditorCamera::updateProjectionMatrix() {
  const float aspect = m_viewport_width / m_viewport_height;
  const float near_clip = getNearClip();

  // Calculate perspective projection matrix
  Mat4 persp = glm::perspectiveZO(m_vertical_fov, aspect, near_clip, m_far_clip);
  persp[1][1] *= -1.0f;

  // Calculate matching orthographic projection matrix
  const float half_fov_tan = std::tan(m_vertical_fov * 0.5f);
  const float target_ortho_size = 2.0f * m_distance * std::max(half_fov_tan, 1e-4f);
  const float ortho_half_h = target_ortho_size * 0.5f;
  const float ortho_half_w = ortho_half_h * aspect;
  Mat4 ortho = glm::orthoZO(-ortho_half_w, ortho_half_w, -ortho_half_h, ortho_half_h,
                            near_clip, m_far_clip);
  ortho[1][1] *= -1.0f;

  // Cubic ease-in-out easing for projection transition
  float t = m_projection_transition_t;
  float smooth_t = t * t * (3.0f - 2.0f * t);

  m_projection_matrix = (1.0f - smooth_t) * persp + smooth_t * ortho;
}

void EditorCamera::focusOnAABB(const AABB& bounds) {
  const glm::vec3 extents = bounds.extents();
  const float radius = glm::length(extents);
  float target_distance = std::max(radius * 2.5f, 1.0f);
  Vec3 target_focal_point = bounds.center();

  startParamAnimation(target_focal_point, target_distance, m_pitch, m_yaw);
  LOG_INFO("[EditorCamera] focusing smoothly on AABB center=({}, {}, {}) distance={}",
           target_focal_point.x, target_focal_point.y, target_focal_point.z, target_distance);
}

void EditorCamera::snapPlaceInsideAABB(const AABB& bounds) {
  constexpr float k_eye_height = 1.7f;
  constexpr float k_look_ahead = 6.0f;

  const Vec3 center = bounds.center();
  const float eye_z = bounds.min.z + k_eye_height;
  const Vec3 position(center.x, center.y, eye_z);

  Vec3 look_target = center;
  const Vec3 size = bounds.size();
  if (size.x >= size.y) {
    look_target = Vec3(center.x + k_look_ahead, center.y, eye_z);
  } else {
    look_target = Vec3(center.x, center.y + k_look_ahead, eye_z);
  }

  Vec3 forward = look_target - position;
  const float distance = glm::length(forward);
  if (distance < 1e-4f) {
    return;
  }
  forward /= distance;

  m_focal_point = look_target;
  m_distance = distance;
  m_pitch = std::asin(std::clamp(forward.z, -1.0f, 1.0f));
  m_yaw = std::atan2(forward.y, forward.x);
  m_is_animating_params = false;
  m_param_transition_time = 0.0f;
  updateDirectionVectors();
  updateViewMatrix();
  LOG_INFO("[EditorCamera] snap place-inside AABB eye=({}, {}, {}) target=({}, {}, {})",
           position.x, position.y, position.z, look_target.x, look_target.y,
           look_target.z);
}

void EditorCamera::snapFocusOnAABB(const AABB& bounds) {
  const glm::vec3 extents = bounds.extents();
  const Vec3 center = bounds.center();
  const Vec3 size = bounds.size();
  const float radius = glm::length(extents);

  m_is_animating_params = false;
  m_param_transition_time = 0.0f;

  m_focal_point = center;
  const bool large_scene = glm::max(size.x, size.y) > 8.0f;
  // Centimetre Sponza AABB is ~3700 across. Positive pitch puts the eye
  // *below* the courtyard; 1.25*radius then parks inside a wing so gizmos
  // sit on the origin grid and the building is a corner slab. Look down from
  // a 3/4 at 3.4*radius so the whole mesh stays in frame.
  // Small selections (dog ~1–2 m) must zoom in: the old 10 m floor left F
  // looking like a no-op when framing Chocomel / other metre-scale entities.
  // Positive pitch puts the eye *below* the pivot (Z-up); for metre props that
  // parks underground looking up into fog. Use a 3/4 look-down for both sizes.
  if (large_scene) {
    m_distance = std::max(radius * 3.4f, 6.0f);
    m_pitch = glm::radians(-32.0f);
  } else {
    // FOV fit so metre-scale selections (dog CCT ~1–2 m) fill the Viewport
    // instead of sitting as a speck under a fixed radius*2.5 heuristic.
    const float aspect =
        std::max(m_viewport_width / std::max(m_viewport_height, 1e-4f), 1e-4f);
    const float half_v = std::max(m_vertical_fov * 0.5f, 1e-4f);
    const float half_h = std::atan(std::tan(half_v) * aspect);
    const float max_half =
        std::max({extents.x, extents.y, extents.z, 1e-4f});
    const float dist_v = max_half / std::tan(half_v);
    const float dist_h = max_half / std::tan(half_h);
    m_distance = std::max(std::max(dist_v, dist_h) * 1.25f, 0.5f);
    m_pitch = glm::radians(-28.0f);
  }
  m_yaw = glm::radians(-48.0f);
  updateDirectionVectors();
  updateViewMatrix();
  updateProjectionMatrix();

  for (int attempt = 0; attempt < 8 && bounds.contains(m_position); ++attempt) {
    m_distance *= 1.2f;
    updateDirectionVectors();
    updateViewMatrix();
  }

  // Keep the eye above the framed volume. Large scenes need a taller floor so
  // centimetre Sponza does not park inside a wing; dog-scale uses a soft pad.
  const float min_eye_z =
      large_scene ? bounds.min.z + glm::max(size.z * 0.12f, 2.0f)
                  : bounds.min.z + glm::max(size.z * 0.35f, radius * 0.6f);
  if (m_position.z < min_eye_z) {
    m_position.z = min_eye_z;
    Vec3 to_focal = m_focal_point - m_position;
    m_distance = glm::length(to_focal);
    if (m_distance > 1e-4f) {
      const Vec3 forward = to_focal / m_distance;
      m_pitch = std::asin(std::clamp(forward.z, -1.0f, 1.0f));
      m_yaw = std::atan2(forward.y, forward.x);
      updateDirectionVectors();
      updateViewMatrix();
    }
  }

  if (getLogSystem()) {
    LOG_INFO("[EditorCamera] snap focus on AABB center=({}, {}, {}) distance={} eye=({}, {}, {})",
             m_focal_point.x, m_focal_point.y, m_focal_point.z, m_distance, m_position.x,
             m_position.y, m_position.z);
  }
  invalidateGpuDrivenHiZAfterCameraSnap();
}

void EditorCamera::setLookAt(const Vec3& position, const Vec3& target) {
  Vec3 forward = target - position;
  const float distance = glm::distance(position, target);
  if (distance < 1e-4f) {
    return;
  }

  forward /= distance;
  float target_pitch = std::asin(std::clamp(forward.z, -1.0f, 1.0f));
  float target_yaw = std::atan2(forward.y, forward.x);

  startParamAnimation(target, distance, target_pitch, target_yaw);
  LOG_INFO("[EditorCamera] look-at position smoothly transition to Target=({}, {}, {}) Position=({}, {}, {})",
           target.x, target.y, target.z, position.x, position.y, position.z);
}

void EditorCamera::orbitAroundWorldOrigin(const Vec2& mouse_delta) {
  applyOrbitAroundWorldOrigin(mouse_delta);
  updateViewMatrix();
}

void EditorCamera::orbitAroundCamera(const Vec2& mouse_delta) {
  applyOrbitAroundCamera(mouse_delta);
}

void EditorCamera::panByMouseDelta(const Vec2& mouse_delta) {
  m_mouse_delta_accumulator = mouse_delta;
  pan();
  updateViewMatrix();
}

void EditorCamera::zoomByWheel(float wheel_delta) {
  m_scroll_delta_accumulator = wheel_delta;
  zoom();
  updateViewMatrix();
}

void EditorCamera::snapLookAt(const Vec3& position, const Vec3& target) {
  Vec3 forward = target - position;
  const float distance = glm::distance(position, target);
  if (distance < 1e-4f) {
    return;
  }
  forward /= distance;
  m_focal_point = target;
  m_distance = distance;
  m_pitch = std::clamp(std::asin(std::clamp(forward.z, -1.0f, 1.0f)), k_min_pitch,
                       k_max_pitch);
  m_yaw = std::atan2(forward.y, forward.x);
  m_is_animating_params = false;
  m_param_transition_time = 0.0f;
  updateDirectionVectors();
  updateViewMatrix();
  updateProjectionMatrix();
  invalidateGpuDrivenHiZAfterCameraSnap();
}

void EditorCamera::placeInsideAABB(const AABB& bounds) {
  constexpr float k_eye_height = 1.7f;
  constexpr float k_look_ahead = 6.0f;

  const Vec3 center = bounds.center();
  const float eye_z = bounds.min.z + k_eye_height;
  const Vec3 position(center.x, center.y, eye_z);

  Vec3 look_target = center;
  const Vec3 size = bounds.size();
  if (size.x >= size.y) {
    look_target = Vec3(center.x + k_look_ahead, center.y, eye_z);
  } else {
    look_target = Vec3(center.x, center.y + k_look_ahead, eye_z);
  }

  setLookAt(position, look_target);
}

}  // namespace Blunder
