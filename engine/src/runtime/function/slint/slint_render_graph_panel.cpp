#include "runtime/function/slint/slint_system.h"

#include <slint.h>

#include "editor_window.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "runtime/core/base/macro.h"
#include "runtime/function/editor/render_graph_editor_controller.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/ui/docking/dock_layout_snapshot.h"
#include "runtime/function/ui/docking/dock_node.h"
#include "runtime/function/ui/docking/dock_widget.h"
#include "runtime/platform/window/window_system.h"

namespace Blunder {
namespace {

std::string formatBytesHuman(uint64_t bytes) {
  char buf[48];
  if (bytes >= (1024ull * 1024ull)) {
    std::snprintf(buf, sizeof(buf), "%.2f MB",
                  static_cast<double>(bytes) / (1024.0 * 1024.0));
  } else if (bytes >= 1024ull) {
    std::snprintf(buf, sizeof(buf), "%.1f KB",
                  static_cast<double>(bytes) / 1024.0);
  } else {
    std::snprintf(buf, sizeof(buf), "%llu B",
                  static_cast<unsigned long long>(bytes));
  }
  return buf;
}

std::string formatUnixMsHms(int64_t unix_ms) {
  if (unix_ms <= 0) {
    return "--:--:--";
  }
  const std::time_t secs = static_cast<std::time_t>(unix_ms / 1000);
  std::tm tm_buf{};
#if defined(_WIN32)
  localtime_s(&tm_buf, &secs);
#else
  localtime_r(&secs, &tm_buf);
#endif
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", tm_buf.tm_hour,
                tm_buf.tm_min, tm_buf.tm_sec);
  return buf;
}

std::string formatParamValueText(const RenderGraphParamValue& v) {
  char buf[128];
  switch (v.type) {
    case RenderGraphParamType::Bool:
      return v.bool_val ? "true" : "false";
    case RenderGraphParamType::Int:
      std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(v.int_val));
      return buf;
    case RenderGraphParamType::UInt:
      std::snprintf(buf, sizeof(buf), "%llu",
                    static_cast<unsigned long long>(v.uint_val));
      return buf;
    case RenderGraphParamType::Float:
      std::snprintf(buf, sizeof(buf), "%.4g", static_cast<double>(v.float_val));
      return buf;
    case RenderGraphParamType::Vec2:
      std::snprintf(buf, sizeof(buf), "%.3g, %.3g",
                    static_cast<double>(v.vec_val[0]),
                    static_cast<double>(v.vec_val[1]));
      return buf;
    case RenderGraphParamType::Vec3:
      std::snprintf(buf, sizeof(buf), "%.3g, %.3g, %.3g",
                    static_cast<double>(v.vec_val[0]),
                    static_cast<double>(v.vec_val[1]),
                    static_cast<double>(v.vec_val[2]));
      return buf;
    case RenderGraphParamType::Vec4:
      std::snprintf(buf, sizeof(buf), "%.3g, %.3g, %.3g, %.3g",
                    static_cast<double>(v.vec_val[0]),
                    static_cast<double>(v.vec_val[1]),
                    static_cast<double>(v.vec_val[2]),
                    static_cast<double>(v.vec_val[3]));
      return buf;
    case RenderGraphParamType::String:
      return v.string_val;
  }
  return {};
}

std::vector<float> parseFloatList(std::string_view text) {
  std::vector<float> vals;
  std::string norm(text);
  for (char& ch : norm) {
    if (ch == ',' || ch == ';' || ch == '\t') {
      ch = ' ';
    }
  }
  std::istringstream iss(norm);
  float f = 0.0f;
  while (iss >> f) {
    vals.push_back(f);
  }
  return vals;
}

bool parseParamValueFromText(RenderGraphParamType type, std::string_view text,
                             RenderGraphParamValue& out) {
  std::string s(text);
  switch (type) {
    case RenderGraphParamType::Bool:
      out = RenderGraphParamValue::makeBool(
          s == "1" || s == "true" || s == "True" || s == "TRUE");
      return true;
    case RenderGraphParamType::Int: {
      char* end = nullptr;
      const long long v = std::strtoll(s.c_str(), &end, 10);
      if (end == s.c_str()) return false;
      out = RenderGraphParamValue::makeInt(static_cast<int64_t>(v));
      return true;
    }
    case RenderGraphParamType::UInt: {
      char* end = nullptr;
      const unsigned long long v = std::strtoull(s.c_str(), &end, 10);
      if (end == s.c_str()) return false;
      out = RenderGraphParamValue::makeUInt(static_cast<uint64_t>(v));
      return true;
    }
    case RenderGraphParamType::Float: {
      char* end = nullptr;
      const float v = std::strtof(s.c_str(), &end);
      if (end == s.c_str()) return false;
      out = RenderGraphParamValue::makeFloat(v);
      return true;
    }
    case RenderGraphParamType::Vec2: {
      const auto f = parseFloatList(text);
      if (f.empty()) return false;
      out = RenderGraphParamValue::makeVec2(f[0], f.size() > 1 ? f[1] : f[0]);
      return true;
    }
    case RenderGraphParamType::Vec3: {
      const auto f = parseFloatList(text);
      if (f.empty()) return false;
      out = RenderGraphParamValue::makeVec3(f[0], f.size() > 1 ? f[1] : f[0],
                                            f.size() > 2 ? f[2] : 0.0f);
      return true;
    }
    case RenderGraphParamType::Vec4: {
      const auto f = parseFloatList(text);
      if (f.empty()) return false;
      out = RenderGraphParamValue::makeVec4(
          f[0], f.size() > 1 ? f[1] : f[0], f.size() > 2 ? f[2] : 0.0f,
          f.size() > 3 ? f[3] : 1.0f);
      return true;
    }
    case RenderGraphParamType::String:
      out = RenderGraphParamValue::makeString(std::move(s));
      return true;
  }
  return false;
}

std::string pathToUtf8(const std::filesystem::path& path) {
  const std::u8string u8 = path.lexically_normal().generic_u8string();
  return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

template <typename Row, typename GetFn, typename SetFn>
void syncRgVectorModel(const std::vector<Row>& rows, GetFn&& get_fn,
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

struct RgScopedDispatchGuard {
  int& depth;
  explicit RgScopedDispatchGuard(int& d) : depth(d) { ++depth; }
  ~RgScopedDispatchGuard() { --depth; }
};

}  // namespace

void SlintSystem::enlargeRenderGraphDock() {
  const auto widget =
      m_dock_manager.findWidgetByPanelKind(DockPanelKind::render_graph);
  if (!widget) {
    return;
  }
  auto node = widget->ownerContainer();
  if (!node) {
    return;
  }
  const float host_h = eastl::max(m_dock_manager.hostRect().height,
                                  eastl::max(m_docking_host_h, 1.0f));
  constexpr float k_min_rg_h = 380.0f;
  for (auto parent = node->parent(); parent; parent = parent->parent()) {
    if (parent->isSplit() &&
        parent->splitDirection() == SplitDirection::vertical &&
        parent->second() == node) {
      const float ratio =
          std::clamp(1.0f - k_min_rg_h / host_h, 0.35f, 0.62f);
      parent->setSplitRatio(ratio);
    }
    node = parent;
  }
}

void SlintSystem::toggleRenderGraphDock() {
  if (m_player_hud_mode || m_project_manager_mode) {
    return;
  }
  try {
    RgScopedDispatchGuard guard(m_slint_dispatch_depth);
    if (!m_rg_controller) {
      if (RenderSystem* rs = g_runtime_global_context.m_render_system.get()) {
        m_rg_controller = std::make_unique<RenderGraphEditorController>(
            rs->frameGraphNodeRegistry().size() > 0u
                ? rs->frameGraphNodeRegistry()
                : FrameGraphNodeRegistry::createDefault());
        m_rg_controller->newFromDefault(rs->currentViewportGraphConfig());
      } else {
        m_rg_controller = std::make_unique<RenderGraphEditorController>();
      }
    }
    if (const auto existing =
            m_dock_manager.findWidgetByPanelKind(DockPanelKind::render_graph)) {
      m_dock_manager.closeWidget(existing->id());
    } else {
      auto widget = m_dock_manager.createWidget(
          defaultDockPanelTitle(DockPanelKind::render_graph),
          DockPanelKind::render_graph);
      m_dock_manager.dockToRoot(widget, DockSlot::bottom);
      enlargeRenderGraphDock();
    }
    m_docking_model_dirty = true;
    const bool dock_open =
        m_dock_manager.findWidgetByPanelKind(DockPanelKind::render_graph) !=
        nullptr;
    if (m_window_component) {
      m_window_component->operator->()->set_render_graph_dock_open(dock_open);
    }
    if (!dock_open) {
      m_rg_capture_once_pending = false;
      m_rg_panel_focused = false;
      m_docking_has_render_graph = false;
      m_cached_rg_logical_rect = {};
    } else {
      m_rg_palette_dirty = true;
    }
    if (RenderSystem* rs = g_runtime_global_context.m_render_system.get()) {
      rs->frameGraphLiveSnapshots().setCaptureEnabled(
          dock_open && m_rg_controller &&
          (!m_rg_controller->isLiveInspectorPaused() ||
           m_rg_capture_once_pending));
    }
    syncRenderGraphPanel(true);
    markFullSkiaRefresh();
    if (m_window_adapter) {
      m_window_adapter->request_redraw();
    }
    LOG_INFO("[RenderGraph] editor dock {}", dock_open ? "on" : "off");
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::toggleRenderGraphDock] {}", e.what());
  }
}

