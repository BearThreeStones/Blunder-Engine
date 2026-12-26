#include "runtime/function/editor/render_graph_editor_controller.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <queue>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace Blunder {
namespace {

constexpr float k_node_base_w = 210.0f;
constexpr float k_node_header_h = 28.0f;
constexpr float k_node_port_row_h = 18.0f;
constexpr float k_node_min_body_h = 44.0f;
constexpr float k_node_bottom_pad = 10.0f;
constexpr float k_port_top_offset = k_node_header_h + 14.0f;
constexpr uint32_t k_max_push_constant_bytes = 128u;
constexpr size_t k_invalid_save_baseline = static_cast<size_t>(-1);

struct EffectivePort {
  std::string name;
  RenderGraphPortDirection direction{RenderGraphPortDirection::Input};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphUsage usage{FrameGraphUsage::Sampled};
  FrameGraphFormat format{FrameGraphFormat::Undefined};
  bool required{true};
};

std::string toLowerAscii(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return out;
}

std::string pathToUtf8(const std::filesystem::path& path) {
  const std::u8string u8 = path.lexically_normal().generic_u8string();
  return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

void std430Metrics(RenderGraphParamType type, uint32_t& out_align,
                   uint32_t& out_size) {
  switch (type) {
    case RenderGraphParamType::Bool:
    case RenderGraphParamType::Int:
    case RenderGraphParamType::UInt:
    case RenderGraphParamType::Float:
      out_align = 4u;
      out_size = 4u;
      return;
    case RenderGraphParamType::Vec2:
      out_align = 8u;
      out_size = 8u;
      return;
    case RenderGraphParamType::Vec3:
      out_align = 16u;
      out_size = 12u;
      return;
    case RenderGraphParamType::Vec4:
      out_align = 16u;
      out_size = 16u;
      return;
    case RenderGraphParamType::String:
      out_align = 4u;
      out_size = 0u;
      return;
  }
  out_align = 4u;
  out_size = 4u;
}

uint32_t alignUp(uint32_t value, uint32_t alignment) {
  if (alignment <= 1u) {
    return value;
  }
  return (value + alignment - 1u) & ~(alignment - 1u);
}

std::vector<EffectivePort> collectEffectivePorts(
    const RenderGraphNodeEntry& node, const FrameGraphNodeDescriptor* desc) {
  std::vector<EffectivePort> ports;
  if (desc != nullptr && desc->allows_custom_ports) {
    ports.reserve(node.ports.size());
    for (const auto& p : node.ports) {
      EffectivePort ep{};
      ep.name = p.name;
      ep.direction = p.direction;
      ep.shape = p.shape;
      ep.usage = p.usage;
      ep.format = p.format;
      ep.required = p.required;
      ports.push_back(std::move(ep));
    }
    return ports;
  }
  if (desc != nullptr) {
    ports.reserve(desc->ports.size());
    for (const auto& p : desc->ports) {
      EffectivePort ep{};
      ep.name = p.name;
      ep.direction = p.direction;
      ep.shape = p.shape;
      ep.usage = p.usage;
      ep.format =
          p.allowed_formats.empty() ? FrameGraphFormat::Undefined
                                    : (p.allowed_formats.size() == 1u
                                           ? p.allowed_formats[0]
                                           : FrameGraphFormat::Undefined);
      ep.required = p.required;
      ports.push_back(std::move(ep));
    }
    return ports;
  }
  ports.reserve(node.ports.size());
  for (const auto& p : node.ports) {
    EffectivePort ep{};
    ep.name = p.name;
    ep.direction = p.direction;
    ep.shape = p.shape;
    ep.usage = p.usage;
    ep.format = p.format;
    ep.required = p.required;
    ports.push_back(std::move(ep));
  }
  return ports;
}

const EffectivePort* findEffectivePort(const std::vector<EffectivePort>& ports,
                                       std::string_view name,
                                       RenderGraphPortDirection dir) {
  for (const auto& p : ports) {
    if (p.name == name && p.direction == dir) {
      return &p;
    }
  }
  return nullptr;
}

float computeNodeLogicalHeight(const std::vector<EffectivePort>& eff_ports) {
  size_t in_count = 0;
  size_t out_count = 0;
  for (const auto& p : eff_ports) {
    if (p.direction == RenderGraphPortDirection::Input) {
      ++in_count;
    } else {
      ++out_count;
    }
  }
  const size_t max_rows = std::max(in_count, out_count);
  return std::max(
      k_node_header_h + k_node_min_body_h,
      k_port_top_offset + static_cast<float>(max_rows) * k_node_port_row_h +
          k_node_bottom_pad);
}

FrameGraphQueueKind effectiveNodeQueue(const RenderGraphNodeEntry& node,
                                       const FrameGraphNodeDescriptor* desc) {
  if (node.has_explicit_queue) {
    return node.queue;
  }
  return desc != nullptr ? desc->default_queue : node.queue;
}

FrameGraphFormat resolveBoundPortFormat(const RenderGraphAsset& asset,
                                        std::string_view node_id,
                                        std::string_view port_name,
                                        bool is_output,
                                        const EffectivePort& port) {
  if (port.format != FrameGraphFormat::Undefined) {
    return port.format;
  }
  for (const auto& e : asset.edges) {
    const std::string& res_id =
        !e.resource.empty() ? e.resource
                            : (is_output ? e.to_resource : e.from_resource);
    if (res_id.empty()) {
      continue;
    }
    const bool match =
        is_output ? (e.from_node == node_id && e.from_port == port_name)
                  : (e.to_node == node_id && e.to_port == port_name);
    if (!match) {
      continue;
    }
    if (const auto* r = asset.findResource(res_id)) {
      if (r->format != FrameGraphFormat::Undefined) {
        return r->format;
      }
    }
  }
  return FrameGraphFormat::Undefined;
}

bool isFormatAllowedByDescriptor(const FrameGraphNodeDescriptor* desc,
                                 std::string_view port_name,
                                 RenderGraphPortDirection dir,
                                 FrameGraphFormat fmt) {
  if (desc == nullptr || desc->allows_custom_ports ||
      fmt == FrameGraphFormat::Undefined) {
    return true;
  }
  for (const auto& p : desc->ports) {
    if (p.name == port_name && p.direction == dir) {
      if (p.allowed_formats.empty()) {
        return true;
      }
      return std::find(p.allowed_formats.begin(), p.allowed_formats.end(),
                       fmt) != p.allowed_formats.end();
    }
  }
  return true;
}

std::string findExistingPortResource(const RenderGraphAsset& asset,
                                     const FrameGraphNodeRegistry& registry,
                                     std::string_view node_id,
                                     std::string_view port_name) {
  for (const auto& e : asset.edges) {
    if (e.from_node == node_id && e.from_port == port_name) {
      if (!e.resource.empty()) {
        return e.resource;
      }
      if (!e.to_resource.empty()) {
        return e.to_resource;
      }
    }
  }
  if (const RenderGraphNodeEntry* node = asset.findNode(node_id)) {
    if (const FrameGraphNodeDescriptor* desc = registry.find(node->type)) {
      for (const auto& p : desc->ports) {
        if (p.direction == RenderGraphPortDirection::Output &&
            p.name == port_name && !p.in_place_source_port.empty()) {
          for (const auto& e : asset.edges) {
            if (e.to_node == node_id &&
                e.to_port == p.in_place_source_port) {
              if (!e.resource.empty()) {
                return e.resource;
              }
              if (!e.from_resource.empty()) {
                return e.from_resource;
              }
            }
          }
          break;
        }
      }
    }
  }
  return {};
}

bool formatSvgBezier(float x0, float y0, float x1, float y1, float& out_bx,
                     float& out_by, float& out_bw, float& out_bh,
                     std::string& out_cmd) {
  const float dx = std::max(40.0f, std::fabs(x1 - x0) * 0.45f);
  const float cx0 = x0 + dx;
  const float cy0 = y0;
  const float cx1 = x1 - dx;
  const float cy1 = y1;

  const float min_x = std::min({x0, x1, cx0, cx1}) - 8.0f;
  const float max_x = std::max({x0, x1, cx0, cx1}) + 8.0f;
  const float min_y = std::min({y0, y1, cy0, cy1}) - 8.0f;
  const float max_y = std::max({y0, y1, cy0, cy1}) + 8.0f;

  out_bx = min_x;
  out_by = min_y;
  out_bw = std::max(12.0f, max_x - min_x);
  out_bh = std::max(12.0f, max_y - min_y);

  char buf[160];
  std::snprintf(buf, sizeof(buf),
                "M %.1f %.1f C %.1f %.1f %.1f %.1f %.1f %.1f", x0 - min_x,
                y0 - min_y, cx0 - min_x, cy0 - min_y, cx1 - min_x,
                cy1 - min_y, x1 - min_x, y1 - min_y);
  out_cmd = buf;
  return true;
}

bool isCustomPassType(std::string_view type_id) {
  return type_id == "CustomComputePass" || type_id == "CustomFullscreenPass";
}

}  // namespace

RenderGraphEditorController::RenderGraphEditorController(
    FrameGraphNodeRegistry registry)
    : m_registry(std::move(registry)) {
  MainRenderGraphConfig default_cfg{};
  default_cfg.width = 1280u;
  default_cfg.height = 720u;
  default_cfg.use_deferred = true;
  newFromDefault(default_cfg);
}

void RenderGraphEditorController::newFromDefault(
    const MainRenderGraphConfig& config) {
  m_asset = buildDefaultMainRenderGraphAsset(config);
  m_file_path.clear();
  m_history.clear();
  m_undo_cursor = 0;
  m_save_baseline = 0;
  m_selected_node_id.clear();
  m_selected_edge_index = -1;
  m_selected_live_pass_order = -1;
  m_selected_live_resource_index = -1;
  m_dragging_node = false;
  cancelPortWire();
  revalidate();
  m_pending_initial_fit = true;
  fitCanvasToGraph();
  ++m_revision;
}

bool RenderGraphEditorController::openFromFile(
    const std::filesystem::path& path, std::string* out_error) {
  std::ifstream ifs(path, std::ios::binary);
  if (!ifs.is_open()) {
    if (out_error != nullptr) {
      *out_error = "Failed to open file: " + pathToUtf8(path);
    }
    return false;
  }
  std::ostringstream oss;
  oss << ifs.rdbuf();
  if (!ifs.good() && !ifs.eof()) {
    if (out_error != nullptr) {
      *out_error = "Failed reading file: " + pathToUtf8(path);
    }
    return false;
  }
  const std::string text = oss.str();
  if (!openFromText(text, path)) {
    if (out_error != nullptr) {
      *out_error = m_edit_diagnostics.empty() ? "Failed to parse render graph"
                                              : m_edit_diagnostics[0].message;
    }
    return false;
  }
  return true;
}

bool RenderGraphEditorController::openFromText(
    std::string_view text,
    const std::filesystem::path& virtual_or_disk_path) {
  RenderGraphAsset parsed{};
  std::vector<RenderGraphDiagnostic> diags;
  if (!parseRenderGraphAsset(text, parsed, diags)) {
    m_edit_diagnostics = std::move(diags);
    rebuildMergedDiagnostics();
    ++m_revision;
    return false;
  }
  m_asset = std::move(parsed);
  m_file_path = virtual_or_disk_path;
  m_history.clear();
  m_undo_cursor = 0;
  m_save_baseline = 0;
  m_selected_node_id.clear();
  m_selected_edge_index = -1;
  m_selected_live_pass_order = -1;
  m_selected_live_resource_index = -1;
  m_dragging_node = false;
  cancelPortWire();
  revalidate();
  m_pending_initial_fit = true;
  fitCanvasToGraph();
  ++m_revision;
  return true;
}

bool RenderGraphEditorController::save(std::string* out_error) {
  if (m_file_path.empty()) {
    if (out_error != nullptr) {
      *out_error = "No file path assigned; use Save As.";
    }
    return false;
  }
  return saveAs(m_file_path, out_error);
}

bool RenderGraphEditorController::saveAs(const std::filesystem::path& path,
                                         std::string* out_error) {
  if (path.empty()) {
    if (out_error != nullptr) {
      *out_error = "Save path is empty.";
    }
    return false;
  }
  std::error_code ec;
  if (!path.parent_path().empty()) {
    std::filesystem::create_directories(path.parent_path(), ec);
  }
  const std::string ext = toLowerAscii(pathToUtf8(path.extension()));
  const std::string content =
      (ext == ".json") ? serializeCurrentJson() : serializeCurrentYaml();
  std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
  if (!ofs.is_open()) {
    if (out_error != nullptr) {
      *out_error = "Failed to open file for writing: " + pathToUtf8(path);
    }
    return false;
  }
  ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
  ofs.flush();
  if (!ofs.good()) {
    if (out_error != nullptr) {
      *out_error = "Failed writing file: " + pathToUtf8(path);
    }
    return false;
  }
  m_file_path = path;
  m_save_baseline = m_undo_cursor;
  ++m_revision;
  return true;
}

std::string RenderGraphEditorController::serializeCurrentYaml() const {
  return serializeRenderGraphYaml(m_asset);
}

std::string RenderGraphEditorController::serializeCurrentJson() const {
  return serializeRenderGraphJson(m_asset);
}

void RenderGraphEditorController::commitAssetMutation(std::string label,
                                                      RenderGraphAsset before) {
  if (m_undo_cursor < m_history.size()) {
    m_history.erase(
        m_history.begin() + static_cast<std::ptrdiff_t>(m_undo_cursor),
        m_history.end());
    if (m_save_baseline != k_invalid_save_baseline &&
        m_save_baseline > m_undo_cursor) {
      m_save_baseline = k_invalid_save_baseline;
    }
  }
  HistoryEntry entry{};
  entry.label = std::move(label);
  entry.before = std::move(before);
  entry.after = m_asset;
  m_history.push_back(std::move(entry));
  if (m_history.size() > k_max_undo_depth) {
    m_history.erase(m_history.begin());
    if (m_save_baseline != k_invalid_save_baseline) {
      if (m_save_baseline == 0) {
        m_save_baseline = k_invalid_save_baseline;
      } else {
        --m_save_baseline;
      }
    }
  } else {
    ++m_undo_cursor;
  }
  revalidate();
  ++m_revision;
}

void RenderGraphEditorController::finalizeHistoryStep() {
  m_dragging_node = false;
  m_drag_node_id.clear();
  if (!m_selected_node_id.empty() &&
      m_asset.findNode(m_selected_node_id) == nullptr) {
    m_selected_node_id.clear();
  }
  if (m_selected_edge_index >= static_cast<int>(m_asset.edges.size())) {
    m_selected_edge_index = -1;
  }
  cancelPortWire();
  revalidate();
  syncLiveSelectionFromNode();
  ++m_revision;
  ++m_live_revision;
}

bool RenderGraphEditorController::undo() {
  if (!canUndo()) {
    return false;
  }
  --m_undo_cursor;
  m_asset = m_history[m_undo_cursor].before;
  finalizeHistoryStep();
  return true;
}

bool RenderGraphEditorController::redo() {
  if (!canRedo()) {
    return false;
  }
  m_asset = m_history[m_undo_cursor].after;
  ++m_undo_cursor;
  finalizeHistoryStep();
  return true;
}

std::string RenderGraphEditorController::generateUniqueNodeId(
    std::string_view type_id) const {
  std::string base(type_id);
  std::replace(base.begin(), base.end(), '.', '_');
  if (base.empty()) {
    base = "node";
  }
  for (uint32_t i = 1;; ++i) {
    const std::string candidate = base + "_" + std::to_string(i);
    if (m_asset.findNode(candidate) == nullptr) {
      return candidate;
    }
  }
}

std::string RenderGraphEditorController::generateUniqueTransientId(
    std::string_view base_name) const {
  std::string base = "res." + std::string(base_name);
  std::replace(base.begin(), base.end(), ' ', '_');
  if (m_asset.findResource(base) == nullptr) {
    return base;
  }
  for (uint32_t i = 1;; ++i) {
    const std::string candidate = base + "_" + std::to_string(i);
    if (m_asset.findResource(candidate) == nullptr) {
      return candidate;
    }
  }
}

std::string RenderGraphEditorController::addNode(std::string_view type_id,
                                                 float graph_x, float graph_y) {
  const FrameGraphNodeDescriptor* desc = m_registry.find(type_id);
  if (desc == nullptr) {
    return {};
  }
  RenderGraphAsset before = m_asset;
  RenderGraphNodeEntry node{};
  node.id = generateUniqueNodeId(type_id);
  node.type = desc->type_id;
  node.label = desc->display_name;
  node.enabled = true;
  node.queue = desc->default_queue;
  node.sink = desc->default_sink;
  node.allow_parallel_record = desc->default_allow_parallel_record;
  node.editor_pos[0] = graph_x;
  node.editor_pos[1] = graph_y;

  for (const auto& ps : desc->parameters) {
    node.parameters.emplace_back(ps.name, ps.default_value);
  }

  if (desc->type_id == "CustomComputePass") {
    RenderGraphPortDecl in_port{};
    in_port.name = "input_0";
    in_port.direction = RenderGraphPortDirection::Input;
    in_port.shape = FrameGraphResourceShape::Texture;
    in_port.usage = FrameGraphUsage::Sampled;
    in_port.format = FrameGraphFormat::Undefined;
    in_port.set = 0u;
    in_port.binding = 0u;
    in_port.required = true;
    node.ports.push_back(std::move(in_port));

    RenderGraphPortDecl out_port{};
    out_port.name = "output_0";
    out_port.direction = RenderGraphPortDirection::Output;
    out_port.shape = FrameGraphResourceShape::Texture;
    out_port.usage = FrameGraphUsage::Storage;
    out_port.format = FrameGraphFormat::R8G8B8A8_UNORM;
    out_port.set = 0u;
    out_port.binding = 1u;
    out_port.required = true;
    node.ports.push_back(std::move(out_port));
  } else if (desc->type_id == "CustomFullscreenPass") {
    RenderGraphPortDecl in_port{};
    in_port.name = "input_0";
    in_port.direction = RenderGraphPortDirection::Input;
    in_port.shape = FrameGraphResourceShape::Texture;
    in_port.usage = FrameGraphUsage::Sampled;
    in_port.format = FrameGraphFormat::Undefined;
    in_port.set = 0u;
    in_port.binding = 0u;
    in_port.required = true;
    node.ports.push_back(std::move(in_port));

    RenderGraphPortDecl out_port{};
    out_port.name = "color_out";
    out_port.direction = RenderGraphPortDirection::Output;
    out_port.shape = FrameGraphResourceShape::Texture;
    out_port.usage = FrameGraphUsage::ColorAttachment;
    out_port.format = FrameGraphFormat::R8G8B8A8_UNORM;
    out_port.set = 0u;
    out_port.binding = 0u;
    out_port.required = true;
    node.ports.push_back(std::move(out_port));
  }

  const std::string created_id = node.id;
  m_asset.nodes.push_back(std::move(node));
  m_selected_node_id = created_id;
  m_selected_edge_index = -1;
  commitAssetMutation("Add " + created_id, std::move(before));
  syncLiveSelectionFromNode();
  return created_id;
}

std::string RenderGraphEditorController::addNodeAtCanvasCenter(
    std::string_view type_id) {
  const float zoom = std::max(k_min_zoom, m_view.zoom);
  const float gx =
      ((m_view.viewport_width * 0.5f) - m_view.pan_x) / zoom - k_node_base_w * 0.5f;
  const float gy =
      ((m_view.viewport_height * 0.5f) - m_view.pan_y) / zoom - 44.0f;
  return addNode(type_id, gx, gy);
}

bool RenderGraphEditorController::deleteNode(std::string_view node_id) {
  auto it = std::find_if(
      m_asset.nodes.begin(), m_asset.nodes.end(),
      [node_id](const RenderGraphNodeEntry& n) { return n.id == node_id; });
  if (it == m_asset.nodes.end()) {
    return false;
  }
  RenderGraphAsset before = m_asset;
  m_asset.nodes.erase(it);
  m_asset.edges.erase(
      std::remove_if(m_asset.edges.begin(), m_asset.edges.end(),
                     [node_id](const RenderGraphEdgeEntry& e) {
                       return e.from_node == node_id || e.to_node == node_id;
                     }),
      m_asset.edges.end());
  if (m_selected_node_id == node_id) {
    m_selected_node_id.clear();
  }
  if (m_wire_source.node_id == node_id) {
    cancelPortWire();
  }
  m_selected_edge_index = -1;
  commitAssetMutation("Delete " + std::string(node_id), std::move(before));
  return true;
}

bool RenderGraphEditorController::setNodeLabel(std::string_view node_id,
                                               std::string label) {
  for (auto& n : m_asset.nodes) {
    if (n.id == node_id) {
      if (n.label == label) {
        return false;
      }
      RenderGraphAsset before = m_asset;
      n.label = std::move(label);
      commitAssetMutation("Rename " + std::string(node_id), std::move(before));
      return true;
    }
  }
  return false;
}

bool RenderGraphEditorController::setNodeEnabled(std::string_view node_id,
                                                 bool enabled) {
  for (auto& n : m_asset.nodes) {
    if (n.id == node_id) {
      if (n.enabled == enabled) {
        return false;
      }
      RenderGraphAsset before = m_asset;
      n.enabled = enabled;
      commitAssetMutation("Toggle Enabled " + std::string(node_id),
                          std::move(before));
      return true;
    }
  }
  return false;
}

bool RenderGraphEditorController::setNodeQueue(std::string_view node_id,
                                               FrameGraphQueueKind queue) {
  for (auto& n : m_asset.nodes) {
    if (n.id == node_id) {
      if (n.has_explicit_queue && n.queue == queue) {
        return false;
      }
      RenderGraphAsset before = m_asset;
      n.queue = queue;
      n.has_explicit_queue = true;
      commitAssetMutation("Set Queue " + std::string(node_id),
                          std::move(before));
      return true;
    }
  }
  return false;
}

bool RenderGraphEditorController::setNodeSink(std::string_view node_id,
                                              bool sink) {
  for (auto& n : m_asset.nodes) {
    if (n.id == node_id) {
      if (n.has_explicit_sink && n.sink == sink) {
        return false;
      }
      RenderGraphAsset before = m_asset;
      n.sink = sink;
      n.has_explicit_sink = true;
      commitAssetMutation("Toggle Sink " + std::string(node_id),
                          std::move(before));
      return true;
    }
  }
  return false;
}

bool RenderGraphEditorController::setNodeAllowParallel(std::string_view node_id,
                                                       bool allow_parallel) {
  for (auto& n : m_asset.nodes) {
    if (n.id == node_id) {
      if (isCustomPassType(n.type)) {
        return false;
      }
      if (n.has_allow_parallel_override &&
          n.allow_parallel_record == allow_parallel) {
        return false;
      }
      RenderGraphAsset before = m_asset;
      n.allow_parallel_record = allow_parallel;
      n.has_allow_parallel_override = true;
      commitAssetMutation("Toggle Parallel " + std::string(node_id),
                          std::move(before));
      return true;
    }
  }
  return false;
}

void RenderGraphEditorController::beginNodeDrag(std::string_view node_id) {
  const RenderGraphNodeEntry* n = m_asset.findNode(node_id);
  if (n == nullptr) {
    return;
  }
  m_dragging_node = true;
  m_drag_node_id = std::string(node_id);
  m_drag_before_asset = m_asset;
  m_drag_start_pos[0] = n->editor_pos[0];
  m_drag_start_pos[1] = n->editor_pos[1];
  selectNode(node_id);
}

bool RenderGraphEditorController::updateNodeDragDelta(std::string_view node_id,
                                                      float screen_dx,
                                                      float screen_dy) {
  if (!m_dragging_node || m_drag_node_id != node_id) {
    return false;
  }
  const float zoom = std::max(k_min_zoom, m_view.zoom);
  for (auto& n : m_asset.nodes) {
    if (n.id == node_id) {
      n.editor_pos[0] = m_drag_start_pos[0] + screen_dx / zoom;
      n.editor_pos[1] = m_drag_start_pos[1] + screen_dy / zoom;
      ++m_revision;
      return true;
    }
  }
  return false;
}

bool RenderGraphEditorController::setNodeEditorPos(std::string_view node_id,
                                                   float graph_x, float graph_y,
                                                   bool record_undo) {
  for (auto& n : m_asset.nodes) {
    if (n.id == node_id) {
      if (std::fabs(n.editor_pos[0] - graph_x) < 0.01f &&
          std::fabs(n.editor_pos[1] - graph_y) < 0.01f) {
        return false;
      }
      if (record_undo) {
        RenderGraphAsset before = m_asset;
        n.editor_pos[0] = graph_x;
        n.editor_pos[1] = graph_y;
        commitAssetMutation("Move " + std::string(node_id), std::move(before));
      } else {
        n.editor_pos[0] = graph_x;
        n.editor_pos[1] = graph_y;
        ++m_revision;
      }
      return true;
    }
  }
  return false;
}

void RenderGraphEditorController::endNodeDrag(std::string_view node_id) {
  if (!m_dragging_node || m_drag_node_id != node_id) {
    return;
  }
  m_dragging_node = false;
  const RenderGraphNodeEntry* n = m_asset.findNode(node_id);
  if (n == nullptr) {
    m_drag_node_id.clear();
    return;
  }
  const float moved =
      std::fabs(n->editor_pos[0] - m_drag_start_pos[0]) +
      std::fabs(n->editor_pos[1] - m_drag_start_pos[1]);
  if (moved > 0.01f) {
    commitAssetMutation("Move " + std::string(node_id),
                        std::move(m_drag_before_asset));
  }
  m_drag_node_id.clear();
}

bool RenderGraphEditorController::setNodeParameter(
    std::string_view node_id, std::string_view param_name,
    const RenderGraphParamValue& value) {
  for (auto& n : m_asset.nodes) {
    if (n.id != node_id) {
      continue;
    }
    RenderGraphAsset before = m_asset;
    bool updated = false;
    for (auto& kv : n.parameters) {
      if (kv.first == param_name) {
        if (kv.second == value) {
          return false;
        }
        kv.second = value;
        updated = true;
        break;
      }
    }
    if (!updated) {
      n.parameters.emplace_back(std::string(param_name), value);
    }
    commitAssetMutation("Edit Param " + std::string(param_name),
                        std::move(before));
    return true;
  }
  return false;
}

bool RenderGraphEditorController::setCustomShaderPath(
    std::string_view node_id, std::string shader_path) {
  return setNodeParameter(node_id, "shader_path",
                          RenderGraphParamValue::makeString(std::move(shader_path)));
}

bool RenderGraphEditorController::addCustomPort(std::string_view node_id,
                                                RenderGraphPortDecl port) {
  for (auto& n : m_asset.nodes) {
    if (n.id != node_id) {
      continue;
    }
    const FrameGraphNodeDescriptor* desc = m_registry.find(n.type);
    if (desc != nullptr && !desc->allows_custom_ports) {
      return false;
    }
    RenderGraphAsset before = m_asset;
    n.ports.push_back(std::move(port));
    commitAssetMutation("Add Port " + std::string(node_id), std::move(before));
    return true;
  }
  return false;
}

bool RenderGraphEditorController::updateCustomPort(
    std::string_view node_id, size_t port_index,
    const RenderGraphPortDecl& port) {
  for (auto& n : m_asset.nodes) {
    if (n.id != node_id || port_index >= n.ports.size()) {
      continue;
    }
    const FrameGraphNodeDescriptor* desc = m_registry.find(n.type);
    if (desc != nullptr && !desc->allows_custom_ports) {
      return false;
    }
    if (n.ports[port_index] == port) {
      return false;
    }
    RenderGraphAsset before = m_asset;
    const std::string old_name = n.ports[port_index].name;
    n.ports[port_index] = port;
    if (old_name != port.name) {
      for (auto& e : m_asset.edges) {
        if (e.from_node == node_id && e.from_port == old_name) {
          e.from_port = port.name;
        }
        if (e.to_node == node_id && e.to_port == old_name) {
          e.to_port = port.name;
        }
      }
    }
    commitAssetMutation("Update Port " + std::string(node_id),
                        std::move(before));
    return true;
  }
  return false;
}

bool RenderGraphEditorController::removeCustomPort(std::string_view node_id,
                                                   size_t port_index) {
  for (auto& n : m_asset.nodes) {
    if (n.id != node_id || port_index >= n.ports.size()) {
      continue;
    }
    const FrameGraphNodeDescriptor* desc = m_registry.find(n.type);
    if (desc != nullptr && !desc->allows_custom_ports) {
      return false;
    }
    RenderGraphAsset before = m_asset;
    const std::string removed_name = n.ports[port_index].name;
    const RenderGraphPortDirection removed_dir = n.ports[port_index].direction;
    n.ports.erase(n.ports.begin() + static_cast<std::ptrdiff_t>(port_index));
    m_asset.edges.erase(
        std::remove_if(m_asset.edges.begin(), m_asset.edges.end(),
                       [&](const RenderGraphEdgeEntry& e) {
                         if (removed_dir == RenderGraphPortDirection::Output) {
                           return e.from_node == node_id &&
                                  e.from_port == removed_name;
                         }
                         return e.to_node == node_id &&
                                e.to_port == removed_name;
                       }),
        m_asset.edges.end());
    commitAssetMutation("Remove Port " + removed_name, std::move(before));
    return true;
  }
  return false;
}

bool RenderGraphEditorController::addPushConstant(
    std::string_view node_id, RenderGraphPushConstantEntry entry) {
  for (auto& n : m_asset.nodes) {
    if (n.id != node_id) {
      continue;
    }
    RenderGraphAsset before = m_asset;
    n.push_constants.push_back(std::move(entry));
    commitAssetMutation("Add PushConst " + std::string(node_id),
                        std::move(before));
    return true;
  }
  return false;
}

bool RenderGraphEditorController::updatePushConstant(
    std::string_view node_id, size_t index,
    const RenderGraphPushConstantEntry& entry) {
  for (auto& n : m_asset.nodes) {
    if (n.id != node_id || index >= n.push_constants.size()) {
      continue;
    }
    if (n.push_constants[index] == entry) {
      return false;
    }
    RenderGraphAsset before = m_asset;
    n.push_constants[index] = entry;
    commitAssetMutation("Update PushConst " + entry.name, std::move(before));
    return true;
  }
  return false;
}

bool RenderGraphEditorController::removePushConstant(std::string_view node_id,
                                                     size_t index) {
  for (auto& n : m_asset.nodes) {
    if (n.id != node_id || index >= n.push_constants.size()) {
      continue;
    }
    RenderGraphAsset before = m_asset;
    n.push_constants.erase(n.push_constants.begin() +
                           static_cast<std::ptrdiff_t>(index));
    commitAssetMutation("Remove PushConst " + std::string(node_id),
                        std::move(before));
    return true;
  }
  return false;
}

std::vector<RenderGraphPushConstantLayoutItem>
RenderGraphEditorController::computePushConstantLayout(
    std::string_view node_id, uint32_t* out_total_bytes,
    bool* out_overflow) const {
  std::vector<RenderGraphPushConstantLayoutItem> items;
  uint32_t cursor = 0u;
  const RenderGraphNodeEntry* node = m_asset.findNode(node_id);
  if (node == nullptr) {
    if (out_total_bytes != nullptr) *out_total_bytes = 0u;
    if (out_overflow != nullptr) *out_overflow = false;
    return items;
  }
  items.reserve(node->push_constants.size());
  for (const auto& pc : node->push_constants) {
    uint32_t align = 4u;
    uint32_t sz = 4u;
    std430Metrics(pc.value.type, align, sz);
    cursor = alignUp(cursor, align);
    RenderGraphPushConstantLayoutItem item{};
    item.name = pc.name;
    item.type = pc.value.type;
    item.offset_bytes = cursor;
    item.size_bytes = sz;
    item.alignment_bytes = align;
    items.push_back(std::move(item));
    cursor += sz;
  }
  const uint32_t total = alignUp(cursor, 4u);
  if (out_total_bytes != nullptr) *out_total_bytes = total;
  if (out_overflow != nullptr) *out_overflow = (total > k_max_push_constant_bytes);
  return items;
}

bool RenderGraphEditorController::wouldIntroduceCycle(
    std::string_view from_node, std::string_view to_node) const {
  if (from_node == to_node) {
    return true;
  }
  // Match RenderGraphCompiler / asset validation: exclude disabled nodes from
  // cycle detection.
  std::unordered_set<std::string> enabled_nodes;
  enabled_nodes.reserve(m_asset.nodes.size());
  for (const auto& n : m_asset.nodes) {
    if (n.enabled) {
      enabled_nodes.insert(n.id);
    }
  }
  if (!enabled_nodes.count(std::string(from_node)) ||
      !enabled_nodes.count(std::string(to_node))) {
    return false;
  }
  // Build enabled adjacency map from both direct node->node edges and
  // resource-mediated writer->reader edges.
  std::unordered_map<std::string, std::vector<std::string>> adj;
  std::unordered_map<std::string, std::vector<std::string>> writers;
  std::unordered_map<std::string, std::vector<std::string>> readers;

  for (const auto& e : m_asset.edges) {
    if (!e.from_node.empty() && !e.to_node.empty()) {
      if (enabled_nodes.count(e.from_node) &&
          enabled_nodes.count(e.to_node)) {
        adj[e.from_node].push_back(e.to_node);
      }
      continue;
    }
    if (!e.from_node.empty() && !e.to_resource.empty()) {
      if (enabled_nodes.count(e.from_node)) {
        writers[e.to_resource].push_back(e.from_node);
      }
    } else if (!e.from_resource.empty() && !e.to_node.empty()) {
      if (enabled_nodes.count(e.to_node)) {
        readers[e.from_resource].push_back(e.to_node);
      }
    }
  }
  for (const auto& [res_id, ws] : writers) {
    auto rit = readers.find(res_id);
    if (rit == readers.end()) continue;
    for (const auto& w : ws) {
      for (const auto& r : rit->second) {
        if (w != r) {
          adj[w].push_back(r);
        }
      }
    }
  }

  std::queue<std::string> q;
  std::unordered_set<std::string> visited;
  q.push(std::string(to_node));
  visited.insert(std::string(to_node));
  while (!q.empty()) {
    const std::string cur = q.front();
    q.pop();
    if (cur == from_node) {
      return true;
    }
    auto it = adj.find(cur);
    if (it == adj.end()) continue;
    for (const auto& nxt : it->second) {
      if (visited.insert(nxt).second) {
        q.push(nxt);
      }
    }
  }
  return false;
}

RenderGraphPortCompatResult RenderGraphEditorController::canConnectPorts(
    const RenderGraphPortRef& a, const RenderGraphPortRef& b) const {
  if (!a.valid() || !b.valid()) {
    return {false, "Invalid port reference"};
  }
  if (a.node_id == b.node_id) {
    return {false, "Cannot connect a node to itself"};
  }
  if (a.is_output == b.is_output) {
    return {false, a.is_output ? "Cannot connect Output to Output"
                               : "Cannot connect Input to Input"};
  }
  const RenderGraphPortRef& src_ref = a.is_output ? a : b;
  const RenderGraphPortRef& dst_ref = a.is_output ? b : a;

  const RenderGraphNodeEntry* src_node = m_asset.findNode(src_ref.node_id);
  const RenderGraphNodeEntry* dst_node = m_asset.findNode(dst_ref.node_id);
  if (src_node == nullptr || dst_node == nullptr) {
    return {false, "Referenced node does not exist"};
  }
  const FrameGraphNodeDescriptor* src_desc = m_registry.find(src_node->type);
  const FrameGraphNodeDescriptor* dst_desc = m_registry.find(dst_node->type);

  const auto src_ports = collectEffectivePorts(*src_node, src_desc);
  const auto dst_ports = collectEffectivePorts(*dst_node, dst_desc);
  const EffectivePort* src_port = findEffectivePort(
      src_ports, src_ref.port_name, RenderGraphPortDirection::Output);
  const EffectivePort* dst_port = findEffectivePort(
      dst_ports, dst_ref.port_name, RenderGraphPortDirection::Input);
  if (src_port == nullptr || dst_port == nullptr) {
    return {false, "Port not found on node"};
  }

  if (src_port->shape != dst_port->shape) {
    return {false, "Resource shape mismatch (Texture vs Buffer)"};
  }
  if (!isRenderGraphUsageCompatibleWithShape(src_port->shape, src_port->usage) ||
      !isRenderGraphUsageCompatibleWithShape(dst_port->shape, dst_port->usage)) {
    return {false, "Port usage incompatible with resource shape"};
  }

  const FrameGraphQueueKind src_q = effectiveNodeQueue(*src_node, src_desc);
  const FrameGraphQueueKind dst_q = effectiveNodeQueue(*dst_node, dst_desc);
  if (src_q == FrameGraphQueueKind::AsyncCompute &&
      !isRenderGraphUsageComputeLegal(src_port->usage)) {
    return {false, "Output usage illegal on AsyncCompute queue"};
  }
  if (dst_q == FrameGraphQueueKind::AsyncCompute &&
      !isRenderGraphUsageComputeLegal(dst_port->usage)) {
    return {false, "Input usage illegal on AsyncCompute queue"};
  }

  const FrameGraphFormat src_fmt = resolveBoundPortFormat(
      m_asset, src_ref.node_id, src_ref.port_name, true, *src_port);
  const FrameGraphFormat dst_fmt = resolveBoundPortFormat(
      m_asset, dst_ref.node_id, dst_ref.port_name, false, *dst_port);
  if (src_fmt != FrameGraphFormat::Undefined &&
      dst_fmt != FrameGraphFormat::Undefined && src_fmt != dst_fmt) {
    return {false, std::string("Format mismatch (") +
                       frameGraphFormatName(src_fmt) + " vs " +
                       frameGraphFormatName(dst_fmt) + ")"};
  }
  if (src_fmt != FrameGraphFormat::Undefined &&
      !isFormatAllowedByDescriptor(dst_desc, dst_port->name,
                                   RenderGraphPortDirection::Input, src_fmt)) {
    return {false, std::string("Format ") + frameGraphFormatName(src_fmt) +
                       " not allowed on input port"};
  }
  if (dst_fmt != FrameGraphFormat::Undefined &&
      !isFormatAllowedByDescriptor(src_desc, src_port->name,
                                   RenderGraphPortDirection::Output, dst_fmt)) {
    return {false, std::string("Format ") + frameGraphFormatName(dst_fmt) +
                       " not allowed on output port"};
  }

  if (src_port->usage == FrameGraphUsage::DepthAttachment &&
      dst_port->usage == FrameGraphUsage::ColorAttachment) {
    return {false, "DepthAttachment cannot connect to ColorAttachment"};
  }
  if (src_port->usage == FrameGraphUsage::ColorAttachment &&
      dst_port->usage == FrameGraphUsage::DepthAttachment) {
    return {false, "ColorAttachment cannot connect to DepthAttachment"};
  }

  if (src_fmt != FrameGraphFormat::Undefined) {
    if (isDepthFormat(src_fmt) &&
        dst_port->usage == FrameGraphUsage::ColorAttachment) {
      return {false, "Depth format cannot bind to ColorAttachment"};
    }
    if (!isDepthFormat(src_fmt) &&
        dst_port->usage == FrameGraphUsage::DepthAttachment) {
      return {false, "Color format cannot bind to DepthAttachment"};
    }
  }
  if (dst_fmt != FrameGraphFormat::Undefined) {
    if (isDepthFormat(dst_fmt) &&
        src_port->usage == FrameGraphUsage::ColorAttachment) {
      return {false, "Depth format cannot bind from ColorAttachment"};
    }
    if (!isDepthFormat(dst_fmt) &&
        src_port->usage == FrameGraphUsage::DepthAttachment) {
      return {false, "Color format cannot bind from DepthAttachment"};
    }
  }

  if (wouldIntroduceCycle(src_ref.node_id, dst_ref.node_id)) {
    return {false, "Connection would introduce a cycle"};
  }

  return {true, "Compatible"};
}

bool RenderGraphEditorController::connectPorts(const RenderGraphPortRef& a,
                                               const RenderGraphPortRef& b,
                                               std::string* out_error) {
  const RenderGraphPortCompatResult compat = canConnectPorts(a, b);
  if (!compat.compatible) {
    if (out_error != nullptr) {
      *out_error = compat.reason;
    }
    return false;
  }

  const RenderGraphPortRef& src_ref = a.is_output ? a : b;
  const RenderGraphPortRef& dst_ref = a.is_output ? b : a;
  const RenderGraphNodeEntry* src_node = m_asset.findNode(src_ref.node_id);
  const RenderGraphNodeEntry* dst_node = m_asset.findNode(dst_ref.node_id);
  const FrameGraphNodeDescriptor* src_desc = m_registry.find(src_node->type);
  const FrameGraphNodeDescriptor* dst_desc = m_registry.find(dst_node->type);
  const auto src_ports = collectEffectivePorts(*src_node, src_desc);
  const auto dst_ports = collectEffectivePorts(*dst_node, dst_desc);
  const EffectivePort* src_port = findEffectivePort(
      src_ports, src_ref.port_name, RenderGraphPortDirection::Output);
  const EffectivePort* dst_port = findEffectivePort(
      dst_ports, dst_ref.port_name, RenderGraphPortDirection::Input);

  RenderGraphAsset before = m_asset;

  std::string resource_id = findExistingPortResource(
      m_asset, m_registry, src_ref.node_id, src_ref.port_name);
  if (resource_id.empty()) {
    resource_id = generateUniqueTransientId(
        src_ref.node_id + "_" + src_ref.port_name);
    RenderGraphResourceEntry res{};
    res.id = resource_id;
    res.name = resource_id;
    res.kind = FrameGraphResourceKind::Transient;
    res.shape = src_port->shape;
    if (src_port->shape == FrameGraphResourceShape::Buffer) {
      res.byte_size = 65536u;
      res.buffer_stride = 4u;
      res.size_mode = RenderGraphSizeMode::Fixed;
    } else {
      res.size_mode = RenderGraphSizeMode::Viewport;
      res.size_scale[0] = 1.0f;
      res.size_scale[1] = 1.0f;
      if (src_port->format != FrameGraphFormat::Undefined) {
        res.format = src_port->format;
      } else if (dst_port != nullptr &&
                 dst_port->format != FrameGraphFormat::Undefined) {
        res.format = dst_port->format;
      } else if (src_port->usage == FrameGraphUsage::DepthAttachment ||
                 (dst_port != nullptr &&
                  dst_port->usage == FrameGraphUsage::DepthAttachment)) {
        res.format = FrameGraphFormat::D32_SFLOAT;
      } else {
        res.format = FrameGraphFormat::R8G8B8A8_UNORM;
      }
    }
    m_asset.transients.push_back(std::move(res));
  }

  // Single-writer-per-input-port invariant: replace any existing incoming edge.
  m_asset.edges.erase(
      std::remove_if(m_asset.edges.begin(), m_asset.edges.end(),
                     [&](const RenderGraphEdgeEntry& e) {
                       return e.to_node == dst_ref.node_id &&
                              e.to_port == dst_ref.port_name;
                     }),
      m_asset.edges.end());

  RenderGraphEdgeEntry edge{};
  edge.from_node = src_ref.node_id;
  edge.from_port = src_ref.port_name;
  edge.to_node = dst_ref.node_id;
  edge.to_port = dst_ref.port_name;
  edge.resource = resource_id;
  m_asset.edges.push_back(std::move(edge));
  m_selected_edge_index = static_cast<int>(m_asset.edges.size()) - 1;

  commitAssetMutation("Connect " + src_ref.node_id + "." + src_ref.port_name +
                          " -> " + dst_ref.node_id + "." + dst_ref.port_name,
                      std::move(before));
  return true;
}

bool RenderGraphEditorController::disconnectEdge(size_t edge_index) {
  if (edge_index >= m_asset.edges.size()) {
    return false;
  }
  RenderGraphAsset before = m_asset;
  m_asset.edges.erase(m_asset.edges.begin() +
                      static_cast<std::ptrdiff_t>(edge_index));
  if (m_selected_edge_index == static_cast<int>(edge_index)) {
    m_selected_edge_index = -1;
  } else if (m_selected_edge_index > static_cast<int>(edge_index)) {
    --m_selected_edge_index;
  }
  commitAssetMutation("Disconnect Edge", std::move(before));
  return true;
}

bool RenderGraphEditorController::disconnectPort(
    const RenderGraphPortRef& port) {
  if (!port.valid()) {
    return false;
  }
  RenderGraphAsset before = m_asset;
  const size_t prev_count = m_asset.edges.size();
  m_asset.edges.erase(
      std::remove_if(m_asset.edges.begin(), m_asset.edges.end(),
                     [&](const RenderGraphEdgeEntry& e) {
                       if (port.is_output) {
                         return e.from_node == port.node_id &&
                                e.from_port == port.port_name;
                       }
                       return e.to_node == port.node_id &&
                              e.to_port == port.port_name;
                     }),
      m_asset.edges.end());
  if (m_asset.edges.size() == prev_count) {
    return false;
  }
  m_selected_edge_index = -1;
  commitAssetMutation("Disconnect " + port.node_id + "." + port.port_name,
                      std::move(before));
  return true;
}

void RenderGraphEditorController::beginPortWire(
    const RenderGraphPortRef& source, float screen_x, float screen_y) {
  m_wire_source = source;
  m_wire_cursor_x = screen_x;
  m_wire_cursor_y = screen_y;
  ++m_revision;
}

void RenderGraphEditorController::updatePortWirePointer(float screen_x,
                                                        float screen_y) {
  if (!m_wire_source.valid()) {
    return;
  }
  m_wire_cursor_x = screen_x;
  m_wire_cursor_y = screen_y;
  ++m_revision;
}

bool RenderGraphEditorController::completePortWire(
    const RenderGraphPortRef& target, std::string* out_error) {
  if (!m_wire_source.valid()) {
    return false;
  }
  const RenderGraphPortRef source = m_wire_source;
  m_wire_source = {};
  const bool ok = connectPorts(source, target, out_error);
  ++m_revision;
  return ok;
}

void RenderGraphEditorController::cancelPortWire() {
  if (!m_wire_source.valid()) {
    return;
  }
  m_wire_source = {};
  ++m_revision;
}

void RenderGraphEditorController::setCanvasViewportSize(float width,
                                                        float height) {
  if (width <= 16.0f || height <= 16.0f) {
    return;
  }
  const bool first_or_changed =
      !m_has_measured_viewport ||
      std::fabs(width - m_view.viewport_width) > 1e-3f ||
      std::fabs(height - m_view.viewport_height) > 1e-3f;
  m_view.viewport_width = width;
  m_view.viewport_height = height;
  m_has_measured_viewport = true;
  if (m_pending_initial_fit && first_or_changed) {
    fitCanvasToGraph();
  }
}

void RenderGraphEditorController::panCanvas(float screen_dx, float screen_dy) {
  m_pending_initial_fit = false;
  m_view.pan_x += screen_dx;
  m_view.pan_y += screen_dy;
  ++m_revision;
}

void RenderGraphEditorController::zoomCanvasAt(float wheel_delta,
                                               float cursor_screen_x,
                                               float cursor_screen_y) {
  if (std::fabs(wheel_delta) < 1e-6f) {
    return;
  }
  m_pending_initial_fit = false;
  const float old_zoom = std::max(k_min_zoom, m_view.zoom);
  const float factor = (wheel_delta >= 0.0f) ? 1.12f : (1.0f / 1.12f);
  const float new_zoom = std::clamp(old_zoom * factor, k_min_zoom, k_max_zoom);
  if (std::fabs(new_zoom - old_zoom) < 1e-4f) {
    return;
  }
  const float world_x = (cursor_screen_x - m_view.pan_x) / old_zoom;
  const float world_y = (cursor_screen_y - m_view.pan_y) / old_zoom;
  m_view.zoom = new_zoom;
  m_view.pan_x = cursor_screen_x - world_x * new_zoom;
  m_view.pan_y = cursor_screen_y - world_y * new_zoom;
  ++m_revision;
}

void RenderGraphEditorController::setZoom(float zoom) {
  m_pending_initial_fit = false;
  const float old_zoom = std::max(k_min_zoom, m_view.zoom);
  const float clamped = std::clamp(zoom, k_min_zoom, k_max_zoom);
  if (std::fabs(clamped - old_zoom) < 1e-4f) {
    return;
  }
  const float cx = m_view.viewport_width * 0.5f;
  const float cy = m_view.viewport_height * 0.5f;
  const float world_x = (cx - m_view.pan_x) / old_zoom;
  const float world_y = (cy - m_view.pan_y) / old_zoom;
  m_view.zoom = clamped;
  m_view.pan_x = cx - world_x * clamped;
  m_view.pan_y = cy - world_y * clamped;
  ++m_revision;
}

void RenderGraphEditorController::resetCanvasView() {
  m_pending_initial_fit = false;
  m_view.pan_x = 40.0f;
  m_view.pan_y = 180.0f;
  m_view.zoom = 1.0f;
  ++m_revision;
}

void RenderGraphEditorController::fitCanvasToGraph() {
  if (m_asset.nodes.empty()) {
    resetCanvasView();
    return;
  }
  float min_x = m_asset.nodes[0].editor_pos[0];
  float min_y = m_asset.nodes[0].editor_pos[1];
  const float first_h = computeNodeLogicalHeight(collectEffectivePorts(
      m_asset.nodes[0], m_registry.find(m_asset.nodes[0].type)));
  float max_x = min_x + k_node_base_w;
  float max_y = min_y + first_h;
  for (const auto& n : m_asset.nodes) {
    const float h = computeNodeLogicalHeight(
        collectEffectivePorts(n, m_registry.find(n.type)));
    min_x = std::min(min_x, n.editor_pos[0]);
    min_y = std::min(min_y, n.editor_pos[1]);
    max_x = std::max(max_x, n.editor_pos[0] + k_node_base_w);
    max_y = std::max(max_y, n.editor_pos[1] + h);
  }
  const float gw = std::max(1.0f, max_x - min_x);
  const float gh = std::max(1.0f, max_y - min_y);
  const float pad = 48.0f;
  const float zx = (m_view.viewport_width - pad * 2.0f) / gw;
  const float zy = (m_view.viewport_height - pad * 2.0f) / gh;
  m_view.zoom = std::clamp(std::min(zx, zy), k_min_zoom, 1.15f);
  m_view.pan_x = (m_view.viewport_width - gw * m_view.zoom) * 0.5f -
                 min_x * m_view.zoom;
  m_view.pan_y = (m_view.viewport_height - gh * m_view.zoom) * 0.5f -
                 min_y * m_view.zoom;
  ++m_revision;
}

bool RenderGraphEditorController::focusNode(std::string_view node_id) {
  const RenderGraphNodeEntry* n = m_asset.findNode(node_id);
  if (n == nullptr) {
    return false;
  }
  m_pending_initial_fit = false;
  const float zoom = std::max(k_min_zoom, m_view.zoom);
  const float cx = n->editor_pos[0] + k_node_base_w * 0.5f;
  const float cy = n->editor_pos[1] + 50.0f;
  m_view.pan_x = m_view.viewport_width * 0.5f - cx * zoom;
  m_view.pan_y = m_view.viewport_height * 0.5f - cy * zoom;
  ++m_revision;
  return true;
}

void RenderGraphEditorController::selectNode(std::string_view node_id) {
  const std::string next(node_id);
  if (m_selected_node_id == next && m_selected_edge_index == -1) {
    return;
  }
  m_selected_node_id = next;
  m_selected_edge_index = -1;
  syncLiveSelectionFromNode();
  ++m_revision;
}

void RenderGraphEditorController::selectEdge(int edge_index) {
  if (edge_index < 0 || edge_index >= static_cast<int>(m_asset.edges.size())) {
    clearSelection();
    return;
  }
  m_selected_edge_index = edge_index;
  m_selected_node_id.clear();
  ++m_revision;
}

void RenderGraphEditorController::clearSelection() {
  if (m_selected_node_id.empty() && m_selected_edge_index == -1 &&
      m_selected_live_pass_order == -1 &&
      m_selected_live_resource_index == -1) {
    return;
  }
  m_selected_node_id.clear();
  m_selected_edge_index = -1;
  m_selected_live_pass_order = -1;
  m_selected_live_resource_index = -1;
  ++m_revision;
}

void RenderGraphEditorController::selectLivePass(uint32_t live_order) {
  m_selected_live_pass_order = static_cast<int>(live_order);
  m_selected_live_resource_index = -1;
  syncNodeSelectionFromLivePass();
  ++m_revision;
  ++m_live_revision;
}

void RenderGraphEditorController::selectLiveResource(uint32_t resource_index) {
  m_selected_live_resource_index = static_cast<int>(resource_index);
  m_selected_live_pass_order = -1;
  ++m_live_revision;
}

void RenderGraphEditorController::syncLiveSelectionFromNode() {
  m_selected_live_pass_order = -1;
  if (!m_live_snapshot || m_selected_node_id.empty()) {
    return;
  }
  const RenderGraphNodeEntry* node = m_asset.findNode(m_selected_node_id);
  for (const auto& pe : m_live_snapshot->passes) {
    if (!pe.node_id.empty() && pe.node_id == m_selected_node_id) {
      m_selected_live_pass_order = static_cast<int>(pe.live_order);
      return;
    }
  }
  if (node != nullptr) {
    for (const auto& pe : m_live_snapshot->passes) {
      if (pe.node_id.empty() && pe.name == node->type) {
        m_selected_live_pass_order = static_cast<int>(pe.live_order);
        return;
      }
    }
  }
}

void RenderGraphEditorController::syncNodeSelectionFromLivePass() {
  if (!m_live_snapshot || m_selected_live_pass_order < 0) {
    return;
  }
  for (const auto& pe : m_live_snapshot->passes) {
    if (static_cast<int>(pe.live_order) != m_selected_live_pass_order) {
      continue;
    }
    if (!pe.node_id.empty() && m_asset.findNode(pe.node_id) != nullptr) {
      m_selected_node_id = pe.node_id;
      m_selected_edge_index = -1;
      focusNode(pe.node_id);
      return;
    }
    for (const auto& n : m_asset.nodes) {
      if (n.type == pe.name) {
        m_selected_node_id = n.id;
        m_selected_edge_index = -1;
        focusNode(n.id);
        return;
      }
    }
  }
}

void RenderGraphEditorController::revalidate() {
  m_edit_diagnostics.clear();
  validateRenderGraphAsset(m_asset, m_registry, m_edit_diagnostics);
  if (!hasRenderGraphErrors(m_edit_diagnostics)) {
    RenderGraphBuildInputs inputs{};
    inputs.width = 1280u;
    inputs.height = 720u;
    inputs.custom_pass_runtime = nullptr;
    inputs.use_transient_for_missing_externals = true;
    FrameGraph scratch;
    const RenderGraphCompileOutput compiled =
        RenderGraphCompiler::buildAndCompile(
            scratch, m_asset, m_registry, inputs,
            FrameGraphCompileOptions{true, true});
    for (const auto& d : compiled.diagnostics) {
      m_edit_diagnostics.push_back(d);
    }
  }
  rebuildMergedDiagnostics();
}

void RenderGraphEditorController::rebuildMergedDiagnostics() {
  m_merged_diagnostics.clear();
  m_merged_diagnostics.reserve(m_edit_diagnostics.size() +
                               m_runtime_diagnostics.size());
  for (const auto& d : m_edit_diagnostics) {
    m_merged_diagnostics.push_back(RenderGraphMergedDiagnostic{d, false});
  }
  for (const auto& d : m_runtime_diagnostics) {
    m_merged_diagnostics.push_back(RenderGraphMergedDiagnostic{d, true});
  }
}

bool RenderGraphEditorController::focusDiagnostic(size_t diagnostic_index) {
  if (diagnostic_index >= m_merged_diagnostics.size()) {
    return false;
  }
  const RenderGraphDiagnostic& d = m_merged_diagnostics[diagnostic_index].diag;
  if (d.node_id.empty() || m_asset.findNode(d.node_id) == nullptr) {
    return false;
  }
  selectNode(d.node_id);
  return focusNode(d.node_id);
}

void RenderGraphEditorController::syncHotReloadStatus(
    const RenderGraphHotReloadManager* manager, bool override_active,
    std::string_view active_path) {
  RenderGraphHotReloadStatus next{};
  next.active_path = std::string(active_path);
  next.watching_file = !active_path.empty();
  if (manager != nullptr) {
    const bool runtime_fallback = manager->runtimeFallbackActive();
    const std::vector<RenderGraphDiagnostic> runtime_diags =
        manager->runtimeFallbackDiagnostics();
    const auto& manager_diags = manager->lastDiagnostics();
    next.active_generation = manager->activeGeneration();
    next.reload_success_count = manager->reloadSuccessCount();
    next.fallback_count =
        manager->fallbackCount() + manager->runtimeFallbackCount();
    next.last_reload_unix_ms = manager->lastReloadUnixMs();
    if (runtime_fallback && !runtime_diags.empty()) {
      next.last_error = runtime_diags[0].message;
    } else if (!manager_diags.empty()) {
      next.last_error = manager_diags[0].message;
    }
    if (!override_active && !manager->hasActiveAsset() &&
        !manager->hasAttemptedReload()) {
      next.state = RenderGraphHotReloadStatus::State::DefaultPipeline;
    } else if (runtime_fallback && override_active) {
      next.state = RenderGraphHotReloadStatus::State::ErrorDefaultFallback;
    } else if (manager->lastReloadSucceeded() && manager->hasActiveAsset() &&
               override_active) {
      next.state = RenderGraphHotReloadStatus::State::ActiveOk;
    } else if (manager->hasActiveAsset() && override_active) {
      next.state = RenderGraphHotReloadStatus::State::FallbackKeptActive;
    } else if (manager->hasAttemptedReload()) {
      next.state = RenderGraphHotReloadStatus::State::ErrorDefaultFallback;
    } else {
      next.state = RenderGraphHotReloadStatus::State::DefaultPipeline;
    }
    if (runtime_fallback && !runtime_diags.empty()) {
      m_runtime_diagnostics = runtime_diags;
      if (!manager_diags.empty()) {
        m_runtime_diagnostics.insert(m_runtime_diagnostics.end(),
                                     manager_diags.begin(),
                                     manager_diags.end());
      }
    } else {
      m_runtime_diagnostics = manager_diags;
    }
  } else {
    next.state = RenderGraphHotReloadStatus::State::DefaultPipeline;
    m_runtime_diagnostics.clear();
  }
  m_hot_reload_status = std::move(next);
  rebuildMergedDiagnostics();
}

bool RenderGraphEditorController::pollLiveSnapshot(
    const FrameGraphLiveSnapshotStore& store, uint64_t now_ms, bool force) {
  if (!force && m_live_paused) {
    return false;
  }
  if (!force && m_last_live_poll_ms != 0 &&
      (now_ms - m_last_live_poll_ms) < m_live_poll_interval_ms) {
    return false;
  }
  m_last_live_poll_ms = now_ms;
  uint64_t seq = 0u;
  auto snap = store.latest(&seq);
  if (!snap) {
    return false;
  }
  if (!force && seq == m_last_live_sequence && m_live_snapshot != nullptr) {
    return false;
  }
  m_last_live_sequence = seq;
  m_live_snapshot = std::move(snap);
  syncLiveSelectionFromNode();
  ++m_live_revision;
  return true;
}

std::vector<std::string> RenderGraphEditorController::paletteCategories() const {
  std::vector<std::string> cats;
  std::unordered_set<std::string> seen;
  for (const auto* d : m_registry.listDescriptors()) {
    if (d != nullptr && seen.insert(d->category).second) {
      cats.push_back(d->category);
    }
  }
  std::sort(cats.begin(), cats.end());
  return cats;
}

std::vector<const FrameGraphNodeDescriptor*>
RenderGraphEditorController::filterPalette(std::string_view search_query,
                                           std::string_view category) const {
  const std::string q = toLowerAscii(search_query);
  std::vector<const FrameGraphNodeDescriptor*> out;
  for (const auto* d : m_registry.listDescriptors()) {
    if (d == nullptr) continue;
    if (!category.empty() && category != "All" && d->category != category) {
      continue;
    }
    if (!q.empty()) {
      const bool hit =
          toLowerAscii(d->display_name).find(q) != std::string::npos ||
          toLowerAscii(d->type_id).find(q) != std::string::npos ||
          toLowerAscii(d->category).find(q) != std::string::npos;
      if (!hit) continue;
    }
    out.push_back(d);
  }
  std::sort(out.begin(), out.end(),
            [](const FrameGraphNodeDescriptor* a,
               const FrameGraphNodeDescriptor* b) {
              if (a->category != b->category) {
                return a->category < b->category;
              }
              return a->display_name < b->display_name;
            });
  return out;
}

void RenderGraphEditorController::buildCanvasLayout(
    std::vector<RenderGraphNodeLayout>& out_nodes,
    std::vector<RenderGraphPortLayout>& out_ports,
    std::vector<RenderGraphEdgeLayout>& out_edges) const {
  out_nodes.clear();
  out_ports.clear();
  out_edges.clear();

  const float zoom = std::max(k_min_zoom, m_view.zoom);

  std::unordered_set<std::string> error_nodes;
  std::unordered_set<std::string> warn_nodes;
  for (const auto& md : m_merged_diagnostics) {
    if (md.diag.node_id.empty()) continue;
    if (md.diag.severity == RenderGraphDiagSeverity::Error) {
      error_nodes.insert(md.diag.node_id);
    } else if (md.diag.severity == RenderGraphDiagSeverity::Warning) {
      warn_nodes.insert(md.diag.node_id);
    }
  }

  std::unordered_map<std::string, const FrameGraphLivePassEntry*> live_by_node_id;
  std::unordered_map<std::string, const FrameGraphLivePassEntry*> live_by_name;
  std::unordered_set<uint32_t> resource_highlighted_passes;
  std::string selected_live_resource_name;
  std::unordered_set<std::string> resource_touched_node_ids;
  if (m_live_snapshot) {
    for (const auto& pe : m_live_snapshot->passes) {
      if (!pe.node_id.empty()) {
        live_by_node_id[pe.node_id] = &pe;
      } else {
        live_by_name[pe.name] = &pe;
      }
    }
    if (m_selected_live_resource_index >= 0) {
      const uint32_t ridx = static_cast<uint32_t>(m_selected_live_resource_index);
      if (ridx < m_live_snapshot->resources.size()) {
        selected_live_resource_name = m_live_snapshot->resources[ridx].name;
      }
      for (const auto& pe : m_live_snapshot->passes) {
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
          resource_highlighted_passes.insert(pe.live_order);
          if (!pe.node_id.empty()) {
            resource_touched_node_ids.insert(pe.node_id);
          } else {
            for (const auto& n : m_asset.nodes) {
              if (n.type == pe.name) {
                resource_touched_node_ids.insert(n.id);
              }
            }
          }
        }
      }
    }
  }

