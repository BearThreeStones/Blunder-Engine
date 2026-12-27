#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/function/render/frame_graph/frame_graph_live_snapshot.h"
#include "runtime/function/render/frame_graph/frame_graph_node_registry.h"
#include "runtime/function/render/frame_graph/render_graph_asset.h"
#include "runtime/function/render/frame_graph/render_graph_compiler.h"
#include "runtime/function/render/frame_graph/render_graph_hot_reload.h"

namespace Blunder {

struct RenderGraphPortRef {
  std::string node_id;
  std::string port_name;
  bool is_output{false};
  bool valid() const { return !node_id.empty() && !port_name.empty(); }
  bool operator==(const RenderGraphPortRef& rhs) const = default;
};

struct RenderGraphPortCompatResult {
  bool compatible{false};
  std::string reason;
};

struct RenderGraphPushConstantLayoutItem {
  std::string name;
  RenderGraphParamType type{RenderGraphParamType::Float};
  uint32_t offset_bytes{0};
  uint32_t size_bytes{0};
  uint32_t alignment_bytes{4};
};

struct RenderGraphHotReloadStatus {
  enum class State : uint8_t {
    DefaultPipeline = 0,
    ActiveOk = 1,
    FallbackKeptActive = 2,
    ErrorDefaultFallback = 3,
  };
  State state{State::DefaultPipeline};
  bool watching_file{false};
  std::string active_path;
  uint64_t active_generation{0};
  uint64_t reload_success_count{0};
  uint64_t fallback_count{0};
  int64_t last_reload_unix_ms{0};
  std::string last_error;
};

struct RenderGraphMergedDiagnostic {
  RenderGraphDiagnostic diag{};
  bool from_runtime{false};
};

struct RenderGraphCanvasViewState {
  float pan_x{40.0f};
  float pan_y{180.0f};
  float zoom{1.0f};
  float viewport_width{900.0f};
  float viewport_height{520.0f};
};

/// Computed screen-space geometry for a node/port/edge (projected from asset + view).
struct RenderGraphNodeLayout {
  std::string node_id;
  std::string type_id;
  std::string display_label;
  std::string category;
  FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
  bool enabled{true};
  bool sink{false};
  bool is_custom{false};
  bool selected{false};
  bool has_error{false};
  bool has_warning{false};
  bool live_highlighted{false};
  bool live_executed{false};
  uint32_t live_wave_index{~0u};
  double live_cpu_ms{0.0};
  bool live_has_gpu_ms{false};
  double live_gpu_ms{0.0};
  float screen_x{0.0f};
  float screen_y{0.0f};
  float screen_w{210.0f};
  float screen_h{88.0f};
};

struct RenderGraphPortLayout {
  std::string node_id;
  std::string port_name;
  bool is_output{false};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphUsage usage{FrameGraphUsage::Sampled};
  FrameGraphFormat format{FrameGraphFormat::Undefined};
  bool required{true};
  bool connected{false};
  bool is_drag_source{false};
  bool is_compatible_target{false};
  bool is_incompatible_target{false};
  std::string compat_tooltip;
  float screen_x{0.0f};  // Center of port pin in canvas px
  float screen_y{0.0f};
};

struct RenderGraphEdgeLayout {
  int edge_index{-1};
  std::string from_node;
  std::string from_port;
  std::string to_node;
  std::string to_port;
  std::string resource_id;
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  bool selected{false};
  bool highlighted{false};
  float bbox_x{0.0f};
  float bbox_y{0.0f};
  float bbox_w{1.0f};
  float bbox_h{1.0f};
  std::string svg_commands;  // Local-space cubic Bezier "M x0 y0 C cx0 cy0 cx1 cy1 x1 y1"
};

class BLUNDER_CORE_API RenderGraphEditorController final {
 public:
  static constexpr size_t k_max_undo_depth = 100;
  static constexpr float k_min_zoom = 0.35f;
  static constexpr float k_max_zoom = 2.0f;
  static constexpr uint64_t k_default_live_poll_interval_ms = 250;

  explicit RenderGraphEditorController(
      FrameGraphNodeRegistry registry = FrameGraphNodeRegistry::createDefault());

  // --- Authoring lifecycle ---
  void newFromDefault(const MainRenderGraphConfig& config);
  bool openFromFile(const std::filesystem::path& path,
                    std::string* out_error = nullptr);
  bool openFromText(std::string_view text,
                    const std::filesystem::path& virtual_or_disk_path = {});
  bool save(std::string* out_error = nullptr);
  bool saveAs(const std::filesystem::path& path,
              std::string* out_error = nullptr);
  std::string serializeCurrentYaml() const;
  std::string serializeCurrentJson() const;