void SlintSystem::bindRenderGraphCallbacks(MainEditorWindow& component) {
  component.on_render_graph_dock_toggled([this]() { toggleRenderGraphDock(); });
  component.on_rg_shortcut_focus_changed(
      [this](bool focused) { m_rg_panel_focused = focused; });

  component.on_rg_new_requested([this]() {
    if (!m_rg_controller) return;
    if (RenderSystem* rs = g_runtime_global_context.m_render_system.get()) {
      m_rg_controller->newFromDefault(rs->currentViewportGraphConfig());
    } else {
      MainRenderGraphConfig cfg{};
      cfg.width = 1280u;
      cfg.height = 720u;
      m_rg_controller->newFromDefault(cfg);
    }
    syncRenderGraphPanel(true);
  });

  component.on_rg_open_requested(
      [this]() { m_rg_pending_dialog_kind = RgDialogKind::OpenGraph; });

  component.on_rg_save_requested([this]() {
    if (!m_rg_controller) return;
    if (!m_rg_controller->hasFilePath()) {
      m_rg_pending_dialog_kind = RgDialogKind::SaveGraphAs;
      return;
    }
    std::string err;
    if (!m_rg_controller->save(&err)) {
      LOG_WARN("[RenderGraph] save failed: {}", err.c_str());
    }
    syncRenderGraphPanel(true);
  });

  component.on_rg_save_as_requested(
      [this]() { m_rg_pending_dialog_kind = RgDialogKind::SaveGraphAs; });

  component.on_rg_undo_requested([this]() {
    if (!m_rg_controller) return;
    m_rg_controller->undo();
    syncRenderGraphPanel(true);
  });

  component.on_rg_redo_requested([this]() {
    if (!m_rg_controller) return;
    m_rg_controller->redo();
    syncRenderGraphPanel(true);
  });

  component.on_rg_fit_requested([this]() {
    if (!m_rg_controller) return;
    m_rg_controller->fitCanvasToGraph();
    syncRenderGraphPanel(true);
  });

  component.on_rg_zoom_step_requested([this](float step) {
    if (!m_rg_controller) return;
    const auto& v = m_rg_controller->viewState();
    m_rg_controller->zoomCanvasAt(step, v.viewport_width * 0.5f,
                                  v.viewport_height * 0.5f);
    syncRenderGraphPanel(true);
  });

  component.on_rg_apply_requested([this]() {
    if (!m_rg_controller) return;
    RenderSystem* rs = g_runtime_global_context.m_render_system.get();
    if (!rs) return;
    const std::string yaml = m_rg_controller->serializeCurrentYaml();
    std::string base_dir;
    if (m_rg_controller->hasFilePath()) {
      base_dir = pathToUtf8(m_rg_controller->currentFilePath().parent_path());
    }
    rs->setActiveRenderGraphAssetFromText(
        eastl::string(yaml.c_str(), yaml.size()),
        eastl::string(base_dir.c_str(), base_dir.size()));
    syncRenderGraphPanel(true);
  });

  component.on_rg_restore_default_requested([this]() {
    if (RenderSystem* rs = g_runtime_global_context.m_render_system.get()) {
      rs->clearActiveRenderGraphAsset();
    }
    syncRenderGraphPanel(true);
  });

  component.on_rg_reload_requested([this]() {
    if (!m_rg_controller) return;
    if (m_rg_controller->hasFilePath()) {
      std::string err;
      m_rg_controller->openFromFile(m_rg_controller->currentFilePath(), &err);
      if (RenderSystem* rs = g_runtime_global_context.m_render_system.get()) {
        if (rs->isRenderGraphAssetOverrideActive()) {
          const std::string utf8_path =
              pathToUtf8(m_rg_controller->currentFilePath());
          rs->setActiveRenderGraphAsset(
              eastl::string(utf8_path.c_str(), utf8_path.size()));
        }
      }
    }
    syncRenderGraphPanel(true);
  });

  component.on_rg_palette_filter_changed(
      [this](const slint::SharedString& q, const slint::SharedString& cat) {
        m_rg_palette_search = std::string(q.data(), q.size());
        m_rg_palette_category = std::string(cat.data(), cat.size());
        m_rg_palette_dirty = true;
        syncRenderGraphPanel(true);
      });

  component.on_rg_palette_add_node([this](const slint::SharedString& type_id) {
    if (!m_rg_controller) return;
    m_rg_controller->addNodeAtCanvasCenter(
        std::string_view(type_id.data(), type_id.size()));
    syncRenderGraphPanel(true);
  });

  component.on_rg_canvas_resized([this](float w, float h) {
    if (!m_rg_controller) return;
    const uint64_t rev_before = m_rg_controller->revision();
    m_rg_controller->setCanvasViewportSize(w, h);
    if (m_rg_controller->revision() != rev_before) {
      syncRenderGraphPanel(true);
    }
  });

  component.on_rg_canvas_pan([this](float dx, float dy) {
    if (!m_rg_controller) return;
    m_rg_controller->panCanvas(dx, dy);
    syncRenderGraphPanel(true);
  });

  component.on_rg_canvas_zoom([this](float delta, float cx, float cy) {
    if (!m_rg_controller) return;
    m_rg_controller->zoomCanvasAt(delta, cx, cy);
    syncRenderGraphPanel(true);
  });

  component.on_rg_canvas_empty_clicked([this]() {
    if (!m_rg_controller) return;
    m_rg_controller->cancelPortWire();
    m_rg_controller->clearSelection();
    syncRenderGraphPanel(true);
  });

  component.on_rg_canvas_cancel_wire([this]() {
    if (!m_rg_controller) return;
    m_rg_controller->cancelPortWire();
    syncRenderGraphPanel(true);
  });

  component.on_rg_canvas_pointer_moved([this](float x, float y) {
    if (!m_rg_controller || !m_rg_controller->isPortWireActive()) return;
    m_rg_controller->updatePortWirePointer(x, y);
    if (m_window_component) {
      auto& ui = *m_window_component->operator->();
      float wx = 0.0f, wy = 0.0f, ww = 1.0f, wh = 1.0f;
      std::string wcmd;
      const bool wire_active =
          m_rg_controller->buildPendingWireSvg(wx, wy, ww, wh, wcmd);
      ui.set_rg_wire_active(wire_active);
      ui.set_rg_wire_x(wx);
      ui.set_rg_wire_y(wy);
      ui.set_rg_wire_w(ww);
      ui.set_rg_wire_h(wh);
      ui.set_rg_wire_commands(slint::SharedString(wcmd.c_str()));
    }
    m_rg_last_synced_revision = m_rg_controller->revision();
  });

  component.on_rg_node_selected([this](const slint::SharedString& id) {
    if (!m_rg_controller) return;
    m_rg_controller->selectNode(std::string_view(id.data(), id.size()));
    syncRenderGraphPanel(true);
  });

  component.on_rg_node_drag_start([this](const slint::SharedString& id) {
    if (!m_rg_controller) return;
    m_rg_controller->beginNodeDrag(std::string_view(id.data(), id.size()));
    syncRenderGraphPanel(true);
  });

  component.on_rg_node_drag_move(
      [this](const slint::SharedString& id, float dx, float dy) {
        if (!m_rg_controller) return;
        m_rg_controller->updateNodeDragDelta(
            std::string_view(id.data(), id.size()), dx, dy);
        syncRenderGraphPanel(true);
      });

  component.on_rg_node_drag_end([this](const slint::SharedString& id) {
    if (!m_rg_controller) return;
    m_rg_controller->endNodeDrag(std::string_view(id.data(), id.size()));
    syncRenderGraphPanel(true);
  });

  component.on_rg_node_delete_requested([this](const slint::SharedString& id) {
    if (!m_rg_controller) return;
    m_rg_controller->deleteNode(std::string_view(id.data(), id.size()));
    syncRenderGraphPanel(true);
  });

  component.on_rg_port_clicked([this](const slint::SharedString& node_id,
                                      const slint::SharedString& port_name,
                                      bool is_output, float px, float py) {
    if (!m_rg_controller) return;
    const RenderGraphPortRef ref{std::string(node_id.data(), node_id.size()),
                                 std::string(port_name.data(), port_name.size()),
                                 is_output};
    if (!m_rg_controller->isPortWireActive()) {
      m_rg_controller->beginPortWire(ref, px, py);
    } else if (m_rg_controller->wireSource() == ref) {
      m_rg_controller->cancelPortWire();
    } else {
      std::string err;
      if (!m_rg_controller->completePortWire(ref, &err)) {
        LOG_WARN("[RenderGraph] connect rejected: {}", err.c_str());
      }
    }
    syncRenderGraphPanel(true);
  });

  component.on_rg_port_disconnect_requested(
      [this](const slint::SharedString& node_id,
             const slint::SharedString& port_name, bool is_output) {
        if (!m_rg_controller) return;
        const RenderGraphPortRef ref{
            std::string(node_id.data(), node_id.size()),
            std::string(port_name.data(), port_name.size()), is_output};
        m_rg_controller->disconnectPort(ref);
        syncRenderGraphPanel(true);
      });

  component.on_rg_edge_selected([this](int edge_index) {
    if (!m_rg_controller) return;
    m_rg_controller->selectEdge(edge_index);
    syncRenderGraphPanel(true);
  });

  component.on_rg_edge_delete_requested([this](int edge_index) {
    if (!m_rg_controller || edge_index < 0) return;
    m_rg_controller->disconnectEdge(static_cast<size_t>(edge_index));
    syncRenderGraphPanel(true);
  });

  component.on_rg_selected_label_committed(
      [this](const slint::SharedString& label) {
        if (!m_rg_controller || m_rg_controller->selectedNodeId().empty()) {
          return;
        }
        m_rg_controller->setNodeLabel(
            m_rg_controller->selectedNodeId(),
            std::string(label.data(), label.size()));
        syncRenderGraphPanel(true);
      });

  component.on_rg_selected_enabled_toggled([this](bool enabled) {
    if (!m_rg_controller || m_rg_controller->selectedNodeId().empty()) return;
    m_rg_controller->setNodeEnabled(m_rg_controller->selectedNodeId(), enabled);
    syncRenderGraphPanel(true);
  });

  component.on_rg_selected_sink_toggled([this](bool sink) {
    if (!m_rg_controller || m_rg_controller->selectedNodeId().empty()) return;
    m_rg_controller->setNodeSink(m_rg_controller->selectedNodeId(), sink);
    syncRenderGraphPanel(true);
  });

  component.on_rg_selected_queue_changed([this](int q) {
    if (!m_rg_controller || m_rg_controller->selectedNodeId().empty()) return;
    m_rg_controller->setNodeQueue(
        m_rg_controller->selectedNodeId(),
        q == 1 ? FrameGraphQueueKind::AsyncCompute
               : FrameGraphQueueKind::Graphics);
    syncRenderGraphPanel(true);
  });

  component.on_rg_selected_parallel_toggled([this](bool allow) {
    if (!m_rg_controller || m_rg_controller->selectedNodeId().empty()) return;
    m_rg_controller->setNodeAllowParallel(m_rg_controller->selectedNodeId(),
                                          allow);
    syncRenderGraphPanel(true);
  });

  component.on_rg_param_bool_toggled(
      [this](const slint::SharedString& key, bool val) {
        if (!m_rg_controller || m_rg_controller->selectedNodeId().empty()) {
          return;
        }
        m_rg_controller->setNodeParameter(
            m_rg_controller->selectedNodeId(),
            std::string_view(key.data(), key.size()),
            RenderGraphParamValue::makeBool(val));
        syncRenderGraphPanel(true);
      });

  component.on_rg_param_text_committed(
      [this](const slint::SharedString& key, const slint::SharedString& val) {
        if (!m_rg_controller || m_rg_controller->selectedNodeId().empty()) {
          return;
        }
        const std::string& nid = m_rg_controller->selectedNodeId();
        const RenderGraphNodeEntry* node = m_rg_controller->asset().findNode(nid);
        if (!node) return;
        const std::string_view key_sv(key.data(), key.size());
        RenderGraphParamType ptype = RenderGraphParamType::String;
        if (const RenderGraphParamValue* existing = node->findParam(key_sv)) {
          ptype = existing->type;
        } else if (const FrameGraphNodeDescriptor* desc =
                       m_rg_controller->registry().find(node->type)) {
          for (const auto& ps : desc->parameters) {
            if (ps.name == key_sv) {
              ptype = ps.type;
              break;
            }
          }
        }
        RenderGraphParamValue parsed{};
        if (parseParamValueFromText(
                ptype, std::string_view(val.data(), val.size()), parsed)) {
          m_rg_controller->setNodeParameter(nid, key_sv, parsed);
          syncRenderGraphPanel(true);
        }
      });

  component.on_rg_shader_browse_requested([this]() {
    if (!m_rg_controller || m_rg_controller->selectedNodeId().empty()) return;
    m_rg_pending_shader_node_id = m_rg_controller->selectedNodeId();
    m_rg_pending_dialog_kind = RgDialogKind::BrowseShader;
  });

  component.on_rg_custom_port_add_requested([this]() {
    if (!m_rg_controller || m_rg_controller->selectedNodeId().empty()) return;
    const std::string& nid = m_rg_controller->selectedNodeId();
    const RenderGraphNodeEntry* node = m_rg_controller->asset().findNode(nid);
    if (!node) return;
    RenderGraphPortDecl p{};
    p.name = "port_" + std::to_string(node->ports.size());
    p.direction = RenderGraphPortDirection::Input;
    p.shape = FrameGraphResourceShape::Texture;
    p.usage = FrameGraphUsage::Sampled;
    p.format = FrameGraphFormat::Undefined;
    p.set = 0u;
    p.binding = static_cast<uint32_t>(node->ports.size());
    m_rg_controller->addCustomPort(nid, std::move(p));
    syncRenderGraphPanel(true);
  });

  component.on_rg_custom_port_remove_requested([this](int idx) {
    if (!m_rg_controller || m_rg_controller->selectedNodeId().empty() ||
        idx < 0) {
      return;
    }
    m_rg_controller->removeCustomPort(m_rg_controller->selectedNodeId(),
                                      static_cast<size_t>(idx));
    syncRenderGraphPanel(true);
  });

  component.on_rg_custom_port_edited(
      [this](int idx, const slint::SharedString& name,
             const slint::SharedString& dir, const slint::SharedString& shape,
             const slint::SharedString& usage, const slint::SharedString& fmt,
             const slint::SharedString& set_s,
             const slint::SharedString& bind_s) {
        if (!m_rg_controller || m_rg_controller->selectedNodeId().empty() ||
            idx < 0) {
          return;
        }
        const std::string& nid = m_rg_controller->selectedNodeId();
        const RenderGraphNodeEntry* node = m_rg_controller->asset().findNode(nid);
        if (!node || static_cast<size_t>(idx) >= node->ports.size()) return;
        RenderGraphPortDecl p = node->ports[static_cast<size_t>(idx)];
        p.name = std::string(name.data(), name.size());
        parseRenderGraphPortDirection(std::string_view(dir.data(), dir.size()),
                                      p.direction);
        parseFrameGraphResourceShape(
            std::string_view(shape.data(), shape.size()), p.shape);
        parseFrameGraphUsage(std::string_view(usage.data(), usage.size()),
                             p.usage);
        parseFrameGraphFormat(std::string_view(fmt.data(), fmt.size()),
                              p.format);
        p.set = static_cast<uint32_t>(std::strtoul(set_s.data(), nullptr, 10));
        p.binding =
            static_cast<uint32_t>(std::strtoul(bind_s.data(), nullptr, 10));
        m_rg_controller->updateCustomPort(nid, static_cast<size_t>(idx), p);
        syncRenderGraphPanel(true);
      });

  component.on_rg_push_const_add_requested([this]() {
    if (!m_rg_controller || m_rg_controller->selectedNodeId().empty()) return;
    const std::string& nid = m_rg_controller->selectedNodeId();
    const RenderGraphNodeEntry* node = m_rg_controller->asset().findNode(nid);
    if (!node) return;
    RenderGraphPushConstantEntry entry{};
    entry.name = "param_" + std::to_string(node->push_constants.size());
    entry.value = RenderGraphParamValue::makeFloat(1.0f);
    m_rg_controller->addPushConstant(nid, std::move(entry));
    syncRenderGraphPanel(true);
  });

  component.on_rg_push_const_remove_requested([this](int idx) {
    if (!m_rg_controller || m_rg_controller->selectedNodeId().empty() ||
        idx < 0) {
      return;
    }
    m_rg_controller->removePushConstant(m_rg_controller->selectedNodeId(),
                                        static_cast<size_t>(idx));
    syncRenderGraphPanel(true);
  });

  component.on_rg_push_const_edited(
      [this](int idx, const slint::SharedString& name,
             const slint::SharedString& type_s,
             const slint::SharedString& val_s) {
        if (!m_rg_controller || m_rg_controller->selectedNodeId().empty() ||
            idx < 0) {
          return;
        }
        const std::string& nid = m_rg_controller->selectedNodeId();
        RenderGraphParamType ptype = RenderGraphParamType::Float;
        if (!parseRenderGraphParamType(
                std::string_view(type_s.data(), type_s.size()), ptype)) {
          return;
        }
        RenderGraphParamValue val{};
        if (!parseParamValueFromText(
                ptype, std::string_view(val_s.data(), val_s.size()), val)) {
          return;
        }
        RenderGraphPushConstantEntry entry{};
        entry.name = std::string(name.data(), name.size());
        entry.value = std::move(val);
        m_rg_controller->updatePushConstant(nid, static_cast<size_t>(idx),
                                            entry);
        syncRenderGraphPanel(true);
      });

  component.on_rg_live_pause_toggled([this]() {
    if (!m_rg_controller) return;
    const bool next_paused = !m_rg_controller->isLiveInspectorPaused();
    m_rg_controller->setLiveInspectorPaused(next_paused);
    if (RenderSystem* rs = g_runtime_global_context.m_render_system.get()) {
      const bool dock_open =
          m_dock_manager.findWidgetByPanelKind(DockPanelKind::render_graph) !=
          nullptr;
      rs->frameGraphLiveSnapshots().setCaptureEnabled(
          dock_open && (!next_paused || m_rg_capture_once_pending));
    }
    syncRenderGraphPanel(true);
  });

  component.on_rg_live_capture_now_requested([this]() {
    if (!m_rg_controller) return;
    if (RenderSystem* rs = g_runtime_global_context.m_render_system.get()) {
      auto& store = rs->frameGraphLiveSnapshots();
      m_rg_capture_once_base_seq = store.sequence();
      m_rg_capture_once_pending = true;
      store.setCaptureEnabled(true);
      rs->requestViewportRedraw();
    }
    syncRenderGraphPanel(true);
  });

  component.on_rg_live_pass_selected([this](int live_order) {
    if (!m_rg_controller || live_order < 0) return;
    m_rg_controller->selectLivePass(static_cast<uint32_t>(live_order));
    syncRenderGraphPanel(true);
  });

  component.on_rg_live_resource_selected([this](int resource_index) {
    if (!m_rg_controller || resource_index < 0) return;
    m_rg_controller->selectLiveResource(static_cast<uint32_t>(resource_index));
    syncRenderGraphPanel(true);
  });

  component.on_rg_diagnostic_clicked([this](int diag_index) {
    if (!m_rg_controller || diag_index < 0) return;
    m_rg_controller->focusDiagnostic(static_cast<size_t>(diag_index));
    syncRenderGraphPanel(true);
  });
}