  std::unordered_map<std::string, std::pair<float, float>> port_pin_pos;
  std::unordered_set<std::string> connected_ports;
  for (const auto& e : m_asset.edges) {
    if (!e.from_node.empty() && !e.from_port.empty()) {
      connected_ports.insert("O:" + e.from_node + "|" + e.from_port);
    }
    if (!e.to_node.empty() && !e.to_port.empty()) {
      connected_ports.insert("I:" + e.to_node + "|" + e.to_port);
    }
  }

  out_nodes.reserve(m_asset.nodes.size());
  for (const auto& n : m_asset.nodes) {
    const FrameGraphNodeDescriptor* desc = m_registry.find(n.type);
    const auto eff_ports = collectEffectivePorts(n, desc);
    const float logical_h = computeNodeLogicalHeight(eff_ports);

    RenderGraphNodeLayout nl{};
    nl.node_id = n.id;
    nl.type_id = n.type;
    nl.display_label = n.label.empty() ? n.id : n.label;
    nl.category = desc != nullptr ? desc->category : "Custom";
    nl.queue = effectiveNodeQueue(n, desc);
    nl.enabled = n.enabled;
    nl.sink = n.has_explicit_sink
                  ? n.sink
                  : (desc != nullptr ? desc->default_sink : n.sink);
    nl.is_custom = isCustomPassType(n.type);
    nl.selected = (n.id == m_selected_node_id);
    nl.has_error = error_nodes.count(n.id) > 0;
    nl.has_warning = warn_nodes.count(n.id) > 0;
    nl.screen_x = m_view.pan_x + n.editor_pos[0] * zoom;
    nl.screen_y = m_view.pan_y + n.editor_pos[1] * zoom;
    nl.screen_w = k_node_base_w * zoom;
    nl.screen_h = logical_h * zoom;

    const FrameGraphLivePassEntry* live_pe = nullptr;
    auto lit = live_by_node_id.find(n.id);
    if (lit != live_by_node_id.end()) {
      live_pe = lit->second;
    } else {
      auto lnt = live_by_name.find(n.type);
      if (lnt != live_by_name.end()) {
        live_pe = lnt->second;
      }
    }
    if (live_pe != nullptr) {
      nl.live_executed = true;
      nl.live_wave_index = live_pe->wave_index;
      nl.live_cpu_ms = live_pe->cpu_record_ms;
      nl.live_has_gpu_ms = live_pe->has_gpu_time;
      nl.live_gpu_ms = live_pe->gpu_ms;
      if (m_selected_live_pass_order == static_cast<int>(live_pe->live_order) ||
          resource_highlighted_passes.count(live_pe->live_order) > 0) {
        nl.live_highlighted = true;
      }
    }

    size_t in_idx = 0;
    size_t out_idx = 0;
    for (const auto& p : eff_ports) {
      const bool is_out = (p.direction == RenderGraphPortDirection::Output);
      const size_t row = is_out ? out_idx++ : in_idx++;
      const float py =
          nl.screen_y +
          (k_port_top_offset + static_cast<float>(row) * k_node_port_row_h) *
              zoom;
      const float px = is_out ? (nl.screen_x + nl.screen_w) : nl.screen_x;

      RenderGraphPortLayout pl{};
      pl.node_id = n.id;
      pl.port_name = p.name;
      pl.is_output = is_out;
      pl.shape = p.shape;
      pl.usage = p.usage;
      pl.format =
          resolveBoundPortFormat(m_asset, n.id, p.name, is_out, p);
      pl.required = p.required;
      const std::string key = (is_out ? "O:" : "I:") + n.id + "|" + p.name;
      pl.connected = connected_ports.count(key) > 0;
      pl.screen_x = px;
      pl.screen_y = py;

      if (m_wire_source.valid()) {
        const RenderGraphPortRef this_ref{n.id, p.name, is_out};
        if (this_ref == m_wire_source) {
          pl.is_drag_source = true;
        } else {
          const RenderGraphPortCompatResult compat =
              canConnectPorts(m_wire_source, this_ref);
          pl.is_compatible_target = compat.compatible;
          pl.is_incompatible_target = !compat.compatible;
          pl.compat_tooltip = compat.reason;
        }
      }

      port_pin_pos[key] = {px, py};
      out_ports.push_back(std::move(pl));
    }

    out_nodes.push_back(std::move(nl));
  }

