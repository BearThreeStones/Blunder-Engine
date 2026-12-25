#include "editor/src/editor_viewport_controller.h"

#include <algorithm>
#include <cstdlib>

#include "runtime/core/base/macro.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/headless_camera_math.h"
#include "runtime/function/render/overlay/camera_preview_resolve.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/scene_instance.h"

namespace Blunder {

EditorViewportController::EditorViewportController(WindowSystem* window_system)
    : m_camera(eastl::make_unique<EditorCamera>(window_system)) {}

void EditorViewportController::attachToContext(RuntimeGlobalContext& ctx) {
  if (ctx.m_render_system) {
    ctx.m_render_system->setEditorViewportCamera(this);
  }
}

void EditorViewportController::detachFromContext(RuntimeGlobalContext& ctx) {
  if (ctx.m_render_system &&
      ctx.m_render_system->editorViewportCamera() == this) {
    ctx.m_render_system->setEditorViewportCamera(nullptr);
  }
}

RenderView EditorViewportController::currentRenderView() const {
  return m_camera ? m_camera->currentRenderView() : RenderView{};
}

ProjectionMode EditorViewportController::getProjectionMode() const {
  return m_camera ? m_camera->getProjectionMode() : ProjectionMode::perspective;
}

bool EditorViewportController::isViewportInteracting() const {
  return m_camera && m_camera->isViewportInteracting();
}

bool EditorViewportController::isInteractionLocked() const {
  return m_camera && m_camera->isInteractionLocked();
}

void EditorViewportController::setViewportRect(const ViewportRect& rect) {
  if (m_camera) {
    m_camera->setViewportRect(rect);
  }
}

void EditorViewportController::onUpdate(float delta_time) {
  if (m_camera) {
    m_camera->onUpdate(delta_time);
  }
}

void EditorViewportController::onEvent(Event& event) {
  if (m_camera) {
    m_camera->onEvent(event);
  }
}

void EditorViewportController::requestSceneFocus() {
  m_pending_scene_camera_focus = true;
  m_refocus_when_mesh_draws_ready = true;
}

RenderView EditorViewportController::tickViewport(float delta_time,
                                                  const ViewportRect& viewport,
                                                  SceneInstance* active_scene,
                                                  bool& out_force_redraw) {
  out_force_redraw = false;
  if (!m_camera) {
    return RenderView{};
  }

  m_camera->setViewportRect(viewport);
  m_camera->onUpdate(delta_time);

  Vec3 lookat_eye;
  Vec3 lookat_target;
  const bool has_lookat = parseLookatEnv(std::getenv("BLUNDER_EDITOR_LOOKAT"),
                                         lookat_eye, lookat_target);
  const bool wants_scene_focus =
      m_pending_scene_camera_focus || m_refocus_when_mesh_draws_ready;
  if (wants_scene_focus && !has_lookat && active_scene != nullptr) {
    active_scene->ensureWorldMatrices();
    const float aspect = std::max(
        viewport.render_width / std::max(viewport.render_height, 1.0f), 1e-4f);
    Vec3 initial_eye(0.0f);
    Vec3 initial_target(0.0f);
    if (resolveEditorInitialCameraLookAt(*active_scene, aspect, initial_eye,
                                         initial_target)) {
      m_camera->snapLookAt(initial_eye, initial_target);
      LOG_INFO(
          "[EditorCamera] snap focus on scene camera eye=({}, {}, {}) "
          "target=({}, {}, {})",
          initial_eye.x, initial_eye.y, initial_eye.z, initial_target.x,
          initial_target.y, initial_target.z);
      m_pending_scene_camera_focus = false;
      m_refocus_when_mesh_draws_ready = false;
    } else {
      if (!active_scene->hasWorldBounds()) {
        active_scene->rebuildWorldBoundsFromMeshes();
      }
      if (active_scene->hasWorldBounds()) {
        m_camera->snapFocusOnAABB(active_scene->getWorldBounds());
        m_pending_scene_camera_focus = false;
        m_refocus_when_mesh_draws_ready = false;
      }
    }
  }

  // LOOKAT must snap even before mesh draws exist. Waiting on draws plus
  // zero-copy camera-only skip leaves the presented image on the origin
  // grid while Unique gizmos sit on the courtyard.
  if (has_lookat && !m_lookat_applied) {
    m_lookat_applied = true;
    m_lookat_hold_frames = 12;
    m_pending_scene_camera_focus = false;
    m_refocus_when_mesh_draws_ready = false;
    m_camera->snapLookAt(lookat_eye, lookat_target);
  }
  if (m_lookat_hold_frames > 0) {
    --m_lookat_hold_frames;
    out_force_redraw = true;
  }

  return m_camera->currentRenderView();
}

void EditorViewportController::setProjectionMode(ProjectionMode mode) {
  if (m_camera) {
    m_camera->setProjectionMode(mode);
  }
}

void EditorViewportController::toggleProjectionMode() {
  if (m_camera) {
    m_camera->toggleProjectionMode();
  }
}

void EditorViewportController::alignToAxisView(uint32_t axis_index,
                                               bool positive) {
  if (m_camera) {
    m_camera->alignToAxisView(axis_index, positive);
  }
}

void EditorViewportController::setLookAt(const Vec3& position,
                                         const Vec3& target) {
  if (m_camera) {
    m_camera->setLookAt(position, target);
  }
}

void EditorViewportController::setVerticalFov(float vertical_fov_radians) {
  if (m_camera) {
    m_camera->setVerticalFov(vertical_fov_radians);
  }
}

void EditorViewportController::snapFocusOnAABB(const AABB& bounds) {
  if (m_camera) {
    m_camera->snapFocusOnAABB(bounds);
  }
}

void EditorViewportController::snapLookAt(const Vec3& position,
                                          const Vec3& target) {
  if (m_camera) {
    m_camera->snapLookAt(position, target);
  }
}

void EditorViewportController::acquireInteractionLock(
    ViewportCameraLockReason reason) {
  if (m_camera) {
    m_camera->acquireInteractionLock(reason);
  }
}

void EditorViewportController::releaseInteractionLock(
    ViewportCameraLockReason reason) {
  if (m_camera) {
    m_camera->releaseInteractionLock(reason);
  }
}

}  // namespace Blunder
