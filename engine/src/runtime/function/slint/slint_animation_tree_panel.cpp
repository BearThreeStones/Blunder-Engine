#include "runtime/function/slint/slint_system.h"

#include <slint.h>

#include "editor_window.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/core/base/macro.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/function/editor/animation_preview_controller.h"
#include "runtime/function/editor/animation_tree_canvas_document.h"
#include "runtime/function/editor/animation_tree_editor_controller.h"
#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/ui/docking/dock_layout_snapshot.h"
#include "runtime/function/ui/docking/dock_node.h"
#include "runtime/function/ui/docking/dock_widget.h"
#include "runtime/function/ui/ui_host.h"
#include "runtime/platform/file_system/file_system.h"

namespace Blunder {
namespace {

slint::SharedString toSlint(const eastl::string& s) {
  return slint::SharedString(std::string_view(s.data(), s.size()));
}

eastl::string fromSlint(const slint::SharedString& s) {
  return eastl::string(s.data(), s.size());
}

std::string formatFloat(float v, int decimals = 2) {
  char buf[48];
  char fmt[16];
  std::snprintf(fmt, sizeof(fmt), "%%.%df", decimals);
  std::snprintf(buf, sizeof(buf), fmt, static_cast<double>(v));
  return buf;
}

float parseFloat(const slint::SharedString& s, float fallback = 0.0f) {
  const std::string text(s.data(), s.size());
  if (text.empty()) {
    return fallback;
  }
  char* end_ptr = nullptr;
  const float val = std::strtof(text.c_str(), &end_ptr);
  return (end_ptr == text.c_str() || !std::isfinite(val)) ? fallback : val;
}

int parseInt(const slint::SharedString& s, int fallback = 0) {
  const std::string text(s.data(), s.size());
  if (text.empty()) {
    return fallback;
  }
  char* end_ptr = nullptr;
  const long val = std::strtol(text.c_str(), &end_ptr, 10);
  return end_ptr == text.c_str() ? fallback : static_cast<int>(val);
}

template <typename Row, typename GetFn, typename SetFn>
void syncAnimTreeVectorModel(const std::vector<Row>& rows, GetFn&& get_fn,
                             SetFn&& set_fn) {
  auto existing = get_fn();
  auto model = std::dynamic_pointer_cast<slint::VectorModel<Row>>(existing);
  if (!model) {
    model = std::make_shared<slint::VectorModel<Row>>(rows);
    set_fn(model);
    return;
  }
  const size_t cur_count = model->row_count();
  const size_t new_count = rows.size();
  const size_t common = std::min(cur_count, new_count);
  for (size_t i = 0; i < common; ++i) {
    const auto cur = model->row_data(i);
    if (!cur.has_value() || !(*cur == rows[i])) {
      model->set_row_data(i, rows[i]);
    }
  }
  for (size_t i = cur_count; i < new_count; ++i) {
    model->push_back(rows[i]);
  }
  while (model->row_count() > new_count) {
    model->erase(model->row_count() - 1);
  }
}

struct AnimTreeScopedDispatchGuard {
  int& depth;
  explicit AnimTreeScopedDispatchGuard(int& d) : depth(d) { ++depth; }
  ~AnimTreeScopedDispatchGuard() { --depth; }
};

eastl::string resolveDocLabel(const AnimationTreeCanvasDocument& doc) {
  if (!doc.isOpen()) {
    return "No document";
  }
  if (!doc.topologyPath().empty()) {
    const eastl::string& p = doc.topologyPath();
    const size_t slash = p.find_last_of("/\\");
    return (slash == eastl::string::npos) ? p : p.substr(slash + 1);
  }
  return (doc.assetGuid().empty() || doc.assetGuid() == "untitled-in-memory")
             ? eastl::string("Untitled")
             : doc.assetGuid();
}

int paramKindToInt(const eastl::string& kind) {
  if (kind == "bool") return 0;
  if (kind == "int") return 2;
  if (kind == "trigger") return 3;
  return 1;
}

int liveParamKindToInt(AnimationTreeLiveParamKind kind) {
  switch (kind) {
    case AnimationTreeLiveParamKind::Bool:
      return 0;
    case AnimationTreeLiveParamKind::Int:
      return 2;
    case AnimationTreeLiveParamKind::Trigger:
      return 3;
    case AnimationTreeLiveParamKind::Float:
    default:
      return 1;
  }
}

AnimationTree* resolveLiveTreeFromController(
    const AnimationTreeEditorController& ctrl, ObjectId& out_id,
    eastl::string& out_name) {
  out_id = k_invalid_object_id;
  out_name.clear();

  if (ctrl.liveBindMode() == AnimationTreeLiveBindMode::PinnedTarget &&
      ctrl.pinnedTargetId() != k_invalid_object_id) {
    Object* obj = ObjectDB::get(ctrl.pinnedTargetId());
    if (obj != nullptr && obj->hasAnimationTree()) {
      out_id = obj->getId();
      out_name = !obj->getName().empty() ? obj->getName()
                                         : ctrl.pinnedTargetName();
      return obj->getAnimationTree();
    }
    return nullptr;
  }

  // Always resolve primary selection through SceneInstance rather than
  // dereferencing an unvalidated raw AnimationPreviewController::targetObject().
  if (g_runtime_global_context.m_editor_selection &&
      g_runtime_global_context.m_scene_system) {
    SceneInstance* scene =
        g_runtime_global_context.m_scene_system->getActiveInstance();
    const EntityId sel =
        g_runtime_global_context.m_editor_selection->getPrimarySelection();
    if (scene != nullptr && isValid(sel)) {
      Object* obj = scene->findBoundObject(sel);
      if (obj != nullptr && obj->hasAnimationTree()) {
        out_id = obj->getId();
        out_name = obj->getName();
        return obj->getAnimationTree();
      }
    }
  }
  return nullptr;
}

}  // namespace

void SlintSystem::ensureAnimationTreeController() {
  if (!m_anim_tree_controller) {
    m_anim_tree_controller = std::make_unique<AnimationTreeEditorController>(
        &AnimationTreeCanvasSession::instance().document());
  } else if (m_anim_tree_controller->document() !=
             &AnimationTreeCanvasSession::instance().document()) {
    m_anim_tree_controller->setDocument(
        &AnimationTreeCanvasSession::instance().document());
  }
}

void SlintSystem::enlargeAnimationTreeDock() {
  const auto widget =
      m_dock_manager.findWidgetByPanelKind(DockPanelKind::animation_tree);
  if (!widget) {
    return;
  }
  auto node = widget->ownerContainer();
  if (!node) {
    return;
  }
  const float host_h = eastl::max(m_dock_manager.hostRect().height,
                                  eastl::max(m_docking_host_h, 1.0f));
  constexpr float k_min_at_h = 380.0f;
  for (auto parent = node->parent(); parent; parent = parent->parent()) {
    if (parent->isSplit() &&
        parent->splitDirection() == SplitDirection::vertical &&
        parent->second() == node) {
      const float ratio =
          std::clamp(1.0f - k_min_at_h / host_h, 0.35f, 0.62f);
      parent->setSplitRatio(ratio);
    }
    node = parent;
  }
}

void SlintSystem::ensureAnimationTreeDockOpen() {
  if (m_player_hud_mode || m_project_manager_mode) {
    return;
  }
  ensureAnimationTreeController();
  const auto existing =
      m_dock_manager.findWidgetByPanelKind(DockPanelKind::animation_tree);
  if (existing) {
    if (auto owner = existing->ownerContainer()) {
      owner->setActiveWidget(existing->id());
    }
  } else {
    auto widget = m_dock_manager.createWidget(
        defaultDockPanelTitle(DockPanelKind::animation_tree),
        DockPanelKind::animation_tree);
    m_dock_manager.dockToRoot(widget, DockSlot::bottom);
    enlargeAnimationTreeDock();
  }
  m_docking_model_dirty = true;
  if (m_window_component) {
    m_window_component->operator->()->set_anim_tree_dock_open(true);
  }
  markFullSkiaRefresh();
  if (m_window_adapter) {
    m_window_adapter->request_redraw();
  }
}

void SlintSystem::toggleAnimationTreeDock() {
  if (m_player_hud_mode || m_project_manager_mode) {
    return;
  }
  try {
    AnimTreeScopedDispatchGuard guard(m_slint_dispatch_depth);
    ensureAnimationTreeController();
    if (const auto existing = m_dock_manager.findWidgetByPanelKind(
            DockPanelKind::animation_tree)) {
      m_dock_manager.closeWidget(existing->id());
    } else {
      auto widget = m_dock_manager.createWidget(
          defaultDockPanelTitle(DockPanelKind::animation_tree),
          DockPanelKind::animation_tree);
      m_dock_manager.dockToRoot(widget, DockSlot::bottom);
      enlargeAnimationTreeDock();
    }
    m_docking_model_dirty = true;
    const bool dock_open =
        m_dock_manager.findWidgetByPanelKind(DockPanelKind::animation_tree) !=
        nullptr;
    if (!dock_open) {
      m_anim_tree_canvas_focused = false;
    }
    if (m_window_component) {
      m_window_component->operator->()->set_anim_tree_dock_open(dock_open);
    }
    syncAnimationTreePanel(true);
    markFullSkiaRefresh();
    if (m_window_adapter) {
      m_window_adapter->request_redraw();
    }
    LOG_INFO("[AnimationTree] editor dock {}", dock_open ? "on" : "off");
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::toggleAnimationTreeDock] {}", e.what());
  }
}