  const RenderGraphAsset& asset() const { return m_asset; }
  const FrameGraphNodeRegistry& registry() const { return m_registry; }
  const std::filesystem::path& currentFilePath() const { return m_file_path; }
  bool hasFilePath() const { return !m_file_path.empty(); }
  bool isDirty() const { return m_undo_cursor != m_save_baseline; }
  uint64_t revision() const { return m_revision; }
  uint64_t liveRevision() const { return m_live_revision; }
  bool isDraggingNode() const { return m_dragging_node; }

  // --- Undo / Redo ---
  bool canUndo() const { return m_undo_cursor > 0; }
  bool canRedo() const { return m_undo_cursor < m_history.size(); }
  bool undo();
  bool redo();
  size_t undoDepth() const { return m_undo_cursor; }
  size_t redoDepth() const { return m_history.size() - m_undo_cursor; }

  // --- Node & Edge mutations (all Undoable) ---
  std::string addNode(std::string_view type_id, float graph_x, float graph_y);
  std::string addNodeAtCanvasCenter(std::string_view type_id);
  bool deleteNode(std::string_view node_id);
  bool setNodeLabel(std::string_view node_id, std::string label);
  bool setNodeEnabled(std::string_view node_id, bool enabled);
  bool setNodeQueue(std::string_view node_id, FrameGraphQueueKind queue);
  bool setNodeSink(std::string_view node_id, bool sink);
  bool setNodeAllowParallel(std::string_view node_id, bool allow_parallel);

  /// Live node drag: updates editor_pos without pushing undo; endNodeDrag()
  /// commits a single coalesced MoveNode undo entry if position moved.
  void beginNodeDrag(std::string_view node_id);
  bool updateNodeDragDelta(std::string_view node_id, float screen_dx,
                           float screen_dy);
  bool setNodeEditorPos(std::string_view node_id, float graph_x, float graph_y,
                        bool record_undo = true);
  void endNodeDrag(std::string_view node_id);

  // --- Parameter / Shader / Custom Port / Push-Constant edits ---
  bool setNodeParameter(std::string_view node_id, std::string_view param_name,
                        const RenderGraphParamValue& value);
  bool setCustomShaderPath(std::string_view node_id, std::string shader_path);
  bool addCustomPort(std::string_view node_id, RenderGraphPortDecl port);
  bool updateCustomPort(std::string_view node_id, size_t port_index,
                        const RenderGraphPortDecl& port);
  bool removeCustomPort(std::string_view node_id, size_t port_index);

  bool addPushConstant(std::string_view node_id,
                       RenderGraphPushConstantEntry entry);
  bool updatePushConstant(std::string_view node_id, size_t index,
                          const RenderGraphPushConstantEntry& entry);
  bool removePushConstant(std::string_view node_id, size_t index);
  std::vector<RenderGraphPushConstantLayoutItem> computePushConstantLayout(
      std::string_view node_id, uint32_t* out_total_bytes = nullptr,
      bool* out_overflow = nullptr) const;

  // --- Typed Port Compatibility & Wiring ---
  RenderGraphPortCompatResult canConnectPorts(const RenderGraphPortRef& a,
                                              const RenderGraphPortRef& b) const;
  bool connectPorts(const RenderGraphPortRef& a, const RenderGraphPortRef& b,
                    std::string* out_error = nullptr);
  bool disconnectEdge(size_t edge_index);
  bool disconnectPort(const RenderGraphPortRef& port);

  // Interactive port wire drag session
  void beginPortWire(const RenderGraphPortRef& source, float screen_x,
                     float screen_y);
  void updatePortWirePointer(float screen_x, float screen_y);
  bool completePortWire(const RenderGraphPortRef& target,
                        std::string* out_error = nullptr);
  void cancelPortWire();
  bool isPortWireActive() const { return m_wire_source.valid(); }
  const RenderGraphPortRef& wireSource() const { return m_wire_source; }

  // --- Canvas Pan / Zoom / Focus ---
  void setCanvasViewportSize(float width, float height);
  void panCanvas(float screen_dx, float screen_dy);
  void zoomCanvasAt(float wheel_delta, float cursor_screen_x,
                    float cursor_screen_y);
  void setZoom(float zoom);
  void resetCanvasView();
  void fitCanvasToGraph();
  bool focusNode(std::string_view node_id);
  const RenderGraphCanvasViewState& viewState() const { return m_view; }

  // --- Selection & Bidirectional Sync ---
  void selectNode(std::string_view node_id);
  void selectEdge(int edge_index);
  void clearSelection();
  const std::string& selectedNodeId() const { return m_selected_node_id; }
  int selectedEdgeIndex() const { return m_selected_edge_index; }