void SlintSystem::processPendingRenderGraphDialogs() {
  if (m_rg_pending_dialog_kind != RgDialogKind::None) {
    const RgDialogKind kind = m_rg_pending_dialog_kind;
    m_rg_pending_dialog_kind = RgDialogKind::None;
    if (kind == RgDialogKind::OpenGraph) {
      openRenderGraphOpenDialog();
    } else if (kind == RgDialogKind::SaveGraphAs) {
      openRenderGraphSaveAsDialog();
    } else if (kind == RgDialogKind::BrowseShader) {
      openRenderGraphShaderDialog(m_rg_pending_shader_node_id);
      m_rg_pending_shader_node_id.clear();
    }
  }

  bool has_completed = false;
  RgDialogKind done_kind = RgDialogKind::None;
  std::string done_path;
  std::string done_node_id;
  if (m_rg_dialog_state) {
    std::lock_guard<std::mutex> lock(m_rg_dialog_state->mutex);
    if (m_rg_dialog_state->has_completed) {
      has_completed = true;
      done_kind = m_rg_dialog_state->completed_kind;
      done_path = std::move(m_rg_dialog_state->completed_path);
      done_node_id = std::move(m_rg_dialog_state->completed_shader_node_id);
      m_rg_dialog_state->completed_kind = RgDialogKind::None;
      m_rg_dialog_state->has_completed = false;
    }
  }
  if (!has_completed || done_path.empty() || !m_rg_controller) {
    return;
  }

  if (done_kind == RgDialogKind::OpenGraph) {
    std::string err;
    if (!m_rg_controller->openFromFile(pathFromUtf8(done_path), &err)) {
      LOG_WARN("[RenderGraph] failed to open '{}': {}", done_path.c_str(),
               err.c_str());
    }
    syncRenderGraphPanel(true);
  } else if (done_kind == RgDialogKind::SaveGraphAs) {
    std::filesystem::path p = pathFromUtf8(done_path);
    if (!p.has_extension()) {
      p.replace_extension(".rendergraph");
    }
    std::string err;
    if (!m_rg_controller->saveAs(p, &err)) {
      LOG_WARN("[RenderGraph] failed to save '{}': {}", pathToUtf8(p).c_str(),
               err.c_str());
    }
    syncRenderGraphPanel(true);
  } else if (done_kind == RgDialogKind::BrowseShader) {
    m_rg_controller->setCustomShaderPath(done_node_id, done_path);
    syncRenderGraphPanel(true);
  }
}

