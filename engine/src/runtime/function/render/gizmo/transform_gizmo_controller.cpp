#include "runtime/function/render/gizmo/transform_gizmo_controller.h"

#include <SDL3/SDL.h>

#include "runtime/core/event/event.h"
#include "runtime/core/event/key_event.h"
#include "runtime/core/event/mouse_event.h"
#include "runtime/core/math/geometry.h"
#include "runtime/function/editor/editor_scene_edit_system.h"
#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/editor/document_history.h"
#include "runtime/function/editor/document_history_helpers.h"
#include "runtime/function/editor/editor_commands.h"
#include "runtime/function/editor/hierarchy_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/i_editor_viewport_camera.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/render_view.h"
#include "runtime/function/render/transform_edit_viewport_notify.h"
#include "runtime/function/render/viewport_unproject.h"
#include "runtime/function/render/gizmo/transform_gizmo_pick.h"
#include "runtime/function/render/overlay/light_gizmo_geometry.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/gltf_unit_scale.h"
#include "runtime/function/scene/light_eval.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/slint/slint_system.h"
#include "runtime/platform/window/window_system.h"
#include "runtime/resource/content_browser/content_browser_system.h"

namespace Blunder {

namespace {

SceneInstance* activeScene() {
  if (!g_runtime_global_context.m_scene_system) {
    return nullptr;
  }
  return g_runtime_global_context.m_scene_system->getActiveInstance();
}

Entity* selectedEntity() {
  if (!g_runtime_global_context.m_editor_selection) {
    return nullptr;
  }
  SceneInstance* scene = activeScene();
  if (!scene || !g_runtime_global_context.m_editor_selection->hasSelection()) {
    return nullptr;
  }
  return scene->getEntity(g_runtime_global_context.m_editor_selection->getSelection());
}

Mat4 overlayWorldForEntity(SceneInstance& scene, EntityId entity_id) {
  const Mat4 unique_world = scene.getWorldMatrix(entity_id);
  Mat4 parent_world(1.0f);
  Vec3 unique_local(unique_world[3]);
  if (const Entity* entity = scene.getEntity(entity_id); entity != nullptr) {
    unique_local = entity->getPosition();
    if (isValid(entity->getParentId())) {
      parent_world = scene.getWorldMatrix(entity->getParentId());
    }
  }
  return makeLightGizmoWorldMatchingMesh(unique_world, parent_world,
                                         LightGizmoKind::directional,
                                         sceneDrawnMeshIsCentimetre(scene),
                                         unique_local);
}

void syncInspectorLive() {
  if (g_runtime_global_context.m_slint_system) {
    g_runtime_global_context.m_slint_system->syncInspectorFromSelection();
  }
}

void syncToolbar() {
  if (g_runtime_global_context.m_slint_system) {
    g_runtime_global_context.m_slint_system->syncTransformToolbarFromEngine();
  }
}

void markSceneDirty() {
  if (SceneInstance* scene = activeScene()) {
    scene->markTransformsDirty();
  }
  if (g_runtime_global_context.m_editor_scene_edit) {
    g_runtime_global_context.m_editor_scene_edit->markDirty();
  }
  notifyViewportAfterGizmoTransformEdit(
      g_runtime_global_context.m_render_system.get());
}

EntityId selectedEntityId() {
  if (!g_runtime_global_context.m_editor_selection ||
      !g_runtime_global_context.m_editor_selection->hasSelection()) {
    return k_invalid_entity_id;
  }
  return g_runtime_global_context.m_editor_selection->getSelection();
}

Vec3 localPositionForWorldPosition(const SceneInstance& scene,
                                   const Entity& entity,
                                   const glm::vec3& world_position) {
  Mat4 parent_world = scene.getSceneToWorldMatrix();
  const EntityId parent_id = entity.getParentId();
  if (isValid(parent_id)) {
    parent_world = scene.getWorldMatrix(parent_id);
  }

  const Vec4 local_position =
      glm::inverse(parent_world) * Vec4(world_position, 1.0f);
  return Vec3(local_position);
}

std::optional<TranslateModalAxisKey> axisKeyFromKeyCode(const int key_code) {
  switch (key_code) {
    case SDLK_X:
      return TranslateModalAxisKey::x;
    case SDLK_Y:
      return TranslateModalAxisKey::y;
    case SDLK_Z:
      return TranslateModalAxisKey::z;
    default:
      return std::nullopt;
  }
}

char numericCharFromKeyCode(const int key_code) {
  if (key_code >= SDLK_0 && key_code <= SDLK_9) {
    return static_cast<char>('0' + (key_code - SDLK_0));
  }
  if (key_code >= SDLK_KP_0 && key_code <= SDLK_KP_9) {
    return static_cast<char>('0' + (key_code - SDLK_KP_0));
  }
  switch (key_code) {
    case SDLK_MINUS:
    case SDLK_KP_MINUS:
      return '-';
    case SDLK_PERIOD:
    case SDLK_KP_DECIMAL:
      return '.';
    default:
      return '\0';
  }
}

}  // namespace

void TransformGizmoController::beginCameraLock(IEditorViewportCamera& camera) {
  if (!m_holds_camera_lock) {
    camera.acquireInteractionLock(ViewportCameraLockReason::transform_gizmo);
    m_holds_camera_lock = true;
  }
}

void TransformGizmoController::endCameraLock(IEditorViewportCamera* camera) {
  if (!m_holds_camera_lock) {
    return;
  }
  IEditorViewportCamera* target = camera;
  if (target == nullptr && g_runtime_global_context.m_render_system != nullptr) {
    target = g_runtime_global_context.m_render_system->editorViewportCamera();
  }
  if (target != nullptr) {
    target->releaseInteractionLock(ViewportCameraLockReason::transform_gizmo);
  }
  m_holds_camera_lock = false;
}

void TransformGizmoController::setTranslateModalCursor() {
  if (g_runtime_global_context.m_window_system) {
    g_runtime_global_context.m_window_system->setSystemCursor(SDL_SYSTEM_CURSOR_MOVE);
  }
}

void TransformGizmoController::clearTranslateModalCursor() {
  if (g_runtime_global_context.m_window_system) {
    g_runtime_global_context.m_window_system->clearSystemCursor();
  }
}

void TransformGizmoController::requestViewportRedraw() const {
  if (g_runtime_global_context.m_render_system) {
    g_runtime_global_context.m_render_system->requestViewportRedraw();
  }
}

void TransformGizmoController::setMode(const TransformGizmoMode mode,
                                       IEditorViewportCamera* camera) {
  if (m_mode == mode) {
    return;
  }
  cancelInteraction(camera);
  m_mode = mode;
  requestViewportRedraw();
}

void TransformGizmoController::toggleSpace() {
  m_space = (m_space == GizmoSpace::global) ? GizmoSpace::local : GizmoSpace::global;
  requestViewportRedraw();
}

void TransformGizmoController::cancelInteraction(IEditorViewportCamera* camera) {
  if (m_translate_session.isActive()) {
    m_translate_session.cancel();
    clearTranslateModalCursor();
    requestViewportRedraw();
  }
  m_active_axis.reset();
  clearHover();
  endCameraLock(camera);
}

void TransformGizmoController::restoreEntityTransformAtDragStart(
    Entity& entity) const {
  entity.setPosition(m_entity_position_at_drag_start);
  entity.setRotation(m_entity_rotation_at_drag_start);
  entity.setScale(m_entity_scale_at_drag_start);
}

bool TransformGizmoController::beginGrabFromSelection(
    IEditorViewportCamera& camera) {
  if (m_translate_session.isActive() || isDragging()) {
    return false;
  }

  SceneInstance* scene = activeScene();
  Entity* entity = selectedEntity();
  const EntityId entity_id = selectedEntityId();
  if (!scene || !entity || !isValid(entity_id)) {
    return false;
  }

  const glm::mat4 world = overlayWorldForEntity(*scene, entity_id);
  const GizmoBasis basis = buildGizmoBasis(world, m_space);
  const glm::quat world_rotation = worldRotationFromMatrix(world);
  float mouse_x = 0.0f;
  float mouse_y = 0.0f;
  SDL_GetMouseState(&mouse_x, &mouse_y);
  const Vec2 window_pos(mouse_x, mouse_y);
  const RenderView view = camera.currentRenderView();
  if (!isWindowPositionInViewport(window_pos, view.viewport)) {
    return false;
  }

  m_drag_basis = basis;
  m_entity_position_at_drag_start = entity->getPosition();
  m_entity_rotation_at_drag_start = entity->getRotation();
  m_entity_scale_at_drag_start = entity->getScale();
  m_translate_session.beginFromGrab(
      window_pos, basis.origin, cameraStateFromRenderView(view, basis.origin),
      world_rotation);

  beginCameraLock(camera);
  setTranslateModalCursor();
  markSceneDirty();
  syncInspectorLive();
  return true;
}

bool TransformGizmoController::confirmTranslateModalSession(
    IEditorViewportCamera& camera) {
  if (!m_translate_session.isActive()) {
    return false;
  }

  SceneInstance* scene = activeScene();
  Entity* entity = selectedEntity();
  const EntityId entity_id = selectedEntityId();
  const SelectionSnapshot selection_before = currentSelectionSnapshot();
  const Vec3 before_position = m_entity_position_at_drag_start;
  const Quat before_rotation = m_entity_rotation_at_drag_start;
  const Vec3 before_scale = m_entity_scale_at_drag_start;

  if (entity != nullptr && scene != nullptr) {
    if (const std::optional<glm::vec3> confirmed =
            m_translate_session.confirm()) {
      entity->setPosition(
          localPositionForWorldPosition(*scene, *entity, *confirmed));
    }
  } else {
    m_translate_session.cancel();
  }

  if (entity != nullptr && scene != nullptr && isValid(entity_id)) {
    const Vec3 after_position = entity->getPosition();
    const Quat after_rotation = entity->getRotation();
    const Vec3 after_scale = entity->getScale();
    const bool changed =
        before_position != after_position || before_rotation != after_rotation ||
        before_scale != after_scale;
    if (changed) {
      pushDocumentCommand(makeSetEntityTransformCommand(
          scene, entity_id, before_position, before_rotation, before_scale,
          after_position, after_rotation, after_scale, selection_before,
          currentSelectionSnapshot()));
    }
  }

  clearTranslateModalCursor();
  m_active_axis.reset();
  endCameraLock(&camera);
  markSceneDirty();
  syncInspectorLive();
  return true;
}

bool TransformGizmoController::cancelTranslateModalSession(
    IEditorViewportCamera& camera) {
  if (!m_translate_session.isActive()) {
    return false;
  }

  if (Entity* entity = selectedEntity()) {
    restoreEntityTransformAtDragStart(*entity);
  }
  m_translate_session.cancel();
  clearTranslateModalCursor();
  m_active_axis.reset();
  endCameraLock(&camera);
  markSceneDirty();
  syncInspectorLive();
  return true;
}

void TransformGizmoController::syncTranslateSessionEntityPosition(
    IEditorViewportCamera& camera) {
  (void)camera;
  Entity* entity = selectedEntity();
  SceneInstance* scene = activeScene();
  if (!entity || !scene || !m_translate_session.isActive()) {
    return;
  }

  // Session feedback is always world-space (pivot + constrained delta).
  entity->setPosition(localPositionForWorldPosition(
      *scene, *entity, m_translate_session.feedbackPosition()));
  markSceneDirty();
  syncInspectorLive();
}

bool TransformGizmoController::buildPickContext(
    const Vec2& window_pos, const RenderView& view, GizmoBasis& out_basis,
    TransformGizmoPickContext& out_ctx, float& out_group_scale) const {
  if (m_mode != TransformGizmoMode::translate &&
      m_mode != TransformGizmoMode::rotate &&
      m_mode != TransformGizmoMode::scale) {
    return false;
  }
  if (!isWindowPositionInViewport(window_pos, view.viewport)) {
    return false;
  }
  if (!buildActiveGizmoBasis(out_basis)) {
    return false;
  }

  const Ray ray = makeRayFromWindowPosition(window_pos, view);
  TransformGizmoScaleContext scale_ctx{};
  scale_ctx.projection = view.projection;
  scale_ctx.view_projection = view.projection * view.view;
  scale_ctx.pivot = out_basis.origin;
  scale_ctx.viewport_width = view.viewport.render_width;
  scale_ctx.viewport_height = view.viewport.render_height;
  scale_ctx.is_perspective =
      view.projection_mode == ProjectionMode::perspective;
  scale_ctx.ortho_size = view.ortho_size;
  out_group_scale = computeGizmoGroupScale(scale_ctx);

  out_ctx.ray = ray;
  out_ctx.basis = out_basis;
  out_ctx.group_scale = out_group_scale;
  out_ctx.gizmo_pixel_size = computeGizmoPixelSizeNoUiScale(scale_ctx);
  out_ctx.camera_forward = view.forward;
  out_ctx.camera_position = view.position;
  return true;
}

bool TransformGizmoController::isHandleHighlighted(const ManipulatorAxis axis) const {
  return gizmoHandleHighlighted(m_active_axis, m_hover_axis, axis);
}

void TransformGizmoController::clearHover() {
  m_hover_axis.reset();
}

bool TransformGizmoController::updateHoverFromPointer(const Vec2& window_pos,
                                                      const RenderView& view) {
  if (isDragging() || m_mode == TransformGizmoMode::none) {
    const bool had_hover = m_hover_axis.has_value();
    clearHover();
    return had_hover;
  }
  if (!isWindowPositionInViewport(window_pos, view.viewport)) {
    const bool had_hover = m_hover_axis.has_value();
    clearHover();
    return had_hover;
  }

  GizmoBasis basis{};
  TransformGizmoPickContext pick_ctx{};
  float group_scale = 1.0f;
  if (!buildPickContext(window_pos, view, basis, pick_ctx, group_scale)) {
    const bool had_hover = m_hover_axis.has_value();
    clearHover();
    return had_hover;
  }

  const std::optional<ManipulatorAxis> hit =
      pickTransformGizmoHandle(m_mode, pick_ctx);
  if (hit == m_hover_axis) {
    return false;
  }
  m_hover_axis = hit;
  return true;
}

bool TransformGizmoController::buildActiveGizmoBasis(GizmoBasis& out_basis) const {
  const bool grab_translate_session =
      m_translate_session.isActive() && m_translate_session.isGrabEntry();
  if (m_mode != TransformGizmoMode::translate &&
      m_mode != TransformGizmoMode::rotate &&
      m_mode != TransformGizmoMode::scale &&
      !grab_translate_session) {
    return false;
  }
  if (!g_runtime_global_context.m_editor_selection ||
      !g_runtime_global_context.m_editor_selection->hasSelection()) {
    return false;
  }
  const Entity* entity = selectedEntity();
  SceneInstance* scene = activeScene();
  if (!entity || !scene) {
    return false;
  }
  const glm::mat4 world = overlayWorldForEntity(
      *scene, g_runtime_global_context.m_editor_selection->getSelection());
  out_basis = buildGizmoBasis(world, m_space);
  return true;
}

void TransformGizmoController::onEvent(Event& event,
                                       IEditorViewportCamera& camera) {
  if (event.handled) {
    return;
  }

  switch (event.getEventType()) {
    case EventType::KeyPressed:
      if (onKeyPressed(event, camera)) {
        event.handled = true;
      }
      break;
    case EventType::MouseButtonPressed:
      if (onMousePressed(event, camera)) {
        event.handled = true;
      }
      break;
    case EventType::MouseButtonReleased:
      if (onMouseReleased(event, camera)) {
        event.handled = true;
      }
      break;
    case EventType::MouseMoved:
      if (onMouseMoved(event, camera)) {
        event.handled = true;
      }
      break;
    default:
      break;
  }
}

bool TransformGizmoController::onKeyPressed(Event& event,
                                            IEditorViewportCamera& camera) {
  auto& key_event = static_cast<KeyPressedEvent&>(event);
  if (key_event.isRepeat()) {
    return false;
  }

  if (!m_translate_session.isActive() && !m_active_axis) {
    if (key_event.isCtrlDown()) {
      const int key_code = key_event.getKeyCode();
      const bool is_undo = key_code == SDLK_Z && !key_event.isShiftDown();
      const bool is_redo = key_code == SDLK_Y ||
                           (key_code == SDLK_Z && key_event.isShiftDown());
      if (is_undo || is_redo) {
        const EditorUndoScope scope = resolveUndoScope(
            g_runtime_global_context.contentBrowserHasInputFocus(),
            g_runtime_global_context.inlineRenameActive(),
            g_runtime_global_context.assetInspectorHasUndoFocus(),
            g_runtime_global_context.attachmentPreviewHasInputFocus());
        if (scope == EditorUndoScope::text) {
          return false;
        }
        DocumentHistory* history =
            scope == EditorUndoScope::global
                ? g_runtime_global_context.m_global_history.get()
                : g_runtime_global_context.m_document_history.get();
        if (history == nullptr) {
          return true;
        }
        const bool ok = is_undo ? history->undo() : history->redo();
        if (ok && scope == EditorUndoScope::document) {
          markSceneDirty();
          syncInspectorLive();
          if (g_runtime_global_context.m_hierarchy && activeScene()) {
            g_runtime_global_context.m_hierarchy->rebuildVisibleTree(
                activeScene());
            g_runtime_global_context.m_hierarchy->markDirty();
          }
          if (g_runtime_global_context.m_editor_scene_edit) {
            if (history->isDirtyRelativeToSave()) {
              g_runtime_global_context.m_editor_scene_edit->markDirty();
            } else {
              g_runtime_global_context.m_editor_scene_edit->clearDirty();
            }
          }
        }
        if (ok && scope == EditorUndoScope::global) {
          if (g_runtime_global_context.m_content_browser) {
            g_runtime_global_context.m_content_browser->refresh();
          }
          if (g_runtime_global_context.m_slint_system) {
            g_runtime_global_context.m_slint_system->syncContentBrowser();
          }
        }
        return true;
      }
    }

    if (key_event.getKeyCode() == SDLK_DELETE) {
      if (g_runtime_global_context.inlineRenameActive()) {
        return false;
      }
      if (g_runtime_global_context.contentBrowserHasInputFocus()) {
        if (g_runtime_global_context.m_slint_system) {
          g_runtime_global_context.m_slint_system->requestBrowserDelete({});
        }
        return true;
      }
      if (g_runtime_global_context.m_editor_scene_edit) {
        return g_runtime_global_context.m_editor_scene_edit->softDeleteSelection();
      }
    }
    if (key_event.getKeyCode() == SDLK_F2 &&
        g_runtime_global_context.m_slint_system) {
      g_runtime_global_context.m_slint_system->requestBrowserInlineRename();
      return g_runtime_global_context.inlineRenameActive();
    }
  }

  if (m_translate_session.isActive()) {
    const int key_code = key_event.getKeyCode();

    if (const std::optional<TranslateModalAxisKey> axis_key =
            axisKeyFromKeyCode(key_code)) {
      if (key_event.isShiftDown()) {
        m_translate_session.applyPlaneConstraintKey(*axis_key);
      } else {
        m_translate_session.applyAxisConstraintKey(*axis_key);
      }
      syncTranslateSessionEntityPosition(camera);
      return true;
    }

    if (const char numeric_char = numericCharFromKeyCode(key_code);
        numeric_char != '\0') {
      if (m_translate_session.appendNumericChar(numeric_char)) {
        syncTranslateSessionEntityPosition(camera);
      }
      return true;
    }

    switch (key_code) {
      case SDLK_BACKSPACE:
        if (m_translate_session.backspaceNumeric()) {
          syncTranslateSessionEntityPosition(camera);
        }
        return true;
      case SDLK_ESCAPE:
        if (m_translate_session.hasNumericInput()) {
          m_translate_session.clearNumeric();
          syncTranslateSessionEntityPosition(camera);
          return true;
        }
        return cancelTranslateModalSession(camera);
      case SDLK_RETURN:
      case SDLK_KP_ENTER:
        return confirmTranslateModalSession(camera);
      case SDLK_G:
      case SDLK_R:
      case SDLK_S:
      case SDLK_COMMA:
        return true;
      default:
        return false;
    }
  }

  switch (key_event.getKeyCode()) {
    case SDLK_G:
      return beginGrabFromSelection(camera);
    case SDLK_R:
      setMode(TransformGizmoMode::rotate, &camera);
      syncToolbar();
      return true;
    case SDLK_S:
      if (!key_event.isCtrlDown()) {
        setMode(TransformGizmoMode::scale, &camera);
        syncToolbar();
        return true;
      }
      return false;
    case SDLK_ESCAPE:
      if (m_active_axis) {
        if (Entity* entity = selectedEntity()) {
          if (m_mode == TransformGizmoMode::rotate &&
              isRotationManipulator(*m_active_axis)) {
            entity->setRotation(m_entity_rotation_at_drag_start);
          } else if (m_mode == TransformGizmoMode::scale &&
                     isScaleManipulator(*m_active_axis)) {
            entity->setScale(m_entity_scale_at_drag_start);
          } else {
            restoreEntityTransformAtDragStart(*entity);
          }
          markSceneDirty();
          syncInspectorLive();
        }
        cancelInteraction(&camera);
        return true;
      }
      setMode(TransformGizmoMode::none, &camera);
      syncToolbar();
      return true;
    case SDLK_COMMA:
      toggleSpace();
      syncToolbar();
      return true;
    default:
      return false;
  }
}

bool TransformGizmoController::onMousePressed(Event& event,
                                              IEditorViewportCamera& camera) {
  auto& mouse = static_cast<MouseButtonPressedEvent&>(event);
  const RenderView view = camera.currentRenderView();
  if (mouse.hasMousePosition()) {
    const Vec2 window_pos(mouse.getX(), mouse.getY());
    if (isWindowPositionInViewport(window_pos, view.viewport)) {
      g_runtime_global_context.setContentBrowserHasInputFocus(false);
      g_runtime_global_context.setInspectorHasInputFocus(false);
    }
  }
  if (mouse.getMouseButton() == SDL_BUTTON_RIGHT &&
      m_translate_session.isActive()) {
    return cancelTranslateModalSession(camera);
  }
  if (mouse.getMouseButton() == SDL_BUTTON_MIDDLE &&
      m_translate_session.isActive() && mouse.hasMousePosition()) {
    const Vec2 window_pos(mouse.getX(), mouse.getY());
    if (!isWindowPositionInViewport(window_pos, view.viewport)) {
      return false;
    }
    m_translate_session.beginMmbAxisPick(window_pos);
    requestViewportRedraw();
    return true;
  }
  if (mouse.getMouseButton() == SDL_BUTTON_LEFT &&
      m_translate_session.isActive() &&
      translateModalConfirmsOnMousePress(m_translate_session.entryKind())) {
    if (!mouse.hasMousePosition()) {
      return false;
    }
    const Vec2 window_pos(mouse.getX(), mouse.getY());
    if (!isWindowPositionInViewport(window_pos, view.viewport)) {
      return false;
    }
    return confirmTranslateModalSession(camera);
  }
  if (mouse.getMouseButton() != SDL_BUTTON_LEFT || !mouse.hasMousePosition()) {
    return false;
  }
  if (m_mode != TransformGizmoMode::translate &&
      m_mode != TransformGizmoMode::rotate &&
      m_mode != TransformGizmoMode::scale) {
    return false;
  }

  const Vec2 window_pos(mouse.getX(), mouse.getY());

  GizmoBasis basis{};
  TransformGizmoPickContext pick_ctx{};
  float group_scale = 1.0f;
  if (!buildPickContext(window_pos, view, basis, pick_ctx, group_scale)) {
    return false;
  }

  m_gizmo_group_scale = group_scale;
  m_drag_view_normal =
      glm::normalize(basis.origin - glm::vec3(view.position));

  const std::optional<ManipulatorAxis> hit =
      pickTransformGizmoHandle(m_mode, pick_ctx);
  if (!hit) {
    return false;
  }

  Entity* entity = selectedEntity();
  if (!entity) {
    return false;
  }

  clearHover();
  m_active_axis = hit;
  m_drag_basis = basis;
  const Ray ray = pick_ctx.ray;
  m_entity_position_at_drag_start = entity->getPosition();
  m_entity_rotation_at_drag_start = entity->getRotation();
  m_entity_scale_at_drag_start = entity->getScale();

  if (m_mode == TransformGizmoMode::translate && isTranslationManipulator(*hit)) {
    SceneInstance* scene = activeScene();
    const EntityId selection_id =
        g_runtime_global_context.m_editor_selection->getSelection();
    const glm::mat4 world =
        scene != nullptr ? overlayWorldForEntity(*scene, selection_id) : glm::mat4(1.0f);
    const glm::quat world_rotation = worldRotationFromMatrix(world);
    const TranslateModalConstraintOrientation initial_orientation =
        m_space == GizmoSpace::local
            ? TranslateModalConstraintOrientation::local
            : TranslateModalConstraintOrientation::global;
    m_translate_session.beginFromHandle(*hit, basis, window_pos,
                                        basis.origin, view,
                                        world_rotation, initial_orientation);
    setTranslateModalCursor();
    requestViewportRedraw();
  } else if (m_mode == TransformGizmoMode::scale && isScaleManipulator(*hit)) {
    if (*hit == ManipulatorAxis::trans_c) {
      const Plane view_plane =
          Plane::fromPointAndNormal(basis.origin, m_drag_view_normal);
      const auto start_pt = intersectRayPlane(ray, view_plane);
      m_drag_start_world = start_pt.value_or(basis.origin);
      m_scale_drag_start_param =
          glm::length(m_drag_start_world - basis.origin);
    } else {
      glm::vec3 axis_dir = basis.axis_x;
      if (*hit == ManipulatorAxis::trans_y) {
        axis_dir = basis.axis_y;
      } else if (*hit == ManipulatorAxis::trans_z) {
        axis_dir = basis.axis_z;
      }
      axis_dir = glm::normalize(axis_dir);
      const auto t = rayLineParameter(ray, basis.origin, axis_dir);
      const glm::vec3 start_pt =
          t ? closestPointOnLine(basis.origin, axis_dir, ray.pointAt(*t))
            : scaleHandleWorldCenter(
                  basis, *hit,
                  computeGizmoHandleScale(m_gizmo_group_scale, *hit));
      m_drag_start_world = start_pt;
      m_scale_drag_start_param = glm::dot(start_pt - basis.origin, axis_dir);
      if (std::abs(m_scale_drag_start_param) < 1e-4f) {
        m_scale_drag_start_param =
            computeGizmoHandleScale(m_gizmo_group_scale, *hit) *
            TransformGizmoMetrics::k_mesh_scale_box_center_offset;
      }
    }
  } else {
    const glm::vec3 rot_axis = rotationAxisFor(*hit, basis);
    const auto plane_hit = intersectRayWithAxisPlane(ray, basis.origin, rot_axis);
    if (!plane_hit) {
      m_active_axis.reset();
      return false;
    }
    m_rotation_drag_reference = *plane_hit;
    m_rotation_arc_mesh_base =
        rotationDialMeshAngle(basis, *hit, m_rotation_drag_reference);
    m_drag_start_angle =
        signedAngleOnRotationPlane(rot_axis, basis.origin, m_rotation_drag_reference,
                                   *plane_hit);
    m_drag_current_angle = m_drag_start_angle;
  }

  beginCameraLock(camera);
  return true;
}

bool TransformGizmoController::onMouseReleased(Event& event,
                                               IEditorViewportCamera& camera) {
  auto& mouse = static_cast<MouseButtonReleasedEvent&>(event);
  if (mouse.getMouseButton() == SDL_BUTTON_MIDDLE &&
      m_translate_session.isMmbAxisPicking()) {
    if (mouse.hasMousePosition()) {
      const Vec2 window_pos(mouse.getX(), mouse.getY());
      const RenderView view = camera.currentRenderView();
      if (isWindowPositionInViewport(window_pos, view.viewport)) {
        m_translate_session.updateMmbAxisPick(window_pos, view);
      }
    }
    m_translate_session.endMmbAxisPick();
    syncTranslateSessionEntityPosition(camera);
    requestViewportRedraw();
    return true;
  }
  if (mouse.getMouseButton() != SDL_BUTTON_LEFT || !m_active_axis) {
    return false;
  }

  if (m_translate_session.isActive() &&
      translateModalConfirmsOnMouseRelease(m_translate_session.entryKind())) {
    return confirmTranslateModalSession(camera);
  }

  SceneInstance* scene = activeScene();
  Entity* entity = selectedEntity();
  const EntityId entity_id = selectedEntityId();
  if (entity != nullptr && scene != nullptr && isValid(entity_id)) {
    const Vec3 after_position = entity->getPosition();
    const Quat after_rotation = entity->getRotation();
    const Vec3 after_scale = entity->getScale();
    const bool changed =
        m_entity_position_at_drag_start != after_position ||
        m_entity_rotation_at_drag_start != after_rotation ||
        m_entity_scale_at_drag_start != after_scale;
    if (changed) {
      pushDocumentCommand(makeSetEntityTransformCommand(
          scene, entity_id, m_entity_position_at_drag_start,
          m_entity_rotation_at_drag_start, m_entity_scale_at_drag_start,
          after_position, after_rotation, after_scale,
          SelectionSnapshot{entity_id}, currentSelectionSnapshot()));
    }
  }

  m_active_axis.reset();
  endCameraLock(&camera);
  markSceneDirty();
  return true;
}

bool TransformGizmoController::onMouseMoved(Event& event,
                                            IEditorViewportCamera& camera) {
  if (!m_active_axis && !m_translate_session.isActive()) {
    return false;
  }

  auto& mouse = static_cast<MouseMovedEvent&>(event);
  const Vec2 window_pos(mouse.getX(), mouse.getY());
  const RenderView view = camera.currentRenderView();
  if (!isWindowPositionInViewport(window_pos, view.viewport)) {
    return true;
  }

  Entity* entity = selectedEntity();
  SceneInstance* scene = activeScene();
  if (!entity || !scene ||
      !g_runtime_global_context.m_editor_selection ||
      !g_runtime_global_context.m_editor_selection->hasSelection()) {
    return true;
  }

  if (m_translate_session.isActive()) {
    if (m_translate_session.isMmbAxisPicking()) {
      m_translate_session.updateMmbAxisPick(window_pos, view);
      requestViewportRedraw();
      return true;
    }
    m_translate_session.onPointerMove(window_pos, view);
    syncTranslateSessionEntityPosition(camera);
  } else if (m_mode == TransformGizmoMode::rotate &&
             isRotationManipulator(*m_active_axis)) {
    const Ray ray = makeRayFromWindowPosition(window_pos, view);
    const glm::vec3 rot_axis = rotationAxisFor(*m_active_axis, m_drag_basis);
    const auto plane_hit = intersectRayWithAxisPlane(ray, m_drag_basis.origin, rot_axis);
    if (!plane_hit) {
      return true;
    }
    m_drag_current_angle = signedAngleOnRotationPlane(
        rot_axis, m_drag_basis.origin, m_rotation_drag_reference, *plane_hit);
    const float angle_delta = wrapAngle(m_drag_current_angle - m_drag_start_angle);
    const Quat parent_q = parentWorldRotation(
        *scene, g_runtime_global_context.m_editor_selection->getSelection());
    entity->setRotation(applyRotationDrag(m_entity_rotation_at_drag_start, *m_active_axis,
                                          rot_axis, angle_delta, m_space, parent_q));
  } else if (m_mode == TransformGizmoMode::scale &&
             isScaleManipulator(*m_active_axis)) {
    const Ray ray = makeRayFromWindowPosition(window_pos, view);
    float factor = 1.0f;
    if (*m_active_axis == ManipulatorAxis::trans_c) {
      const Plane view_plane =
          Plane::fromPointAndNormal(m_drag_basis.origin, m_drag_view_normal);
      const auto plane_hit = intersectRayPlane(ray, view_plane);
      if (!plane_hit) {
        return true;
      }
      const float r0 = std::max(m_scale_drag_start_param, 1e-4f);
      const float r1 = glm::length(*plane_hit - m_drag_basis.origin);
      factor = std::max(0.01f, r1 / r0);
    } else {
      glm::vec3 axis_dir = m_drag_basis.axis_x;
      if (*m_active_axis == ManipulatorAxis::trans_y) {
        axis_dir = m_drag_basis.axis_y;
      } else if (*m_active_axis == ManipulatorAxis::trans_z) {
        axis_dir = m_drag_basis.axis_z;
      }
      axis_dir = glm::normalize(axis_dir);
      const auto t = rayLineParameter(ray, m_drag_basis.origin, axis_dir);
      if (!t) {
        return true;
      }
      const glm::vec3 current_pt =
          closestPointOnLine(m_drag_basis.origin, axis_dir, ray.pointAt(*t));
      const float current_param = glm::dot(current_pt - m_drag_basis.origin, axis_dir);
      factor = std::max(0.01f, current_param / std::max(m_scale_drag_start_param, 1e-4f));
    }
    entity->setScale(
        applyScaleDrag(m_entity_scale_at_drag_start, *m_active_axis, factor));
  }

  if (!m_translate_session.isActive()) {
    markSceneDirty();
    syncInspectorLive();
  }
  return true;
}

}  // namespace Blunder