  void selectLivePass(uint32_t live_order);
  void selectLiveResource(uint32_t resource_index);
  int selectedLivePassOrder() const { return m_selected_live_pass_order; }
  int selectedLiveResourceIndex() const {
    return m_selected_live_resource_index;
  }

  // --- Validation & Diagnostics ---
  void revalidate();
  const std::vector<RenderGraphDiagnostic>& editDiagnostics() const {
    return m_edit_diagnostics;
  }
  const std::vector<RenderGraphMergedDiagnostic>& mergedDiagnostics() const {
    return m_merged_diagnostics;
  }
  bool focusDiagnostic(size_t diagnostic_index);

  // --- Hot Reload & Live Snapshot Integration ---
  void syncHotReloadStatus(const RenderGraphHotReloadManager* manager,
                           bool override_active, std::string_view active_path);
  const RenderGraphHotReloadStatus& hotReloadStatus() const {
    return m_hot_reload_status;
  }

  void setLiveInspectorPaused(bool paused) { m_live_paused = paused; }
  bool isLiveInspectorPaused() const { return m_live_paused; }
  void setLivePollIntervalMs(uint64_t interval_ms) {
    m_live_poll_interval_ms = interval_ms;
  }
  uint64_t livePollIntervalMs() const { return m_live_poll_interval_ms; }

  /// Throttled poll from FrameGraphLiveSnapshotStore. Returns true when a new
  /// snapshot was adopted. Pass force=true for "Capture Now".
  bool pollLiveSnapshot(const FrameGraphLiveSnapshotStore& store,
                        uint64_t now_ms, bool force = false);
  std::shared_ptr<const FrameGraphLiveSnapshot> liveSnapshot() const {
    return m_live_snapshot;
  }

  // --- Palette & Projected Canvas Layout ---
  std::vector<std::string> paletteCategories() const;
  std::vector<const FrameGraphNodeDescriptor*> filterPalette(
      std::string_view search_query, std::string_view category = {}) const;

  void buildCanvasLayout(std::vector<RenderGraphNodeLayout>& out_nodes,
                         std::vector<RenderGraphPortLayout>& out_ports,
                         std::vector<RenderGraphEdgeLayout>& out_edges) const;
  bool buildPendingWireSvg(float& out_x, float& out_y, float& out_w,
                           float& out_h, std::string& out_commands) const;

 private:
  struct HistoryEntry {
    std::string label;
    RenderGraphAsset before;
    RenderGraphAsset after;
  };

  void commitAssetMutation(std::string label, RenderGraphAsset before);
  std::string generateUniqueNodeId(std::string_view type_id) const;
  std::string generateUniqueTransientId(std::string_view base_name) const;
  bool wouldIntroduceCycle(std::string_view from_node,
                           std::string_view to_node) const;
  void rebuildMergedDiagnostics();
  void finalizeHistoryStep();
  void syncLiveSelectionFromNode();
  void syncNodeSelectionFromLivePass();

  FrameGraphNodeRegistry m_registry;
  RenderGraphAsset m_asset{};
  std::filesystem::path m_file_path;
  std::vector<HistoryEntry> m_history;
  size_t m_undo_cursor{0};
  size_t m_save_baseline{0};
  uint64_t m_revision{1};
  uint64_t m_live_revision{1};

  RenderGraphCanvasViewState m_view{};
  bool m_has_measured_viewport{false};
  bool m_pending_initial_fit{true};
  std::string m_selected_node_id;
  int m_selected_edge_index{-1};
  int m_selected_live_pass_order{-1};
  int m_selected_live_resource_index{-1};

  bool m_dragging_node{false};
  std::string m_drag_node_id;
  RenderGraphAsset m_drag_before_asset{};
  float m_drag_start_pos[2]{0.0f, 0.0f};

  RenderGraphPortRef m_wire_source{};
  float m_wire_cursor_x{0.0f};
  float m_wire_cursor_y{0.0f};

  std::vector<RenderGraphDiagnostic> m_edit_diagnostics;
  std::vector<RenderGraphDiagnostic> m_runtime_diagnostics;
  std::vector<RenderGraphMergedDiagnostic> m_merged_diagnostics;
  RenderGraphHotReloadStatus m_hot_reload_status{};

  bool m_live_paused{false};
  uint64_t m_live_poll_interval_ms{k_default_live_poll_interval_ms};
  uint64_t m_last_live_poll_ms{0};
  uint64_t m_last_live_sequence{0};
  std::shared_ptr<const FrameGraphLiveSnapshot> m_live_snapshot;
};

}  // namespace Blunder
