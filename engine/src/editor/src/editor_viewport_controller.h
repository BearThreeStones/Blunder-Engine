#pragma once

#include "EASTL/unique_ptr.h"

#include "editor/src/editor_camera.h"
#include "runtime/function/render/i_editor_viewport_camera.h"

namespace Blunder {

class RuntimeGlobalContext;
class SceneInstance;
class WindowSystem;

/// Editor-only viewport controller that owns EditorCamera, implements
/// IEditorViewportCamera, and drives editor viewport input, onUpdate,
/// BLUNDER_EDITOR_LOOKAT, and scene AABB focus.
class EditorViewportController final : public IEditorViewportCamera {
 public:
  explicit EditorViewportController(WindowSystem* window_system);
  ~EditorViewportController() override = default;

  void attachToContext(RuntimeGlobalContext& ctx);
  void detachFromContext(RuntimeGlobalContext& ctx);

  EditorCamera* camera() const { return m_camera.get(); }

  RenderView currentRenderView() const override;
  ProjectionMode getProjectionMode() const override;
  bool isViewportInteracting() const override;
  bool isInteractionLocked() const override;

  void setViewportRect(const ViewportRect& rect) override;
  void onUpdate(float delta_time) override;
  void onEvent(Event& event) override;
  void requestSceneFocus() override;
  RenderView tickViewport(float delta_time, const ViewportRect& viewport,
                          SceneInstance* active_scene,
                          bool& out_force_redraw) override;

  void setProjectionMode(ProjectionMode mode) override;
  void toggleProjectionMode() override;
  void alignToAxisView(uint32_t axis_index, bool positive) override;
  void setLookAt(const Vec3& position, const Vec3& target) override;
  void setVerticalFov(float vertical_fov_radians) override;
  void snapFocusOnAABB(const AABB& bounds) override;
  void snapLookAt(const Vec3& position, const Vec3& target) override;

  void acquireInteractionLock(ViewportCameraLockReason reason) override;
  void releaseInteractionLock(ViewportCameraLockReason reason) override;

 private:
  eastl::unique_ptr<EditorCamera> m_camera;
  bool m_pending_scene_camera_focus{false};
  bool m_refocus_when_mesh_draws_ready{false};
  bool m_lookat_applied{false};
  int m_lookat_hold_frames{0};
};

}  // namespace Blunder
