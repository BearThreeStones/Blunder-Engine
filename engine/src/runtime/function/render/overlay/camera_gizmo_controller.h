#pragma once

#include "runtime/core/math/math_types.h"
#include "runtime/function/render/overlay/camera_gizmo_hit_test.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class Event;
class IEditorViewportCamera;
struct RenderView;

class CameraGizmoController final {
 public:
  bool isDragging() const { return m_active_handle != CameraGizmoHandleKind::none; }
  void cancelInteraction(IEditorViewportCamera* camera = nullptr);

  void onEvent(Event& event, IEditorViewportCamera& camera);

 private:
  void beginCameraLock(IEditorViewportCamera& camera);
  void endCameraLock(IEditorViewportCamera* camera);
  void requestViewportRedraw() const;
  void syncInspectorLive() const;

  bool onMousePressed(Event& event, IEditorViewportCamera& camera);
  bool onMouseReleased(Event& event, IEditorViewportCamera& camera);
  bool onMouseMoved(Event& event, IEditorViewportCamera& camera);

  void applyFovDrag(const RenderView& view, const Vec2& window_pos);
  void applyClipDrag(const RenderView& view, const Vec2& window_pos, bool near_clip);

  CameraGizmoHandleKind m_active_handle{CameraGizmoHandleKind::none};
  EntityId m_entity_id{k_invalid_entity_id};
  CameraComponent m_camera_at_drag_start{};
  bool m_holds_camera_lock{false};
};

}  // namespace Blunder