void SlintSystem::openRenderGraphOpenDialog() {
  if (!m_window_system || !m_rg_dialog_state) return;
  static const SDL_DialogFileFilter filters[] = {
      {"Render Graph", "rendergraph;yaml;json"},
      {"All Files", "*"},
  };
  struct Ctx {
    std::weak_ptr<RgDialogSharedState> state;
    RgDialogKind kind;
  };
  auto* ctx = new Ctx{m_rg_dialog_state, RgDialogKind::OpenGraph};
  SDL_ShowOpenFileDialog(
      [](void* userdata, const char* const* filelist, int) {
        std::unique_ptr<Ctx> cb(static_cast<Ctx*>(userdata));
        if (!cb || !filelist || !filelist[0]) return;
        auto state = cb->state.lock();
        if (!state) return;
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->alive) return;
        state->completed_kind = cb->kind;
        state->completed_path = filelist[0];
        state->completed_shader_node_id.clear();
        state->has_completed = true;
      },
      ctx, m_window_system->getNativeWindow(), filters, 2, nullptr, false);
}

void SlintSystem::openRenderGraphSaveAsDialog() {
  if (!m_window_system || !m_rg_dialog_state) return;
  static const SDL_DialogFileFilter filters[] = {
      {"Render Graph", "rendergraph"},
      {"JSON Render Graph", "json"},
      {"All Files", "*"},
  };
  struct Ctx {
    std::weak_ptr<RgDialogSharedState> state;
    RgDialogKind kind;
  };
  auto* ctx = new Ctx{m_rg_dialog_state, RgDialogKind::SaveGraphAs};
  SDL_ShowSaveFileDialog(
      [](void* userdata, const char* const* filelist, int) {
        std::unique_ptr<Ctx> cb(static_cast<Ctx*>(userdata));
        if (!cb || !filelist || !filelist[0]) return;
        auto state = cb->state.lock();
        if (!state) return;
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->alive) return;
        state->completed_kind = cb->kind;
        state->completed_path = filelist[0];
        state->completed_shader_node_id.clear();
        state->has_completed = true;
      },
      ctx, m_window_system->getNativeWindow(), filters, 3, nullptr);
}