  struct ResEndpoint {
    int edge_index{-1};
    std::string node;
    std::string port;
  };
  std::unordered_map<std::string, std::vector<ResEndpoint>> res_writers;
  std::unordered_map<std::string, std::vector<ResEndpoint>> res_readers;

  auto emitEdgeLayout = [&](int edge_idx, const std::string& from_node,
                            const std::string& from_port,
                            const std::string& to_node,
                            const std::string& to_port,
                            const std::string& res_id) {
    const std::string skey = "O:" + from_node + "|" + from_port;
    const std::string dkey = "I:" + to_node + "|" + to_port;
    auto sit = port_pin_pos.find(skey);
    auto dit = port_pin_pos.find(dkey);
    if (sit == port_pin_pos.end() || dit == port_pin_pos.end()) {
      return;
    }
    RenderGraphEdgeLayout el{};
    el.edge_index = edge_idx;
    el.from_node = from_node;
    el.from_port = from_port;
    el.to_node = to_node;
    el.to_port = to_port;
    el.resource_id = res_id;
    if (const auto* r = m_asset.findResource(res_id)) {
      el.shape = r->shape;
    }
    el.selected = (edge_idx >= 0 && edge_idx == m_selected_edge_index);
    if (!selected_live_resource_name.empty() && !res_id.empty() &&
        (res_id == selected_live_resource_name ||
         res_id.find(selected_live_resource_name) != std::string::npos ||
         (resource_touched_node_ids.count(from_node) > 0 &&
          resource_touched_node_ids.count(to_node) > 0))) {
      el.highlighted = true;
    } else if (!m_selected_node_id.empty() &&
               (from_node == m_selected_node_id ||
                to_node == m_selected_node_id)) {
      el.highlighted = true;
    }
    formatSvgBezier(sit->second.first, sit->second.second, dit->second.first,
                    dit->second.second, el.bbox_x, el.bbox_y, el.bbox_w,
                    el.bbox_h, el.svg_commands);
    out_edges.push_back(std::move(el));
  };

