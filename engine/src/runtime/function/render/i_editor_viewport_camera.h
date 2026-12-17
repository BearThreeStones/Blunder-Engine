#pragma once

#include <cstdint>

#include "runtime/core/math/geometry.h"
#include "runtime/core/math/math_types.h"
#include "runtime/function/render/render_view.h"

namespace Blunder {

class Event;
class SceneInstance;

enum class ViewportCameraLockReason : uint32_t {
  transform_gizmo = 0,
  camera_gizmo = 1,
  external = 2,
};

/// Thin pure-virtual viewport camera interface for runtime editor UI and
/// gizmo controllers. Player never registers an implementation (nullptr).
class IEditorViewportCamera {
 public:
  virtual ~IEditorViewportCamera() = default;

  virtual RenderView currentRenderView() const = 0;
  virtual ProjectionMode getProjectionMode() const = 0;
  virtual bool isViewportInteracting() const = 0;
  virtual bool isInteractionLocked() const = 0;

  virtual void setViewportRect(const ViewportRect& rect) = 0;
  virtual void onUpdate(float delta_time) = 0;
  virtual void onEvent(Event& event) = 0;
  virtual void requestSceneFocus() = 0;
  virtual RenderView tickViewport(float delta_time, const ViewportRect& viewport,
                                  SceneInstance* active_scene,
                                  bool& out_force_redraw) = 0;

  virtual void setProjectionMode(ProjectionMode mode) = 0;
  virtual void toggleProjectionMode() = 0;
  virtual void alignToAxisView(uint32_t axis_index, bool positive) = 0;
  virtual void setLookAt(const Vec3& position, const Vec3& target) = 0;
  virtual void setVerticalFov(float vertical_fov_radians) = 0;
  virtual void snapFocusOnAABB(const AABB& bounds) = 0;
  virtual void snapLookAt(const Vec3& position, const Vec3& target) = 0;

  virtual void acquireInteractionLock(ViewportCameraLockReason reason) = 0;
  virtual void releaseInteractionLock(ViewportCameraLockReason reason) = 0;
};

}  // namespace Blunder