void SlintSystem::openRenderGraphShaderDialog(const std::string& node_id) {
  if (!m_window_system || !m_rg_dialog_state) return;
  static const SDL_DialogFileFilter filters[] = {
      {"Slang Shader", "slang"},
      {"All Files", "*"},
  };
  struct Ctx {
    std::weak_ptr<RgDialogSharedState> state;
    RgDialogKind kind;
    std::string shader_node_id;
  };
  auto* ctx = new Ctx{m_rg_dialog_state, RgDialogKind::BrowseShader, node_id};
  SDL_ShowOpenFileDialog(
      [](void* userdata, const char* const* filelist, int) {
        std::unique_ptr<Ctx> cb(static_cast<Ctx*>(userdata));
        if (!cb || !filelist || !filelist[0]) return;
        auto state = cb->state.lock();
        if (!state) return;
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->alive) return;
        state->completed_kind = cb->kind;
        state->completed_path = filelist[0];
        state->completed_shader_node_id = cb->shader_node_id;
        state->has_completed = true;
      },
      ctx, m_window_system->getNativeWindow(), filters, 2, nullptr, false);
}

bool SlintSystem::renderGraphDockIsActive() const {
  if (!m_window_component || m_player_hud_mode || m_project_manager_mode) {
    return false;
  }
  const auto widget =
      m_dock_manager.findWidgetByPanelKind(DockPanelKind::render_graph);
  if (!widget) {
    return false;
  }
  if (!widget->isAutoHide()) {
    if (const auto container = widget->ownerContainer()) {
      const auto active = container->activeWidget();
      if (active && active->id() == widget->id()) {
        return true;
      }
    }
  }
  const DockLayoutModel model = m_dock_manager.buildLayoutModel();
  for (const DockAutoHideOverlayView& overlay : model.auto_hide_overlays) {
    if (overlay.panel_kind == DockPanelKind::render_graph &&
        overlay.content_rect.valid()) {
      return true;
    }
  }
  return false;
}

bool SlintSystem::handleRenderGraphShortcut(const SDL_Event& event) {
  if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) {
    return false;
  }
  if (!m_rg_controller || !m_rg_panel_focused ||
      g_runtime_global_context.inlineRenameActive() ||
      !renderGraphDockIsActive()) {
    return false;
  }
  const bool alt_or_gui =
      (event.key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI)) != 0;
  const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0 && !alt_or_gui;
  const bool shift = (event.key.mod & SDL_KMOD_SHIFT) != 0;

  if (ctrl && event.key.key == SDLK_Z) {
    if (shift) {
      m_rg_controller->redo();
    } else {
      m_rg_controller->undo();
    }
    syncRenderGraphPanel(true);
    return true;
  }
  if (ctrl && event.key.key == SDLK_Y) {
    m_rg_controller->redo();
    syncRenderGraphPanel(true);
    return true;
  }
  if (ctrl && !shift && event.key.key == SDLK_S) {
    if (!m_rg_controller->hasFilePath()) {
      m_rg_pending_dialog_kind = RgDialogKind::SaveGraphAs;
    } else {
      std::string err;
      if (!m_rg_controller->save(&err)) {
        LOG_WARN("[RenderGraph] save failed: {}", err.c_str());
      }
      syncRenderGraphPanel(true);
    }
    return true;
  }
  if (!ctrl && !alt_or_gui && event.key.key == SDLK_DELETE) {
    if (!m_rg_controller->selectedNodeId().empty()) {
      m_rg_controller->deleteNode(m_rg_controller->selectedNodeId());
    } else if (m_rg_controller->selectedEdgeIndex() >= 0) {
      m_rg_controller->disconnectEdge(
          static_cast<size_t>(m_rg_controller->selectedEdgeIndex()));
    }
    syncRenderGraphPanel(true);
    return true;
  }
  if (!ctrl && !alt_or_gui && !shift && event.key.key == SDLK_ESCAPE &&
      m_rg_controller->isPortWireActive()) {
    m_rg_controller->cancelPortWire();
    syncRenderGraphPanel(true);
    return true;
  }
  return false;
}