void SlintSystem::notifyViewportAfterAnimationTreeEdit() {
  ObjectId obj_id = k_invalid_object_id;
  eastl::string obj_name;
  ensureAnimationTreeController();
  if (AnimationTree* tree =
          resolveLiveTreeFromController(*m_anim_tree_controller, obj_id,
                                        obj_name)) {
    tree->sampleBoundSkeleton();
  } else if (AnimationPreviewController* preview =
                 g_runtime_global_context.m_animation_preview.get()) {
    preview->resampleBoundSkeleton();
  }
  if (RenderSystem* rs = g_runtime_global_context.m_render_system.get()) {
    rs->requestViewportRedraw();
  }
  noteViewportLiveAuthoring();
}

void SlintSystem::bindAnimationTreePanelCallbacks(MainEditorWindow& component) {
  auto resolve_tree = [this]() -> AnimationTree* {
    ensureAnimationTreeController();
    ObjectId id = k_invalid_object_id;
    eastl::string name;
    AnimationTree* tree =
        resolveLiveTreeFromController(*m_anim_tree_controller, id, name);
    m_anim_tree_controller->updateLiveSnapshot(tree, id, name);
    return tree;
  };

  component.on_anim_tree_canvas_focus_changed(
      [this](bool focused) { m_anim_tree_canvas_focused = focused; });

  component.on_anim_tree_dock_toggled([this]() { toggleAnimationTreeDock(); });

  component.on_anim_tree_new_requested([this]() {
    ensureAnimationTreeController();
    m_anim_tree_controller->createNewInMemoryDocument("Untitled");
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_canvas_close_requested([this]() {
    AnimationTreeCanvasSession::instance().close();
    ensureAnimationTreeController();
    m_anim_tree_controller->clearSelection();
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_canvas_save_requested([this]() {
    FileSystem* fs = g_runtime_global_context.m_file_system.get();
    if (fs == nullptr) {
      return;
    }
    ensureAnimationTreeController();
    if (m_anim_tree_controller->save(*fs)) {
      LOG_INFO("[AnimationTreeCanvas] saved {}",
               AnimationTreeCanvasSession::instance()
                   .document()
                   .topologyPath()
                   .c_str());
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_canvas_open_from_selection_requested([this]() {
    AnimationPreviewController* preview =
        g_runtime_global_context.m_animation_preview.get();
    if (preview == nullptr || preview->assetGuid().empty()) {
      return;
    }
    if (auto host = m_ui_host.lock()) {
      host->enqueue(UiEvent::withPath(
          UiEventKind::openAnimationTreeCanvasFromGuid, preview->assetGuid()));
    }
  });

  component.on_anim_tree_undo_requested([this, resolve_tree]() {
    ensureAnimationTreeController();
    if (m_anim_tree_controller->undo(resolve_tree())) {
      notifyViewportAfterAnimationTreeEdit();
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_redo_requested([this, resolve_tree]() {
    ensureAnimationTreeController();
    if (m_anim_tree_controller->redo(resolve_tree())) {
      notifyViewportAfterAnimationTreeEdit();
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_fit_requested([this]() {
    ensureAnimationTreeController();
    m_anim_tree_controller->fitToView();
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_reset_view_requested([this]() {
    ensureAnimationTreeController();
    m_anim_tree_controller->resetView();
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_zoom_step_requested([this](float step) {
    ensureAnimationTreeController();
    const auto& v = m_anim_tree_controller->viewState();
    m_anim_tree_controller->zoomAtCursor(step, v.viewport_width * 0.5f,
                                         v.viewport_height * 0.5f);
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_live_pin_toggled([this]() {
    ensureAnimationTreeController();
    if (m_anim_tree_controller->liveBindMode() ==
        AnimationTreeLiveBindMode::PinnedTarget) {
      m_anim_tree_controller->unpinLiveTarget();
    } else {
      ObjectId id = k_invalid_object_id;
      eastl::string name;
      if (resolveLiveTreeFromController(*m_anim_tree_controller, id, name) !=
          nullptr) {
        m_anim_tree_controller->pinLiveTarget(id, name);
      }
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_live_play_toggled([this]() {
    if (AnimationPreviewController* preview =
            g_runtime_global_context.m_animation_preview.get()) {
      if (preview->isPlaying()) {
        preview->pause();
      } else if (preview->isPaused()) {
        preview->resume();
      } else {
        preview->play();
      }
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_live_step_requested([this, resolve_tree]() {
    if (AnimationTree* tree = resolve_tree()) {
      tree->advance(1.0f / 60.0f);
      notifyViewportAfterAnimationTreeEdit();
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_nav_up_requested([this]() {
    ensureAnimationTreeController();
    m_anim_tree_controller->navigateUp();
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_breadcrumb_clicked([this](int idx) {
    if (idx < 0) return;
    ensureAnimationTreeController();
    m_anim_tree_controller->jumpToBreadcrumb(static_cast<size_t>(idx));
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_add_node_requested(
      [this, resolve_tree](const slint::SharedString& kind, float x, float y) {
        ensureAnimationTreeController();
        m_anim_tree_controller->createNodeInCurrentGraph(
            fromSlint(kind), x, y, nullptr, resolve_tree());
        notifyViewportAfterAnimationTreeEdit();
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_canvas_resized([this](float w, float h) {
    ensureAnimationTreeController();
    m_anim_tree_controller->setViewportSize(w, h);
  });

  component.on_anim_tree_canvas_pan([this](float dx, float dy) {
    ensureAnimationTreeController();
    m_anim_tree_controller->panByScreenDelta(dx, dy);
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_canvas_zoom([this](float d, float x, float y) {
    ensureAnimationTreeController();
    m_anim_tree_controller->zoomAtCursor(d, x, y);
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_canvas_empty_clicked([this]() {
    ensureAnimationTreeController();
    m_anim_tree_controller->selectRoot();
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_canvas_cancel_wire([this]() {
    ensureAnimationTreeController();
    m_anim_tree_controller->cancelPortWire();
    m_anim_tree_controller->cancelNodeDrag();
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_canvas_pointer_moved([this](float x, float y) {
    ensureAnimationTreeController();
    if (m_anim_tree_controller->isWireActive()) {
      m_anim_tree_controller->updatePortWirePointer(x, y);
      syncAnimationTreePanel(true);
    }
  });

  component.on_anim_tree_bs_canvas_scrub([this, resolve_tree](float x, float y) {
    ensureAnimationTreeController();
    if (m_anim_tree_controller->scrubBlendSpaceCanvasPointer(resolve_tree(), x,
                                                             y)) {
      notifyViewportAfterAnimationTreeEdit();
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_node_selected([this](const slint::SharedString& id) {
    ensureAnimationTreeController();
    m_anim_tree_controller->selectNode(fromSlint(id));
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_node_double_clicked(
      [this](const slint::SharedString& id) {
        ensureAnimationTreeController();
        m_anim_tree_controller->onNodeDoubleClicked(fromSlint(id));
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_node_drag_start([this](const slint::SharedString& id) {
    ensureAnimationTreeController();
    m_anim_tree_controller->beginNodeDrag(fromSlint(id));
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_node_drag_move(
      [this](const slint::SharedString& id, float dx, float dy) {
        ensureAnimationTreeController();
        m_anim_tree_controller->updateNodeDragDelta(fromSlint(id), dx, dy);
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_node_drag_end(
      [this, resolve_tree](const slint::SharedString& id) {
        ensureAnimationTreeController();
        if (m_anim_tree_controller->endNodeDrag(fromSlint(id), resolve_tree())) {
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_node_delete_requested(
      [this, resolve_tree](const slint::SharedString& id) {
        ensureAnimationTreeController();
        if (m_anim_tree_controller->deleteNode(fromSlint(id), resolve_tree())) {
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_port_clicked(
      [this, resolve_tree](const slint::SharedString& node_id,
                           const slint::SharedString& port_name, bool is_out,
                           int port_type, float sx, float sy) {
        ensureAnimationTreeController();
        AnimationTreePortRef ref{
            fromSlint(node_id), fromSlint(port_name), is_out,
            static_cast<AnimationTreePortType>(port_type)};
        if (m_anim_tree_controller->isWireActive()) {
          if (m_anim_tree_controller->completePortWire(ref, nullptr,
                                                       resolve_tree())) {
            notifyViewportAfterAnimationTreeEdit();
          }
        } else {
          m_anim_tree_controller->beginPortWire(ref, sx, sy);
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_port_disconnect_requested(
      [this, resolve_tree](const slint::SharedString& node_id,
                           const slint::SharedString& port_name, bool is_out,
                           int port_type) {
        ensureAnimationTreeController();
        AnimationTreePortRef ref{
            fromSlint(node_id), fromSlint(port_name), is_out,
            static_cast<AnimationTreePortType>(port_type)};
        if (m_anim_tree_controller->disconnectPort(ref, resolve_tree())) {
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_edge_selected([this](int idx) {
    ensureAnimationTreeController();
    m_anim_tree_controller->selectTransition(idx);
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_edge_delete_requested([this, resolve_tree](int idx) {
    if (idx < 0) return;
    ensureAnimationTreeController();
    if (m_anim_tree_controller->deleteTransition(static_cast<size_t>(idx),
                                                 resolve_tree())) {
      notifyViewportAfterAnimationTreeEdit();
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_inspector_rename_committed(
      [this, resolve_tree](const slint::SharedString& name) {
        ensureAnimationTreeController();
        m_anim_tree_controller->renameSelectedNode(fromSlint(name),
                                                   resolve_tree());
        notifyViewportAfterAnimationTreeEdit();
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_delete_selected([this, resolve_tree]() {
    ensureAnimationTreeController();
    if (m_anim_tree_controller->deleteSelected(resolve_tree())) {
      notifyViewportAfterAnimationTreeEdit();
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_inspector_set_start_state(
      [this, resolve_tree](const slint::SharedString& name) {
        ensureAnimationTreeController();
        m_anim_tree_controller->inspectorSetStartState(fromSlint(name),
                                                       resolve_tree());
        notifyViewportAfterAnimationTreeEdit();
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_state_edited(
      [this, resolve_tree](const slint::SharedString& kind,
                           const slint::SharedString& target) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::State) {
          m_anim_tree_controller->inspectorUpdateState(
              sel.primary_id, fromSlint(kind), fromSlint(target),
              resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_edge_fade_committed(
      [this, resolve_tree](const slint::SharedString& text) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::Transition &&
            sel.index >= 0) {
          m_anim_tree_controller->inspectorSetTransitionFade(
              static_cast<size_t>(sel.index), parseFloat(text, 0.0f),
              resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_edge_priority_committed(
      [this, resolve_tree](const slint::SharedString& text) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::Transition &&
            sel.index >= 0) {
          m_anim_tree_controller->inspectorSetTransitionPriority(
              static_cast<size_t>(sel.index), parseInt(text, 0),
              resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_edge_at_end_toggled(
      [this, resolve_tree](bool at_end) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::Transition &&
            sel.index >= 0) {
          m_anim_tree_controller->inspectorSetTransitionAtEnd(
              static_cast<size_t>(sel.index), at_end, resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_edge_cond_add([this, resolve_tree]() {
    ensureAnimationTreeController();
    const auto& sel = m_anim_tree_controller->selection();
    if (sel.kind == AnimationTreeSelectionKind::Transition && sel.index >= 0) {
      AnimationTreeTopologyData::TransitionConditionDef cond;
      const auto& params =
          m_anim_tree_controller->document()->topology().tree_params;
      if (!params.empty()) {
        cond.source = "treeParam";
        cond.param_name = params.front().name;
        cond.is_bool_predicate = (params.front().kind == "bool" ||
                                  params.front().kind == "trigger");
        cond.is_int_predicate = (params.front().kind == "int");
        cond.op = "eq";
      } else {
        cond.source = "add2Weight";
        cond.param_name.clear();
        cond.op = "gt";
        cond.float_operand = 0.0f;
      }
      if (m_anim_tree_controller->inspectorAddTransitionCondition(
              static_cast<size_t>(sel.index), cond, resolve_tree())) {
        notifyViewportAfterAnimationTreeEdit();
      }
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_inspector_edge_cond_remove(
      [this, resolve_tree](int cond_idx) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::Transition &&
            sel.index >= 0 && cond_idx >= 0) {
          m_anim_tree_controller->inspectorRemoveTransitionCondition(
              static_cast<size_t>(sel.index), static_cast<size_t>(cond_idx),
              resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_edge_cond_edited(
      [this, resolve_tree](int cond_idx, const slint::SharedString& source,
                           const slint::SharedString& param_name,
                           const slint::SharedString& op,
                           const slint::SharedString& val_text) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::Transition &&
            sel.index >= 0 && cond_idx >= 0) {
          const auto& topo = m_anim_tree_controller->document()->topology();
          AnimationTreeTopologyData::TransitionConditionDef cond;
          cond.source = fromSlint(source);
          cond.param_name = fromSlint(param_name);
          cond.op = fromSlint(op);
          const eastl::string v = fromSlint(val_text);

          eastl::string declared_kind;
          if (cond.source == "treeParam") {
            for (const auto& p : topo.tree_params) {
              if (p.name == cond.param_name) {
                declared_kind = p.kind;
                break;
              }
            }
          }
          bool existing_is_bool = false;
          bool existing_is_int = false;
          if (static_cast<size_t>(sel.index) < topo.transitions.size()) {
            const auto& tr = topo.transitions[static_cast<size_t>(sel.index)];
            if (static_cast<size_t>(cond_idx) < tr.conditions.size()) {
              existing_is_bool = tr.conditions[static_cast<size_t>(cond_idx)]
                                     .is_bool_predicate;
              existing_is_int = tr.conditions[static_cast<size_t>(cond_idx)]
                                    .is_int_predicate;
            }
          }

          const bool as_bool =
              (cond.source == "treeParam")
                  ? (!declared_kind.empty()
                         ? (declared_kind == "bool" ||
                            declared_kind == "trigger")
                         : (existing_is_bool || v == "true" || v == "false" ||
                            v == "True" || v == "False"))
                  : false;
          const bool as_int =
              (cond.source == "treeParam" && !as_bool)
                  ? (!declared_kind.empty() ? (declared_kind == "int")
                                            : existing_is_int)
                  : false;

          if (as_bool) {
            cond.is_bool_predicate = true;
            cond.is_int_predicate = false;
            cond.bool_operand = (v == "true" || v == "1" || v == "True");
          } else if (as_int) {
            cond.is_bool_predicate = false;
            cond.is_int_predicate = true;
            cond.int_operand = parseInt(val_text, 0);
          } else {
            cond.is_bool_predicate = false;
            cond.is_int_predicate = false;
            cond.float_operand = parseFloat(val_text, 0.0f);
          }
          if (m_anim_tree_controller->inspectorUpdateTransitionCondition(
                  static_cast<size_t>(sel.index), static_cast<size_t>(cond_idx),
                  cond, resolve_tree())) {
            notifyViewportAfterAnimationTreeEdit();
          }
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_bs_range_committed(
      [this, resolve_tree](const slint::SharedString& min_x,
                           const slint::SharedString& max_x,
                           const slint::SharedString& min_y,
                           const slint::SharedString& max_y) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::BlendSpace1D) {
          m_anim_tree_controller->inspectorSetBlendSpace1DRange(
              sel.primary_id, parseFloat(min_x, 0.0f), parseFloat(max_x, 1.0f),
              resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        } else if (sel.kind == AnimationTreeSelectionKind::BlendSpace2D) {
          m_anim_tree_controller->inspectorSetBlendSpace2DRange(
              sel.primary_id, parseFloat(min_x, -1.0f), parseFloat(max_x, 1.0f),
              parseFloat(min_y, -1.0f), parseFloat(max_y, 1.0f),
              resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_bs_default_committed(
      [this, resolve_tree](const slint::SharedString& x,
                           const slint::SharedString& y) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::BlendSpace1D) {
          m_anim_tree_controller->inspectorSetBlendSpace1DScalar(
              sel.primary_id, parseFloat(x, 0.0f), resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        } else if (sel.kind == AnimationTreeSelectionKind::BlendSpace2D) {
          m_anim_tree_controller->inspectorSetBlendSpace2DParam(
              sel.primary_id, parseFloat(x, 0.0f), parseFloat(y, 0.0f),
              resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_bs_point_add([this, resolve_tree]() {
    ensureAnimationTreeController();
    const auto& sel = m_anim_tree_controller->selection();
    if (sel.kind == AnimationTreeSelectionKind::BlendSpace1D) {
      m_anim_tree_controller->inspectorAddBlendSpace1DPoint(
          sel.primary_id, "clip", 0.0f, resolve_tree());
      notifyViewportAfterAnimationTreeEdit();
    } else if (sel.kind == AnimationTreeSelectionKind::BlendSpace2D) {
      m_anim_tree_controller->inspectorAddBlendSpace2DPoint(
          sel.primary_id, "clip", 0.0f, 0.0f, resolve_tree());
      notifyViewportAfterAnimationTreeEdit();
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_inspector_bs_point_remove(
      [this, resolve_tree](int pt_idx) {
        if (pt_idx < 0) return;
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::BlendSpace1D) {
          m_anim_tree_controller->inspectorRemoveBlendSpace1DPoint(
              sel.primary_id, static_cast<size_t>(pt_idx), resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        } else if (sel.kind == AnimationTreeSelectionKind::BlendSpace2D) {
          m_anim_tree_controller->inspectorRemoveBlendSpace2DPoint(
              sel.primary_id, static_cast<size_t>(pt_idx), resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_bs_point_edited(
      [this, resolve_tree](int pt_idx, const slint::SharedString& clip,
                           const slint::SharedString& x,
                           const slint::SharedString& y) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        const int idx =
            (sel.kind == AnimationTreeSelectionKind::BlendPoint1D ||
             sel.kind == AnimationTreeSelectionKind::BlendPoint2D)
                ? sel.index
                : pt_idx;
        if (idx < 0) return;
        if (sel.kind == AnimationTreeSelectionKind::BlendSpace1D ||
            sel.kind == AnimationTreeSelectionKind::BlendPoint1D) {
          m_anim_tree_controller->inspectorUpdateBlendSpace1DPoint(
              sel.primary_id, static_cast<size_t>(idx), fromSlint(clip),
              parseFloat(x, 0.0f), resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        } else if (sel.kind == AnimationTreeSelectionKind::BlendSpace2D ||
                   sel.kind == AnimationTreeSelectionKind::BlendPoint2D) {
          m_anim_tree_controller->inspectorUpdateBlendSpace2DPoint(
              sel.primary_id, static_cast<size_t>(idx), fromSlint(clip),
              parseFloat(x, 0.0f), parseFloat(y, 0.0f), resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_blend2_clips_committed(
      [this, resolve_tree](const slint::SharedString& a,
                           const slint::SharedString& b) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::Blend2) {
          m_anim_tree_controller->inspectorSetBlend2Clips(
              sel.primary_id, fromSlint(a), fromSlint(b), resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_blend2_amount_changed(
      [this, resolve_tree](float amount) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::Blend2) {
          m_anim_tree_controller->inspectorSetBlend2Amount(
              sel.primary_id, amount, resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_clip_name_committed(
      [this, resolve_tree](const slint::SharedString& clip) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::OneShot) {
          m_anim_tree_controller->inspectorSetOneShotClip(fromSlint(clip),
                                                          resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        } else if (sel.kind == AnimationTreeSelectionKind::Add2) {
          m_anim_tree_controller->inspectorSetAdd2Clip(fromSlint(clip),
                                                       resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_bone_filter_toggled(
      [this, resolve_tree](bool enabled) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::Blend2) {
          m_anim_tree_controller->inspectorSetBlend2BoneFilterEnabled(
              sel.primary_id, enabled, resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        } else if (sel.kind == AnimationTreeSelectionKind::Add2) {
          m_anim_tree_controller->inspectorSetAdd2BoneFilterEnabled(
              enabled, resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_bone_filter_csv_committed(
      [this, resolve_tree](const slint::SharedString& csv) {
        ensureAnimationTreeController();
        const auto& sel = m_anim_tree_controller->selection();
        if (sel.kind == AnimationTreeSelectionKind::Blend2) {
          m_anim_tree_controller->inspectorSetBlend2BoneFilterCsv(
              sel.primary_id, fromSlint(csv), resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        } else if (sel.kind == AnimationTreeSelectionKind::Add2) {
          m_anim_tree_controller->inspectorSetAdd2BoneFilterCsv(
              fromSlint(csv), resolve_tree());
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_time_seek_toggled(
      [this, resolve_tree](bool enabled) {
        ensureAnimationTreeController();
        m_anim_tree_controller->inspectorSetTimeSeekExplicitElapse(
            enabled, resolve_tree());
        notifyViewportAfterAnimationTreeEdit();
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_param_add(
      [this, resolve_tree](const slint::SharedString& kind) {
        ensureAnimationTreeController();
        m_anim_tree_controller->inspectorAddParam({}, fromSlint(kind),
                                                  resolve_tree());
        notifyViewportAfterAnimationTreeEdit();
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_param_remove(
      [this, resolve_tree](const slint::SharedString& name) {
        ensureAnimationTreeController();
        m_anim_tree_controller->inspectorRemoveParam(fromSlint(name),
                                                     resolve_tree());
        notifyViewportAfterAnimationTreeEdit();
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_param_default_bool(
      [this, resolve_tree](const slint::SharedString& name, bool val) {
        ensureAnimationTreeController();
        m_anim_tree_controller->inspectorSetParamBoolDefault(
            fromSlint(name), val, resolve_tree());
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_inspector_param_default_text(
      [this, resolve_tree](const slint::SharedString& name,
                           const slint::SharedString& val) {
        ensureAnimationTreeController();
        const eastl::string pname = fromSlint(name);
        for (const auto& p :
             m_anim_tree_controller->document()->topology().tree_params) {
          if (p.name == pname) {
            if (p.kind == "int") {
              m_anim_tree_controller->inspectorSetParamIntDefault(
                  pname, parseInt(val, 0), resolve_tree());
            } else {
              m_anim_tree_controller->inspectorSetParamFloatDefault(
                  pname, parseFloat(val, 0.0f), resolve_tree());
            }
            break;
          }
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_quick_edit_committed(
      [this, resolve_tree](const slint::SharedString& val) {
        ensureAnimationTreeController();
        if (m_anim_tree_controller->inspectorApplyQuickEdit(fromSlint(val),
                                                            resolve_tree())) {
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_live_param_bool_changed(
      [this, resolve_tree](const slint::SharedString& name, bool val) {
        ensureAnimationTreeController();
        if (m_anim_tree_controller->scrubParamBool(resolve_tree(),
                                                   fromSlint(name), val)) {
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_live_param_float_changed(
      [this, resolve_tree](const slint::SharedString& name, float val) {
        ensureAnimationTreeController();
        if (m_anim_tree_controller->scrubParamFloat(resolve_tree(),
                                                    fromSlint(name), val)) {
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_live_param_int_changed(
      [this, resolve_tree](const slint::SharedString& name, int val) {
        ensureAnimationTreeController();
        if (m_anim_tree_controller->scrubParamInt(resolve_tree(),
                                                  fromSlint(name), val)) {
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_live_param_trigger_fired(
      [this, resolve_tree](const slint::SharedString& name) {
        ensureAnimationTreeController();
        if (m_anim_tree_controller->fireParamTrigger(resolve_tree(),
                                                     fromSlint(name))) {
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_live_add2_weight_changed(
      [this, resolve_tree](float w) {
        ensureAnimationTreeController();
        if (m_anim_tree_controller->scrubAdd2Weight(resolve_tree(), w)) {
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });

  component.on_anim_tree_live_oneshot_fired([this, resolve_tree]() {
    ensureAnimationTreeController();
    AnimationTree* tree = resolve_tree();
    if (tree != nullptr) {
      const eastl::string clip =
          m_anim_tree_controller->document()->topology().oneshot_clip;
      if (!clip.empty() &&
          m_anim_tree_controller->fireOneShot(tree, clip)) {
        notifyViewportAfterAnimationTreeEdit();
      }
    }
    syncAnimationTreePanel(true);
  });

  component.on_anim_tree_live_travel_requested(
      [this, resolve_tree](const slint::SharedString& state_name) {
        ensureAnimationTreeController();
        if (m_anim_tree_controller->forceTravelState(resolve_tree(),
                                                     fromSlint(state_name),
                                                     0.2f)) {
          notifyViewportAfterAnimationTreeEdit();
        }
        syncAnimationTreePanel(true);
      });
}

void SlintSystem::syncAnimationTreePanel(bool force) {
  if (!m_window_component) {
    return;
  }
  try {
    AnimTreeScopedDispatchGuard guard(m_slint_dispatch_depth);
    ensureAnimationTreeController();
    auto& ui = *m_window_component;
    auto& ctrl = *m_anim_tree_controller;
    const AnimationTreeCanvasDocument& doc =
        AnimationTreeCanvasSession::instance().document();

    const bool dock_open =
        m_dock_manager.findWidgetByPanelKind(DockPanelKind::animation_tree) !=
        nullptr;
    if (!dock_open) {
      m_anim_tree_canvas_focused = false;
    }
    ui->set_anim_tree_dock_open(dock_open);

    bool open_enabled = false;
    if (AnimationPreviewController* preview =
            g_runtime_global_context.m_animation_preview.get()) {
      open_enabled = !preview->assetGuid().empty();
    }
    ui->set_anim_tree_canvas_open_enabled(open_enabled);

    if (dock_open || doc.isOpen()) {
      ObjectId obj_id = k_invalid_object_id;
      eastl::string obj_name;
      AnimationTree* live_tree =
          resolveLiveTreeFromController(ctrl, obj_id, obj_name);
      ctrl.updateLiveSnapshot(live_tree, obj_id, obj_name);
    } else {
      ctrl.updateLiveSnapshot(nullptr, k_invalid_object_id, {});
    }

    const uint64_t doc_rev = doc.revision();
    const uint64_t ctrl_rev = ctrl.revision();
    const uint64_t live_rev = ctrl.liveRevision();
    if (!force && doc_rev == m_anim_tree_last_doc_rev &&
        ctrl_rev == m_anim_tree_last_ctrl_rev &&
        live_rev == m_anim_tree_last_live_rev &&
        dock_open == m_anim_tree_last_dock_open) {
      return;
    }

    m_anim_tree_last_doc_rev = doc_rev;
    m_anim_tree_last_ctrl_rev = ctrl_rev;
    m_anim_tree_last_live_rev = live_rev;
    m_anim_tree_last_dock_open = dock_open;

    ui->set_anim_tree_canvas_open(doc.isOpen());
    ui->set_anim_tree_canvas_dirty(doc.isDirty());
    ui->set_anim_tree_can_save(doc.isDirty() && !doc.topologyPath().empty());
    ui->set_anim_tree_canvas_guid(
        doc.isOpen() ? toSlint(doc.assetGuid()) : slint::SharedString(""));
    ui->set_anim_tree_doc_label(toSlint(resolveDocLabel(doc)));
    ui->set_anim_tree_can_undo(doc.canUndo());
    ui->set_anim_tree_can_redo(doc.canRedo());
    ui->set_anim_tree_undo_label(toSlint(doc.undoLabel()));
    ui->set_anim_tree_redo_label(toSlint(doc.redoLabel()));

    const auto insp = ctrl.buildInspectorModel();
    ui->set_anim_tree_selection_kind(static_cast<int>(insp.selection_kind));
    ui->set_anim_tree_inspector_title(toSlint(insp.selection_title));
    ui->set_anim_tree_inspector_subtitle(toSlint(insp.selection_subtitle));
    ui->set_anim_tree_inspector_renamable(insp.renamable);
    ui->set_anim_tree_inspector_deletable(insp.deletable);
    ui->set_anim_tree_inspector_rename_value(toSlint(insp.rename_value));
    ui->set_anim_tree_inspector_start_state(toSlint(insp.start_state));
    ui->set_anim_tree_inspector_base_summary(toSlint(insp.base_node_summary));
    ui->set_anim_tree_inspector_time_seek_explicit(
        insp.time_seek_explicit_elapse);
    ui->set_anim_tree_inspector_state_kind(toSlint(insp.state_kind));
    ui->set_anim_tree_inspector_state_target(toSlint(insp.state_target));
    ui->set_anim_tree_inspector_state_is_start(insp.is_start_state);
    ui->set_anim_tree_inspector_edge_index(insp.edge_index);
    ui->set_anim_tree_inspector_edge_from(toSlint(insp.from_state));
    ui->set_anim_tree_inspector_edge_to(toSlint(insp.to_state));
    ui->set_anim_tree_inspector_edge_fade_text(
        slint::SharedString(formatFloat(insp.fade_duration, 2)));
    ui->set_anim_tree_inspector_edge_priority_text(
        slint::SharedString(std::to_string(insp.priority)));
    ui->set_anim_tree_inspector_edge_at_end(insp.at_end);
    ui->set_anim_tree_quick_edit_label(toSlint(insp.quick_edit_label));
    ui->set_anim_tree_quick_edit_value(toSlint(insp.quick_edit_value));
    const auto& snap = ctrl.liveSnapshot();
    ui->set_anim_tree_live_status(
        snap.valid ? slint::SharedString("Live: " +
                                         std::string(snap.entity_name.c_str()))
                   : slint::SharedString("Offline"));

    if (!dock_open) {
      return;
    }

    char zoom_buf[24];
    std::snprintf(zoom_buf, sizeof(zoom_buf), "%d%%",
                  static_cast<int>(std::lround(ctrl.viewState().zoom * 100.0f)));
    ui->set_anim_tree_zoom_percent_text(slint::SharedString(zoom_buf));

    const auto grid = ctrl.buildGridMetrics();
    ui->set_anim_tree_grid_minor_commands(toSlint(grid.minor_svg_commands));
    ui->set_anim_tree_grid_major_commands(toSlint(grid.major_svg_commands));

    const auto layout = ctrl.buildCanvasLayout();
    ui->set_anim_tree_sub_graph_kind(static_cast<int>(layout.sub_graph_kind));

    std::vector<AnimationTreeBreadcrumbRow> bc_rows;
    bc_rows.reserve(layout.breadcrumbs.size());
    for (const auto& bc : layout.breadcrumbs) {
      AnimationTreeBreadcrumbRow r{};
      r.index = bc.index;
      r.label = toSlint(bc.label);
      r.active = bc.active;
      bc_rows.push_back(r);
    }
    syncAnimTreeVectorModel(
        bc_rows, [&]() { return ui->get_anim_tree_breadcrumbs(); },
        [&](const auto& m) { ui->set_anim_tree_breadcrumbs(m); });

    const auto& ov = layout.blend_space_overlay;
    ui->set_anim_tree_bs_overlay_visible(ov.visible);
    ui->set_anim_tree_bs_overlay_is_2d(ov.is_2d);
    ui->set_anim_tree_bs_domain_x(ov.domain_screen_x);
    ui->set_anim_tree_bs_domain_y(ov.domain_screen_y);
    ui->set_anim_tree_bs_domain_w(std::max(1.0f, ov.domain_screen_w));
    ui->set_anim_tree_bs_domain_h(std::max(1.0f, ov.domain_screen_h));
    ui->set_anim_tree_bs_has_live_cursor(ov.has_live_cursor);
    ui->set_anim_tree_bs_cursor_x(ov.live_cursor_screen_x);
    ui->set_anim_tree_bs_cursor_y(ov.live_cursor_screen_y);
    if (ov.visible) {
      ui->set_anim_tree_bs_axis_x_label(slint::SharedString(
          "X: [" + formatFloat(ov.min_x, 1) + ", " + formatFloat(ov.max_x, 1) +
          "]"));
      ui->set_anim_tree_bs_axis_y_label(slint::SharedString(
          "Y: [" + formatFloat(ov.min_y, 1) + ", " + formatFloat(ov.max_y, 1) +
          "]"));
    }

    std::vector<AnimationTreeCanvasNodeRow> node_rows;
    node_rows.reserve(layout.nodes.size());
    for (const auto& n : layout.nodes) {
      AnimationTreeCanvasNodeRow r{};
      r.node_id = toSlint(n.node_id);
      r.title = toSlint(n.display_title);
      r.subtitle = toSlint(n.subtitle);
      r.kind_badge = toSlint(n.kind_badge);
      r.kind_int = static_cast<int>(n.kind);
      r.x = n.screen_x;
      r.y = n.screen_y;
      r.width = n.screen_w;
      r.height = n.screen_h;
      r.selected = n.selected;
      r.is_start = n.is_start_state;
      r.can_drill_down = n.can_drill_down;
      r.deletable = n.deletable;
      r.live_active = n.live_active;
      r.live_pulse = n.live_pulse;
      r.live_progress = n.live_progress;
      r.live_badge = toSlint(n.live_badge);
      node_rows.push_back(r);
    }
    syncAnimTreeVectorModel(
        node_rows, [&]() { return ui->get_anim_tree_canvas_nodes(); },
        [&](const auto& m) { ui->set_anim_tree_canvas_nodes(m); });

    std::vector<AnimationTreeCanvasPortRow> port_rows;
    port_rows.reserve(layout.ports.size());
    for (const auto& p : layout.ports) {
      AnimationTreeCanvasPortRow r{};
      r.node_id = toSlint(p.node_id);
      r.port_name = toSlint(p.port_name);
      r.is_output = p.is_output;
      r.port_type = static_cast<int>(p.port_type);
      r.connected = p.connected;
      r.is_wire_source = p.is_wire_source;
      r.is_compat_target = p.is_compatible_target;
      r.x = p.screen_x;
      r.y = p.screen_y;
      port_rows.push_back(r);
    }
    syncAnimTreeVectorModel(
        port_rows, [&]() { return ui->get_anim_tree_canvas_ports(); },
        [&](const auto& m) { ui->set_anim_tree_canvas_ports(m); });

    std::vector<AnimationTreeCanvasEdgeRow> edge_rows;
    edge_rows.reserve(layout.edges.size());
    for (const auto& e : layout.edges) {
      AnimationTreeCanvasEdgeRow r{};
      r.edge_index = e.edge_index;
      r.label = toSlint(e.label);
      r.fade_badge = toSlint(e.fade_badge);
      r.is_transition = e.is_transition;
      r.selected = e.selected;
      r.deletable = e.deletable;
      r.live_crossfade = e.live_active_crossfade;
      r.live_crossfade_progress = e.live_crossfade_progress;
      r.x = e.bbox_x;
      r.y = e.bbox_y;
      r.width = std::max(1.0f, e.bbox_w);
      r.height = std::max(1.0f, e.bbox_h);
      r.mid_x = e.mid_x;
      r.mid_y = e.mid_y;
      r.commands = toSlint(e.svg_commands);
      r.arrow_commands = toSlint(e.arrow_svg_commands);
      edge_rows.push_back(r);
    }
    syncAnimTreeVectorModel(
        edge_rows, [&]() { return ui->get_anim_tree_canvas_edges(); },
        [&](const auto& m) { ui->set_anim_tree_canvas_edges(m); });

    float wire_x = 0.0f, wire_y = 0.0f, wire_w = 1.0f, wire_h = 1.0f;
    eastl::string wire_cmd;
    const bool wire_active =
        ctrl.buildPendingWireSvg(wire_x, wire_y, wire_w, wire_h, wire_cmd);
    ui->set_anim_tree_wire_active(wire_active);
    if (wire_active) {
      ui->set_anim_tree_wire_x(wire_x);
      ui->set_anim_tree_wire_y(wire_y);
      ui->set_anim_tree_wire_w(std::max(1.0f, wire_w));
      ui->set_anim_tree_wire_h(std::max(1.0f, wire_h));
      ui->set_anim_tree_wire_commands(toSlint(wire_cmd));
    }

    // Inspector sub-lists
    std::vector<AnimationTreeTransitionCondRow> cond_rows;
    cond_rows.reserve(insp.conditions.size());
    for (size_t i = 0; i < insp.conditions.size(); ++i) {
      const auto& c = insp.conditions[i];
      AnimationTreeTransitionCondRow r{};
      r.cond_index = static_cast<int>(i);
      r.source = toSlint(c.source);
      r.param_name = toSlint(c.param_name);
      r.op = toSlint(c.op);
      r.is_bool = c.is_bool_predicate;
      r.is_int = c.is_int_predicate;
      if (c.is_bool_predicate) {
        r.value_text = slint::SharedString(c.bool_operand ? "true" : "false");
      } else if (c.is_int_predicate) {
        r.value_text = slint::SharedString(std::to_string(c.int_operand));
      } else {
        r.value_text = slint::SharedString(formatFloat(c.float_operand, 2));
      }
      cond_rows.push_back(r);
    }
    syncAnimTreeVectorModel(
        cond_rows,
        [&]() { return ui->get_anim_tree_selected_transition_conditions(); },
        [&](const auto& m) {
          ui->set_anim_tree_selected_transition_conditions(m);
        });

    std::vector<AnimationTreeBlendPointRow> pt_rows;
    if (insp.selection_kind == AnimationTreeSelectionKind::BlendSpace1D) {
      ui->set_anim_tree_inspector_bs_min_x_text(
          slint::SharedString(formatFloat(insp.min_scalar, 2)));
      ui->set_anim_tree_inspector_bs_max_x_text(
          slint::SharedString(formatFloat(insp.max_scalar, 2)));
      ui->set_anim_tree_inspector_bs_default_x_text(
          slint::SharedString(formatFloat(insp.default_scalar, 2)));
      for (size_t i = 0; i < insp.points_1d.size(); ++i) {
        AnimationTreeBlendPointRow r{};
        r.point_index = static_cast<int>(i);
        r.clip_name = toSlint(insp.points_1d[i].clip_name);
        r.x_text = slint::SharedString(formatFloat(insp.points_1d[i].scalar, 2));
        pt_rows.push_back(r);
      }
    } else if (insp.selection_kind == AnimationTreeSelectionKind::BlendSpace2D) {
      ui->set_anim_tree_inspector_bs_min_x_text(
          slint::SharedString(formatFloat(insp.min_x, 2)));
      ui->set_anim_tree_inspector_bs_max_x_text(
          slint::SharedString(formatFloat(insp.max_x, 2)));
      ui->set_anim_tree_inspector_bs_min_y_text(
          slint::SharedString(formatFloat(insp.min_y, 2)));
      ui->set_anim_tree_inspector_bs_max_y_text(
          slint::SharedString(formatFloat(insp.max_y, 2)));
      ui->set_anim_tree_inspector_bs_default_x_text(
          slint::SharedString(formatFloat(insp.default_x, 2)));
      ui->set_anim_tree_inspector_bs_default_y_text(
          slint::SharedString(formatFloat(insp.default_y, 2)));
      for (size_t i = 0; i < insp.points_2d.size(); ++i) {
        AnimationTreeBlendPointRow r{};
        r.point_index = static_cast<int>(i);
        r.clip_name = toSlint(insp.points_2d[i].clip_name);
        r.x_text = slint::SharedString(formatFloat(insp.points_2d[i].x, 2));
        r.y_text = slint::SharedString(formatFloat(insp.points_2d[i].y, 2));
        pt_rows.push_back(r);
      }
    } else if (insp.selection_kind == AnimationTreeSelectionKind::BlendPoint1D ||
               insp.selection_kind == AnimationTreeSelectionKind::BlendPoint2D) {
      ui->set_anim_tree_inspector_clip_name(toSlint(insp.point_clip_name));
      ui->set_anim_tree_inspector_bs_default_x_text(
          slint::SharedString(formatFloat(insp.coord_x, 2)));
      ui->set_anim_tree_inspector_bs_default_y_text(
          slint::SharedString(formatFloat(insp.coord_y, 2)));
    }
    syncAnimTreeVectorModel(
        pt_rows, [&]() { return ui->get_anim_tree_selected_blend_points(); },
        [&](const auto& m) { ui->set_anim_tree_selected_blend_points(m); });

    ui->set_anim_tree_inspector_clip_a(toSlint(insp.clip_a));
    ui->set_anim_tree_inspector_clip_b(toSlint(insp.clip_b));
    ui->set_anim_tree_inspector_blend2_amount(insp.amount);
    if (insp.selection_kind == AnimationTreeSelectionKind::OneShot ||
        insp.selection_kind == AnimationTreeSelectionKind::Add2) {
      ui->set_anim_tree_inspector_clip_name(toSlint(insp.clip_name));
    }
    ui->set_anim_tree_inspector_bone_filter_enabled(insp.bone_filter_enabled);
    ui->set_anim_tree_inspector_bone_filter_csv(toSlint(insp.bone_filter_csv));

    std::vector<AnimationTreeParamRow> auth_params;
    auth_params.reserve(insp.parameters.size());
    for (const auto& p : insp.parameters) {
      AnimationTreeParamRow r{};
      r.name = toSlint(p.name);
      r.kind = toSlint(p.kind);
      r.kind_int = paramKindToInt(p.kind);
      r.bool_value = p.bool_default;
      r.float_value = p.float_default;
      r.int_value = p.int_default;
      r.default_text = r.kind_int == 2
                           ? slint::SharedString(std::to_string(p.int_default))
                           : slint::SharedString(formatFloat(p.float_default, 2));
      auth_params.push_back(r);
    }
    syncAnimTreeVectorModel(
        auth_params, [&]() { return ui->get_anim_tree_authored_params(); },
        [&](const auto& m) { ui->set_anim_tree_authored_params(m); });

    // Live panel fields
    ui->set_anim_tree_live_online(snap.valid);
    ui->set_anim_tree_live_pinned(ctrl.liveBindMode() ==
                                  AnimationTreeLiveBindMode::PinnedTarget);
    ui->set_anim_tree_live_entity_name(toSlint(snap.entity_name));
    bool live_playing = false;
    if (AnimationPreviewController* preview =
            g_runtime_global_context.m_animation_preview.get()) {
      live_playing = preview->isPlaying();
    }
    ui->set_anim_tree_live_playing(live_playing);
    ui->set_anim_tree_live_active_state(toSlint(snap.active_state));
    ui->set_anim_tree_live_state_progress(snap.state_normalized_progress);
    ui->set_anim_tree_live_state_time_text(slint::SharedString(
        formatFloat(snap.state_time, 2) + " / " +
        formatFloat(snap.state_duration, 2) + "s"));
    ui->set_anim_tree_live_in_crossfade(snap.crossfade.in_crossfade);
    ui->set_anim_tree_live_crossfade_text(slint::SharedString(
        std::string(snap.crossfade.from_state.c_str()) + " -> " +
        std::string(snap.crossfade.to_state.c_str())));
    ui->set_anim_tree_live_crossfade_progress(snap.crossfade.fade_progress);
    ui->set_anim_tree_live_crossfade_captured(
        snap.crossfade.from_captured_pose);
    ui->set_anim_tree_live_oneshot_active(snap.oneshot.active);
    ui->set_anim_tree_live_oneshot_text(toSlint(snap.oneshot.clip_name));
    ui->set_anim_tree_live_oneshot_progress(snap.oneshot.normalized_progress);
    ui->set_anim_tree_live_add2_weight(snap.add2.weight);
    ui->set_anim_tree_live_hot_apply_status(
        toSlint(ctrl.lastHotApplyStatus()));

    std::vector<AnimationTreeParamRow> live_params;
    live_params.reserve(snap.params.size());
    for (const auto& p : snap.params) {
      AnimationTreeParamRow r{};
      r.name = toSlint(p.name);
      r.kind_int = liveParamKindToInt(p.kind);
      r.bool_value = p.bool_value;
      r.float_value = p.float_value;
      r.int_value = p.int_value;
      r.live_text = slint::SharedString(formatFloat(p.float_value, 2));
      live_params.push_back(r);
    }
    syncAnimTreeVectorModel(
        live_params, [&]() { return ui->get_anim_tree_live_params(); },
        [&](const auto& m) { ui->set_anim_tree_live_params(m); });

    std::vector<slint::SharedString> state_names;
    if (doc.isOpen()) {
      for (const auto& s : doc.topology().states) {
        state_names.push_back(toSlint(s.name));
      }
    }
    syncAnimTreeVectorModel(
        state_names, [&]() { return ui->get_anim_tree_live_state_names(); },
        [&](const auto& m) { ui->set_anim_tree_live_state_names(m); });
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncAnimationTreePanel] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncAnimationTreePanel] unknown exception");
  }
}

bool SlintSystem::handleAnimationTreeShortcut(const SDL_Event& event) {
  if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) {
    return false;
  }
  if (!m_anim_tree_canvas_focused ||
      g_runtime_global_context.inlineRenameActive()) {
    return false;
  }
  const auto widget =
      m_dock_manager.findWidgetByPanelKind(DockPanelKind::animation_tree);
  if (!widget) {
    return false;
  }
  auto owner = widget->ownerContainer();
  if (!owner || owner->activeWidget() != widget) {
    return false;
  }

  ensureAnimationTreeController();
  ObjectId obj_id = k_invalid_object_id;
  eastl::string obj_name;
  AnimationTree* live_tree =
      resolveLiveTreeFromController(*m_anim_tree_controller, obj_id, obj_name);
  m_anim_tree_controller->updateLiveSnapshot(live_tree, obj_id, obj_name);

  const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
  const bool shift = (event.key.mod & SDL_KMOD_SHIFT) != 0;

  if (ctrl && event.key.key == SDLK_Z) {
    if (shift ? m_anim_tree_controller->redo(live_tree)
              : m_anim_tree_controller->undo(live_tree)) {
      notifyViewportAfterAnimationTreeEdit();
    }
    syncAnimationTreePanel(true);
    return true;
  }
  if (ctrl && event.key.key == SDLK_Y) {
    if (m_anim_tree_controller->redo(live_tree)) {
      notifyViewportAfterAnimationTreeEdit();
    }
    syncAnimationTreePanel(true);
    return true;
  }
  if (ctrl && event.key.key == SDLK_S) {
    if (FileSystem* fs = g_runtime_global_context.m_file_system.get()) {
      m_anim_tree_controller->save(*fs);
    }
    syncAnimationTreePanel(true);
    return true;
  }
  if (event.key.key == SDLK_DELETE) {
    if (m_anim_tree_controller->deleteSelected(live_tree)) {
      notifyViewportAfterAnimationTreeEdit();
    }
    syncAnimationTreePanel(true);
    return true;
  }
  if (event.key.key == SDLK_ESCAPE) {
    m_anim_tree_controller->cancelPortWire();
    m_anim_tree_controller->cancelNodeDrag();
    syncAnimationTreePanel(true);
    return true;
  }
  return false;
}

}  // namespace Blunder