  for (size_t i = 0; i < m_asset.edges.size(); ++i) {
    const auto& e = m_asset.edges[i];
    if (!e.from_node.empty() && !e.to_node.empty()) {
      emitEdgeLayout(static_cast<int>(i), e.from_node, e.from_port, e.to_node,
                     e.to_port, e.resource);
      continue;
    }
    if (!e.from_node.empty() && e.to_node.empty() && !e.to_resource.empty()) {
      res_writers[e.to_resource].push_back(
          ResEndpoint{static_cast<int>(i), e.from_node, e.from_port});
    } else if (e.from_node.empty() && !e.from_resource.empty() &&
               !e.to_node.empty()) {
      res_readers[e.from_resource].push_back(
          ResEndpoint{static_cast<int>(i), e.to_node, e.to_port});
    }
  }
  for (const auto& [res_id, writers] : res_writers) {
    auto rit = res_readers.find(res_id);
    if (rit == res_readers.end()) {
      continue;
    }
    for (const auto& w : writers) {
      for (const auto& r : rit->second) {
        if (w.node == r.node) {
          continue;
        }
        emitEdgeLayout(r.edge_index, w.node, w.port, r.node, r.port, res_id);
      }
    }
  }
}

bool RenderGraphEditorController::buildPendingWireSvg(
    float& out_x, float& out_y, float& out_w, float& out_h,
    std::string& out_commands) const {
  if (!m_wire_source.valid()) {
    return false;
  }
  std::vector<RenderGraphNodeLayout> nodes;
  std::vector<RenderGraphPortLayout> ports;
  std::vector<RenderGraphEdgeLayout> edges;
  buildCanvasLayout(nodes, ports, edges);
  for (const auto& p : ports) {
    if (p.node_id == m_wire_source.node_id &&
        p.port_name == m_wire_source.port_name &&
        p.is_output == m_wire_source.is_output) {
      const float x0 = m_wire_source.is_output ? p.screen_x : m_wire_cursor_x;
      const float y0 = m_wire_source.is_output ? p.screen_y : m_wire_cursor_y;
      const float x1 = m_wire_source.is_output ? m_wire_cursor_x : p.screen_x;
      const float y1 = m_wire_source.is_output ? m_wire_cursor_y : p.screen_y;
      return formatSvgBezier(x0, y0, x1, y1, out_x, out_y, out_w, out_h,
                             out_commands);
    }
  }
  return false;
}

}  // namespace Blunder