void SlintSystem::syncRenderGraphPanel(bool force) {
  if (!m_window_component) {
    return;
  }
  auto& ui = *m_window_component->operator->();
  const bool dock_open =
      m_dock_manager.findWidgetByPanelKind(DockPanelKind::render_graph) !=
      nullptr;
  if (dock_open != m_rg_last_dock_open) {
    m_rg_last_dock_open = dock_open;
    ui.set_render_graph_dock_open(dock_open);
  }

  RenderSystem* rs = g_runtime_global_context.m_render_system.get();
  if (!dock_open) {
    m_rg_capture_once_pending = false;
    m_rg_panel_focused = false;
    if (rs) {
      rs->frameGraphLiveSnapshots().setCaptureEnabled(false);
    }
    return;
  }
  if (!m_rg_controller) {
    return;
  }

  if (rs) {
    auto& store = rs->frameGraphLiveSnapshots();
    const uint64_t now_ms = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
    if (m_rg_capture_once_pending) {
      store.setCaptureEnabled(true);
      if (store.sequence() > m_rg_capture_once_base_seq) {
        m_rg_controller->pollLiveSnapshot(store, now_ms, true);
        m_rg_capture_once_pending = false;
        store.setCaptureEnabled(!m_rg_controller->isLiveInspectorPaused());
      }
    } else {
      store.setCaptureEnabled(!m_rg_controller->isLiveInspectorPaused());
      m_rg_controller->pollLiveSnapshot(store, now_ms, false);
    }
    m_rg_controller->syncHotReloadStatus(
        rs->renderGraphHotReload(), rs->isRenderGraphAssetOverrideActive(),
        std::string_view(rs->activeRenderGraphPath().data(),
                         rs->activeRenderGraphPath().size()));
  }

  const auto& hr = m_rg_controller->hotReloadStatus();
  const uint64_t rev = m_rg_controller->revision();
  const uint64_t live_rev = m_rg_controller->liveRevision();
  const uint64_t live_seq =
      rs ? rs->frameGraphLiveSnapshots().sequence() : 0u;
  const bool edit_changed = force || (rev != m_rg_last_synced_revision);
  const bool live_changed = force ||
                            (live_rev != m_rg_last_synced_live_revision) ||
                            (live_seq != m_rg_last_synced_live_seq);
  const bool hr_changed = force ||
                          (hr.active_generation != m_rg_last_synced_hr_gen) ||
                          (hr.fallback_count != m_rg_last_synced_hr_fb) ||
                          (static_cast<int>(hr.state) !=
                           m_rg_last_synced_hr_state) ||
                          (hr.last_error != m_rg_last_synced_hr_error);
  const bool palette_changed = force || m_rg_palette_dirty;
  if (!edit_changed && !live_changed && !hr_changed && !palette_changed) {
    return;
  }
  m_rg_last_synced_revision = rev;
  m_rg_last_synced_live_revision = live_rev;
  m_rg_last_synced_live_seq = live_seq;
  m_rg_last_synced_hr_gen = hr.active_generation;
  m_rg_last_synced_hr_fb = hr.fallback_count;
  m_rg_last_synced_hr_state = static_cast<int>(hr.state);
  m_rg_last_synced_hr_error = hr.last_error;

  try {
    // 1. Toolbar & Hot Reload strip
    if (edit_changed) {
      const std::string file_label =
          m_rg_controller->hasFilePath()
              ? pathToUtf8(m_rg_controller->currentFilePath().filename())
              : "Untitled.rendergraph";
      ui.set_rg_file_label(slint::SharedString(file_label.c_str()));
      ui.set_rg_is_dirty(m_rg_controller->isDirty());
      ui.set_rg_can_undo(m_rg_controller->canUndo());
      ui.set_rg_can_redo(m_rg_controller->canRedo());
      char zoom_buf[32];
      std::snprintf(zoom_buf, sizeof(zoom_buf), "%d%%",
                    static_cast<int>(std::lround(
                        m_rg_controller->viewState().zoom * 100.0f)));
      ui.set_rg_zoom_percent_text(slint::SharedString(zoom_buf));
      ui.set_rg_zoom_scale(m_rg_controller->viewState().zoom);
    }

    if (hr_changed || edit_changed) {
      ui.set_rg_hot_reload_state(static_cast<int>(hr.state));
      char hr_buf[160];
      switch (hr.state) {
        case RenderGraphHotReloadStatus::State::ActiveOk:
          std::snprintf(hr_buf, sizeof(hr_buf),
                        "Active · Gen #%llu · Reloaded %s",
                        static_cast<unsigned long long>(hr.active_generation),
                        formatUnixMsHms(hr.last_reload_unix_ms).c_str());
          break;
        case RenderGraphHotReloadStatus::State::FallbackKeptActive:
          std::snprintf(hr_buf, sizeof(hr_buf),
                        "Fallback (Kept Gen #%llu) · %s",
                        static_cast<unsigned long long>(hr.active_generation),
                        formatUnixMsHms(hr.last_reload_unix_ms).c_str());
          break;
        case RenderGraphHotReloadStatus::State::ErrorDefaultFallback:
          std::snprintf(hr_buf, sizeof(hr_buf), "Error (Default Fallback) · %s",
                        formatUnixMsHms(hr.last_reload_unix_ms).c_str());
          break;
        case RenderGraphHotReloadStatus::State::DefaultPipeline:
        default:
          std::snprintf(hr_buf, sizeof(hr_buf), "Default Pipeline");
          break;
      }
      ui.set_rg_hot_reload_badge(slint::SharedString(hr_buf));
      ui.set_rg_hot_reload_error(slint::SharedString(hr.last_error.c_str()));
    }

    // 2. Palette (in-place update, only when filter/dock changes)
    if (palette_changed) {
      m_rg_palette_dirty = false;
      std::vector<slint::SharedString> cat_rows;
      cat_rows.push_back(slint::SharedString("All"));
      for (const auto& c : m_rg_controller->paletteCategories()) {
        cat_rows.push_back(slint::SharedString(c.c_str()));
      }
      syncRgVectorModel(
          cat_rows, [&ui]() { return ui.get_rg_palette_categories(); },
          [&ui](const auto& m) { ui.set_rg_palette_categories(m); });

      std::vector<RenderGraphPaletteItem> pal_rows;
      for (const auto* d : m_rg_controller->filterPalette(
               m_rg_palette_search, m_rg_palette_category)) {
        RenderGraphPaletteItem item{};
        item.type_id = slint::SharedString(d->type_id.c_str());
        item.display_name = slint::SharedString(d->display_name.c_str());
        item.category = slint::SharedString(d->category.c_str());
        item.description = slint::SharedString(d->description.c_str());
        item.is_custom = (d->type_id == "CustomComputePass" ||
                          d->type_id == "CustomFullscreenPass");
        pal_rows.push_back(item);
      }
      syncRgVectorModel(
          pal_rows, [&ui]() { return ui.get_rg_palette_items(); },
          [&ui](const auto& m) { ui.set_rg_palette_items(m); });
    }

    // 3. Canvas layout (in-place update preserves repeater drag state)
    if (edit_changed || live_changed) {
      std::vector<RenderGraphNodeLayout> nodes;
      std::vector<RenderGraphPortLayout> ports;
      std::vector<RenderGraphEdgeLayout> edges;
      m_rg_controller->buildCanvasLayout(nodes, ports, edges);

      std::vector<RenderGraphCanvasNodeRow> node_rows;
      node_rows.reserve(nodes.size());
      for (const auto& n : nodes) {
        RenderGraphCanvasNodeRow row{};
        row.node_id = slint::SharedString(n.node_id.c_str());
        row.type_id = slint::SharedString(n.type_id.c_str());
        row.label = slint::SharedString(n.display_label.c_str());
        row.category = slint::SharedString(n.category.c_str());
        row.queue_label = slint::SharedString(
            n.queue == FrameGraphQueueKind::AsyncCompute ? "AC" : "GFX");
        row.is_async_compute = (n.queue == FrameGraphQueueKind::AsyncCompute);
        row.enabled = n.enabled;
        row.sink = n.sink;
        row.is_custom = n.is_custom;
        row.selected = n.selected;
        row.has_error = n.has_error;
        row.has_warning = n.has_warning;
        row.live_highlighted = n.live_highlighted;
        row.live_executed = n.live_executed;
        if (m_rg_controller->liveSnapshot()) {
          if (n.live_executed) {
            char bbuf[64];
            if (n.live_has_gpu_ms) {
              std::snprintf(bbuf, sizeof(bbuf), "W%u · C %.2f · G %.2fms",
                            n.live_wave_index, n.live_cpu_ms, n.live_gpu_ms);
            } else {
              std::snprintf(bbuf, sizeof(bbuf), "W%u · %.2fms",
                            n.live_wave_index, n.live_cpu_ms);
            }
            row.live_badge = slint::SharedString(bbuf);
          } else {
            row.live_badge = slint::SharedString("Culled");
          }
        }
        row.x = n.screen_x;
        row.y = n.screen_y;
        row.width = n.screen_w;
        row.height = n.screen_h;
        node_rows.push_back(row);
      }
      syncRgVectorModel(
          node_rows, [&ui]() { return ui.get_rg_canvas_nodes(); },
          [&ui](const auto& m) { ui.set_rg_canvas_nodes(m); });

      if (edit_changed) {
        std::vector<RenderGraphCanvasPortRow> port_rows;
        port_rows.reserve(ports.size());
        for (const auto& p : ports) {
          RenderGraphCanvasPortRow row{};
          row.node_id = slint::SharedString(p.node_id.c_str());
          row.port_name = slint::SharedString(p.port_name.c_str());
          row.is_output = p.is_output;
          row.shape_kind = static_cast<int>(p.shape);
          row.usage_kind = static_cast<int>(p.usage);
          row.connected = p.connected;
          row.is_drag_source = p.is_drag_source;
          row.is_compat_target = p.is_compatible_target;
          row.is_incompat_target = p.is_incompatible_target;
          std::string tip = p.port_name + " (" +
                            frameGraphResourceShapeName(p.shape) + ", " +
                            frameGraphUsageName(p.usage) + ")";
          if (!p.compat_tooltip.empty()) {
            tip += " — " + p.compat_tooltip;
          }
          row.tooltip = slint::SharedString(tip.c_str());
          row.x = p.screen_x;
          row.y = p.screen_y;
          port_rows.push_back(row);
        }
        syncRgVectorModel(
            port_rows, [&ui]() { return ui.get_rg_canvas_ports(); },
            [&ui](const auto& m) { ui.set_rg_canvas_ports(m); });
      }

      std::vector<RenderGraphCanvasEdgeRow> edge_rows;
      edge_rows.reserve(edges.size());
      for (const auto& e : edges) {
        RenderGraphCanvasEdgeRow row{};
        row.edge_index = e.edge_index;
        std::string lbl =
            e.resource_id.empty()
                ? (e.from_node + "." + e.from_port + " → " + e.to_node + "." +
                   e.to_port)
                : e.resource_id;
        row.resource_label = slint::SharedString(lbl.c_str());
        row.is_buffer = (e.shape == FrameGraphResourceShape::Buffer);
        row.selected = e.selected;
        row.highlighted = e.highlighted;
        row.x = e.bbox_x;
        row.y = e.bbox_y;
        row.width = e.bbox_w;
        row.height = e.bbox_h;
        row.mid_x = e.bbox_x + e.bbox_w * 0.5f;
        row.mid_y = e.bbox_y + e.bbox_h * 0.5f;
        row.commands = slint::SharedString(e.svg_commands.c_str());
        edge_rows.push_back(row);
      }
      syncRgVectorModel(
          edge_rows, [&ui]() { return ui.get_rg_canvas_edges(); },
          [&ui](const auto& m) { ui.set_rg_canvas_edges(m); });
      ui.set_rg_selected_edge_index(m_rg_controller->selectedEdgeIndex());

      if (edit_changed) {
        float wx = 0.0f, wy = 0.0f, ww = 1.0f, wh = 1.0f;
        std::string wcmd;
        const bool wire_active =
            m_rg_controller->buildPendingWireSvg(wx, wy, ww, wh, wcmd);
        ui.set_rg_wire_active(wire_active);
        ui.set_rg_wire_x(wx);
        ui.set_rg_wire_y(wy);
        ui.set_rg_wire_w(ww);
        ui.set_rg_wire_h(wh);
        ui.set_rg_wire_commands(slint::SharedString(wcmd.c_str()));
      }
    }

    // 4. Node Inspector (only refresh on edit/selection changes, never on
    // periodic 250ms live polling so in-progress text typing is preserved)
    if (edit_changed) {
      const RenderGraphAsset& asset = m_rg_controller->asset();
      char sum_buf[192];
      std::snprintf(
          sum_buf, sizeof(sum_buf),
          "Graph: %s\nNodes: %zu · Edges: %zu\nExternals: %zu · Transients: %zu\n\nSelect a node to edit properties, or switch to Live Inspector.",
          asset.name.empty() ? "(unnamed)" : asset.name.c_str(),
          asset.nodes.size(), asset.edges.size(), asset.externals.size(),
          asset.transients.size());
      ui.set_rg_asset_summary_text(slint::SharedString(sum_buf));

      const RenderGraphNodeEntry* sel =
          m_rg_controller->selectedNodeId().empty()
              ? nullptr
              : asset.findNode(m_rg_controller->selectedNodeId());
      ui.set_rg_has_selected_node(sel != nullptr);
      if (sel != nullptr) {
        const FrameGraphNodeDescriptor* desc =
            m_rg_controller->registry().find(sel->type);
        const bool is_custom = (sel->type == "CustomComputePass" ||
                                sel->type == "CustomFullscreenPass");
        ui.set_rg_selected_node_id(slint::SharedString(sel->id.c_str()));
        ui.set_rg_selected_node_type(slint::SharedString(sel->type.c_str()));
        ui.set_rg_selected_node_label(slint::SharedString(sel->label.c_str()));
        ui.set_rg_selected_node_enabled(sel->enabled);
        ui.set_rg_selected_node_sink(
            sel->has_explicit_sink
                ? sel->sink
                : (desc ? desc->default_sink : sel->sink));
        const FrameGraphQueueKind q =
            sel->has_explicit_queue
                ? sel->queue
                : (desc ? desc->default_queue : sel->queue);
        ui.set_rg_selected_node_queue(
            q == FrameGraphQueueKind::AsyncCompute ? 1 : 0);
        ui.set_rg_selected_node_parallel(
            !is_custom && (sel->has_allow_parallel_override
                               ? sel->allow_parallel_record
                               : (desc ? desc->default_allow_parallel_record
                                       : sel->allow_parallel_record)));
        ui.set_rg_selected_node_is_custom(is_custom);
        ui.set_rg_selected_node_allows_custom_ports(
            desc != nullptr && desc->allows_custom_ports);

        std::vector<RenderGraphParamRow> param_rows;
        if (desc != nullptr) {
          for (const auto& ps : desc->parameters) {
            const RenderGraphParamValue* val = sel->findParam(ps.name);
            const RenderGraphParamValue& eff = val ? *val : ps.default_value;
            RenderGraphParamRow pr{};
            pr.name = slint::SharedString(ps.name.c_str());
            pr.type_kind = static_cast<int>(eff.type);
            pr.bool_value = eff.bool_val;
            pr.text_value =
                slint::SharedString(formatParamValueText(eff).c_str());
            if (!ps.enum_values.empty()) {
              std::string hint;
              for (size_t ei = 0; ei < ps.enum_values.size(); ++ei) {
                if (ei > 0) hint += "|";
                hint += ps.enum_values[ei];
              }
              pr.enum_choices_hint = slint::SharedString(hint.c_str());
            }
            pr.is_shader_path = (ps.name == "shader_path");
            param_rows.push_back(pr);
          }
        }
        syncRgVectorModel(
            param_rows, [&ui]() { return ui.get_rg_selected_params(); },
            [&ui](const auto& m) { ui.set_rg_selected_params(m); });

        std::vector<RenderGraphCustomPortRow> cp_rows;
        cp_rows.reserve(sel->ports.size());
        for (size_t pi = 0; pi < sel->ports.size(); ++pi) {
          const auto& p = sel->ports[pi];
          RenderGraphCustomPortRow row{};
          row.port_index = static_cast<int>(pi);
          row.name = slint::SharedString(p.name.c_str());
          row.direction_text =
              slint::SharedString(renderGraphPortDirectionName(p.direction));
          row.shape_text =
              slint::SharedString(frameGraphResourceShapeName(p.shape));
          row.usage_text = slint::SharedString(frameGraphUsageName(p.usage));
          row.format_text = slint::SharedString(frameGraphFormatName(p.format));
          row.set_index = static_cast<int>(p.set);
          row.binding_index = static_cast<int>(p.binding);
          cp_rows.push_back(row);
        }
        syncRgVectorModel(
            cp_rows, [&ui]() { return ui.get_rg_selected_custom_ports(); },
            [&ui](const auto& m) { ui.set_rg_selected_custom_ports(m); });

        uint32_t pc_bytes = 0u;
        bool pc_overflow = false;
        const auto pc_layout = m_rg_controller->computePushConstantLayout(
            sel->id, &pc_bytes, &pc_overflow);
        ui.set_rg_push_const_bytes(static_cast<int>(pc_bytes));
        ui.set_rg_push_const_overflow(pc_overflow);
        std::vector<RenderGraphPushConstRow> pc_rows;
        pc_rows.reserve(sel->push_constants.size());
        for (size_t i = 0; i < sel->push_constants.size(); ++i) {
          const auto& pc = sel->push_constants[i];
          RenderGraphPushConstRow row{};
          row.pc_index = static_cast<int>(i);
          row.name = slint::SharedString(pc.name.c_str());
          row.type_text =
              slint::SharedString(renderGraphParamTypeName(pc.value.type));
          row.value_text =
              slint::SharedString(formatParamValueText(pc.value).c_str());
          if (i < pc_layout.size()) {
            row.offset_bytes = static_cast<int>(pc_layout[i].offset_bytes);
            row.size_bytes = static_cast<int>(pc_layout[i].size_bytes);
          }
          pc_rows.push_back(row);
        }
        syncRgVectorModel(
            pc_rows, [&ui]() { return ui.get_rg_selected_push_constants(); },
            [&ui](const auto& m) { ui.set_rg_selected_push_constants(m); });
      }
    }

    // 5. Live Inspector
    if (live_changed || edit_changed) {
      ui.set_rg_live_paused(m_rg_controller->isLiveInspectorPaused());
      const auto snap = m_rg_controller->liveSnapshot();
      ui.set_rg_live_has_snapshot(snap != nullptr);
      if (snap) {
        ui.set_rg_live_parallel_badge(slint::SharedString(
            snap->parallel_recording_enabled ? "Parallel: ON"
                                             : "Parallel: OFF"));
        ui.set_rg_live_async_badge(slint::SharedString(
            snap->dedicated_async_compute ? "AsyncCompute: Dedicated"
                                          : "AsyncCompute: Fallback"));
        char l1[160], l2[160], l3[160], l4[160];
        std::snprintf(l1, sizeof(l1), "F#%llu · %s · Live %u / Culled %u",
                      static_cast<unsigned long long>(snap->frame_number),
                      snap->using_custom_asset
                          ? (snap->active_asset_name + " #" +
                             std::to_string(snap->active_asset_generation))
                                .c_str()
                          : "Default",
                      snap->live_pass_count, snap->culled_pass_count);
        std::snprintf(l2, sizeof(l2),
                      "Sub G:%u C:%u · ParW:%u (%u pass) · CB:%u",
                      snap->graphics_submissions, snap->compute_submissions,
                      snap->parallel_waves_dispatched,
                      snap->parallel_passes_recorded,
                      snap->command_buffers_submitted);
        std::snprintf(
            l3, sizeof(l3),
            "Bar:%u · Alias:%u · QFOT:%u · Waits:%u · Hits:%llu/%llu",
            snap->total_barriers, snap->aliasing_barriers, snap->qfot_barriers,
            snap->cross_queue_waits,
            static_cast<unsigned long long>(snap->pool_stats.cache_hits),
            static_cast<unsigned long long>(snap->pool_stats.cache_hits +
                                            snap->pool_stats.cache_misses));
        const double savings_pct =
            snap->unaliased_transient_bytes > 0u
                ? (1.0 -
                   static_cast<double>(snap->aliased_transient_bytes) /
                       static_cast<double>(snap->unaliased_transient_bytes)) *
                      100.0
                : 0.0;
        if (snap->has_gpu_total) {
          std::snprintf(l4, sizeof(l4),
                        "VRAM %s/%s (-%.0f%%) · CPU %.2f · GPU %.2fms",
                        formatBytesHuman(snap->aliased_transient_bytes).c_str(),
                        formatBytesHuman(snap->unaliased_transient_bytes).c_str(),
                        std::max(0.0, savings_pct), snap->total_cpu_record_ms,
                        snap->total_gpu_ms);
        } else {
          std::snprintf(l4, sizeof(l4),
                        "VRAM %s/%s (-%.0f%%) · CPU %.2f · GPU —",
                        formatBytesHuman(snap->aliased_transient_bytes).c_str(),
                        formatBytesHuman(snap->unaliased_transient_bytes).c_str(),
                        std::max(0.0, savings_pct), snap->total_cpu_record_ms);
        }
        ui.set_rg_live_summary_line1(slint::SharedString(l1));
        ui.set_rg_live_summary_line2(slint::SharedString(l2));
        ui.set_rg_live_summary_line3(slint::SharedString(l3));
        ui.set_rg_live_summary_line4(slint::SharedString(l4));

        // Bidirectional highlight sets between live passes and live resources.
        std::unordered_set<uint32_t> selected_res_passes;
        const int sel_res_idx = m_rg_controller->selectedLiveResourceIndex();
        if (sel_res_idx >= 0) {
          const uint32_t ridx = static_cast<uint32_t>(sel_res_idx);
          for (const auto& pe : snap->passes) {
            bool touches = false;
            for (uint32_t r : pe.read_resources) {
              if (r == ridx) {
                touches = true;
                break;
              }
            }
            if (!touches) {
              for (uint32_t r : pe.written_resources) {
                if (r == ridx) {
                  touches = true;
                  break;
                }
              }
            }
            if (touches) {
              selected_res_passes.insert(pe.live_order);
            }
          }
        }
        std::unordered_set<uint32_t> selected_pass_resources;
        const int sel_pass_order = m_rg_controller->selectedLivePassOrder();
        if (sel_pass_order >= 0) {
          for (const auto& pe : snap->passes) {
            if (static_cast<int>(pe.live_order) == sel_pass_order) {
              for (uint32_t r : pe.read_resources) {
                selected_pass_resources.insert(r);
              }
              for (uint32_t r : pe.written_resources) {
                selected_pass_resources.insert(r);
              }
              break;
            }
          }
        }

        std::vector<RenderGraphLivePassRow> lp_rows;
        lp_rows.reserve(snap->passes.size());
        for (const auto& pe : snap->passes) {
          RenderGraphLivePassRow row{};
          row.live_order = static_cast<int>(pe.live_order);
          row.pass_name = slint::SharedString(pe.name.c_str());
          row.node_id = slint::SharedString(pe.node_id.c_str());
          row.queue_label = slint::SharedString(
              pe.effective_queue == FrameGraphQueueKind::AsyncCompute ? "AC"
                                                                      : "GFX");
          row.is_async_compute =
              (pe.effective_queue == FrameGraphQueueKind::AsyncCompute);
          row.submission_index = static_cast<int>(pe.submission_index);
          row.wave_index = static_cast<int>(pe.wave_index);
          row.parallel_text =
              slint::SharedString(pe.recorded_in_parallel ? "PAR" : "SER");
          char cbuf[32], gbuf[32];
          std::snprintf(cbuf, sizeof(cbuf), "%.2f", pe.cpu_record_ms);
          row.cpu_ms_text = slint::SharedString(cbuf);
          if (pe.has_gpu_time) {
            std::snprintf(gbuf, sizeof(gbuf), "%.2f", pe.gpu_ms);
            row.gpu_ms_text = slint::SharedString(gbuf);
          } else {
            row.gpu_ms_text = slint::SharedString("—");
          }
          row.selected = (sel_pass_order == static_cast<int>(pe.live_order));
          row.highlighted =
              row.selected || (selected_res_passes.count(pe.live_order) > 0);
          lp_rows.push_back(row);
        }
        syncRgVectorModel(
            lp_rows, [&ui]() { return ui.get_rg_live_passes(); },
            [&ui](const auto& m) { ui.set_rg_live_passes(m); });

        const float max_pass =
            static_cast<float>(std::max(1u, snap->live_pass_count));
        std::vector<RenderGraphLiveResourceRow> lr_rows;
        lr_rows.reserve(snap->resources.size());
        for (const auto& re : snap->resources) {
          RenderGraphLiveResourceRow row{};
          row.resource_index = static_cast<int>(re.resource_index);
          row.name = slint::SharedString(re.name.c_str());
          row.kind_text =
              slint::SharedString(frameGraphResourceKindName(re.kind));
          char sfbuf[96], ltbuf[48], psbuf[48];
          if (re.shape == FrameGraphResourceShape::Buffer) {
            std::snprintf(sfbuf, sizeof(sfbuf), "Buf %s",
                          formatBytesHuman(re.buffer_size).c_str());
          } else {
            std::snprintf(sfbuf, sizeof(sfbuf), "Tex %s %ux%u",
                          frameGraphFormatName(re.format), re.width, re.height);
          }
          row.shape_format_text = slint::SharedString(sfbuf);
          std::snprintf(ltbuf, sizeof(ltbuf), "P%u..P%u", re.first_pass,
                        re.last_pass);
          row.lifetime_text = slint::SharedString(ltbuf);
          if (re.pool_slot != k_invalid_pool_slot) {
            std::snprintf(psbuf, sizeof(psbuf), "Slot #%u (x%u)", re.pool_slot,
                          re.alias_group_size);
          } else {
            std::snprintf(psbuf, sizeof(psbuf), "External");
          }
          row.pool_slot_text = slint::SharedString(psbuf);
          row.vram_text =
              slint::SharedString(formatBytesHuman(re.estimated_bytes).c_str());
          row.lifetime_start_t = static_cast<float>(re.first_pass) / max_pass;
          row.lifetime_span_t =
              std::max(1.0f,
                       static_cast<float>(re.last_pass - re.first_pass + 1u)) /
              max_pass;
          row.selected = (sel_res_idx == static_cast<int>(re.resource_index));
          row.highlighted =
              (selected_pass_resources.count(re.resource_index) > 0);
          lr_rows.push_back(row);
        }
        syncRgVectorModel(
            lr_rows, [&ui]() { return ui.get_rg_live_resources(); },
            [&ui](const auto& m) { ui.set_rg_live_resources(m); });

        std::vector<RenderGraphLiveSyncRow> ls_rows;
        ls_rows.reserve(snap->submissions.size());
        for (const auto& se : snap->submissions) {
          RenderGraphLiveSyncRow row{};
          row.submission_index = static_cast<int>(se.submission_index);
          row.queue_label = slint::SharedString(
              se.queue == FrameGraphQueueKind::AsyncCompute ? "AC" : "GFX");
          char sigbuf[32], bbuf[96];
          std::snprintf(sigbuf, sizeof(sigbuf), "%llu",
                        static_cast<unsigned long long>(se.signal_value));
          row.signal_text = slint::SharedString(sigbuf);
          std::string waits;
          if (se.waits.empty()) {
            waits = "Waits: none";
          } else {
            waits = "Waits: ";
            for (size_t wi = 0; wi < se.waits.size(); ++wi) {
              if (wi > 0) waits += ", ";
              waits += std::string(
                           se.waits[wi].source_queue ==
                                   FrameGraphQueueKind::AsyncCompute
                               ? "AC"
                               : "GFX") +
                       "@" + std::to_string(se.waits[wi].timeline_value);
            }
          }
          row.waits_text = slint::SharedString(waits.c_str());
          std::snprintf(bbuf, sizeof(bbuf),
                        "Bar:%u | Alias:%u | QFOT R:%u A:%u",
                        se.intra_barrier_count, se.aliasing_barrier_count,
                        se.qfot_release_count, se.qfot_acquire_count);
          row.barriers_text = slint::SharedString(bbuf);
          ls_rows.push_back(row);
        }
        syncRgVectorModel(
            ls_rows, [&ui]() { return ui.get_rg_live_syncs(); },
            [&ui](const auto& m) { ui.set_rg_live_syncs(m); });
      }
    }

    // 6. Diagnostics
    if (edit_changed || hr_changed) {
      int err_count = 0;
      int warn_count = 0;
      std::vector<RenderGraphDiagRow> diag_rows;
      const auto& diags = m_rg_controller->mergedDiagnostics();
      diag_rows.reserve(diags.size());
      for (size_t i = 0; i < diags.size(); ++i) {
        const auto& md = diags[i];
        if (md.diag.severity == RenderGraphDiagSeverity::Error) ++err_count;
        if (md.diag.severity == RenderGraphDiagSeverity::Warning) ++warn_count;
        RenderGraphDiagRow row{};
        row.diag_index = static_cast<int>(i);
        row.severity = static_cast<int>(md.diag.severity);
        row.source_tag =
            slint::SharedString(md.from_runtime ? "Runtime" : "Edit");
        row.code_text =
            slint::SharedString(renderGraphDiagCodeName(md.diag.code));
        row.node_id = slint::SharedString(md.diag.node_id.c_str());
        row.message = slint::SharedString(md.diag.message.c_str());
        diag_rows.push_back(row);
      }
      ui.set_rg_diag_error_count(err_count);
      ui.set_rg_diag_warning_count(warn_count);
      syncRgVectorModel(
          diag_rows, [&ui]() { return ui.get_rg_diagnostics(); },
          [&ui](const auto& m) { ui.set_rg_diagnostics(m); });
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncRenderGraphPanel] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncRenderGraphPanel] unknown exception");
  }
}

}  // namespace Blunder
