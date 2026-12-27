#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/object/object_id.h"
#include "runtime/function/editor/animation_tree_canvas_document.h"
#include "runtime/function/editor/animation_tree_live_snapshot.h"

namespace Blunder {

class AnimationTree;
class FileSystem;

struct AnimationTreeCanvasViewState {
  float pan_x{60.0f};
  float pan_y{80.0f};
  float zoom{1.0f};
  float viewport_width{860.0f};
  float viewport_height{480.0f};
};

struct AnimationTreeGridMetrics {
  float minor_step_world{24.0f};
  float major_step_world{120.0f};
  float minor_step_screen{24.0f};
  float major_step_screen{120.0f};
  float offset_x{0.0f};
  float offset_y{0.0f};
  eastl::string minor_svg_commands;
  eastl::string major_svg_commands;
};

enum class AnimationTreeVisualNodeKind : uint8_t {
  Output = 0,
  StateMachine = 1,
  State = 2,
  BlendSpace1D = 3,
  BlendSpace2D = 4,
  Blend2 = 5,
  OneShot = 6,
  Add2 = 7,
  TimeSeek = 8,
  ClipPlay = 9,
  BlendPoint1D = 10,
  BlendPoint2D = 11,
};

enum class AnimationTreePortType : uint8_t {
  Pose = 0,
  Transition = 1,
  Clip = 2,
};

struct AnimationTreePortRef {
  eastl::string node_id;
  eastl::string port_name;
  bool is_output{false};
  AnimationTreePortType port_type{AnimationTreePortType::Pose};

  bool valid() const { return !node_id.empty() && !port_name.empty(); }
  bool operator==(const AnimationTreePortRef& rhs) const {
    return node_id == rhs.node_id && port_name == rhs.port_name &&
           is_output == rhs.is_output && port_type == rhs.port_type;
  }
};

struct AnimationTreeProjectedNode {
  eastl::string node_id;
  eastl::string display_title;
  eastl::string subtitle;
  eastl::string kind_badge;
  AnimationTreeVisualNodeKind kind{AnimationTreeVisualNodeKind::State};
  int point_index{-1};
  bool selected{false};
  bool is_start_state{false};
  bool can_drill_down{false};
  bool deletable{true};
  bool renamable{true};
  float world_x{0.0f};
  float world_y{0.0f};
  float screen_x{0.0f};
  float screen_y{0.0f};
  float screen_w{192.0f};
  float screen_h{76.0f};
  bool live_active{false};
  bool live_pulse{false};
  float live_progress{0.0f};
  eastl::string live_badge;
};

struct AnimationTreeProjectedPort {
  eastl::string node_id;
  eastl::string port_name;
  bool is_output{false};
  AnimationTreePortType port_type{AnimationTreePortType::Pose};
  bool connected{false};
  bool is_wire_source{false};
  bool is_compatible_target{false};
  float screen_x{0.0f};
  float screen_y{0.0f};
};

struct AnimationTreeProjectedEdge {
  int edge_index{-1};
  eastl::string from_node_id;
  eastl::string from_port;
  eastl::string to_node_id;
  eastl::string to_port;
  eastl::string label;
  eastl::string fade_badge;
  int priority{0};
  bool is_transition{false};
  bool selected{false};
  bool deletable{false};
  bool live_active_crossfade{false};
  float live_crossfade_progress{0.0f};
  bool live_from_captured_pose{false};
  float bbox_x{0.0f};
  float bbox_y{0.0f};
  float bbox_w{1.0f};
  float bbox_h{1.0f};
  float mid_x{0.0f};
  float mid_y{0.0f};
  eastl::string svg_commands;
  eastl::string arrow_svg_commands;
};

struct AnimationTreeProjectedBreadcrumb {
  int index{0};
  AnimationTreeSubGraphKind kind{AnimationTreeSubGraphKind::RootPipeline};
  eastl::string node_name;
  eastl::string label;
  bool active{false};
};

struct AnimationTreeBlendSpaceOverlay {
  bool visible{false};
  bool is_2d{false};
  eastl::string node_name;
  float min_x{0.0f};
  float max_x{1.0f};
  float min_y{-1.0f};
  float max_y{1.0f};
  float domain_screen_x{0.0f};
  float domain_screen_y{0.0f};
  float domain_screen_w{0.0f};
  float domain_screen_h{0.0f};
  bool has_live_cursor{false};
  float live_cursor_val_x{0.0f};
  float live_cursor_val_y{0.0f};
  float live_cursor_screen_x{0.0f};
  float live_cursor_screen_y{0.0f};
};

struct AnimationTreeCanvasLayout {
  AnimationTreeSubGraphKind sub_graph_kind{
      AnimationTreeSubGraphKind::RootPipeline};
  eastl::string sub_graph_node_name;
  eastl::vector<AnimationTreeProjectedNode> nodes;
  eastl::vector<AnimationTreeProjectedPort> ports;
  eastl::vector<AnimationTreeProjectedEdge> edges;
  eastl::vector<AnimationTreeProjectedBreadcrumb> breadcrumbs;
  AnimationTreeBlendSpaceOverlay blend_space_overlay;
};

enum class AnimationTreeSelectionKind : uint8_t {
  None = 0,
  Root = 1,
  StateMachine = 2,
  State = 3,
  Transition = 4,
  BlendSpace1D = 5,
  BlendSpace2D = 6,
  Blend2 = 7,
  OneShot = 8,
  Add2 = 9,
  TimeSeek = 10,
  BlendPoint1D = 11,
  BlendPoint2D = 12,
  Parameter = 13,
};

struct AnimationTreeSelection {
  AnimationTreeSelectionKind kind{AnimationTreeSelectionKind::None};
  eastl::string primary_id;
  int index{-1};

  bool operator==(const AnimationTreeSelection& rhs) const {
    return kind == rhs.kind && primary_id == rhs.primary_id &&
           index == rhs.index;
  }
  bool operator!=(const AnimationTreeSelection& rhs) const {
    return !(*this == rhs);
  }
};

struct AnimationTreeInspectorModel {
  AnimationTreeSelectionKind selection_kind{AnimationTreeSelectionKind::None};
  eastl::string selection_title;
  eastl::string selection_subtitle;
  bool renamable{false};
  bool deletable{false};
  eastl::string rename_value;

  bool is_dirty{false};
  bool can_undo{false};
  bool can_redo{false};
  eastl::string undo_label;
  eastl::string redo_label;

  // Root / pipeline summary
  eastl::string start_state;
  eastl::string base_node_summary;
  bool time_seek_explicit_elapse{false};

  // State
  eastl::string state_name;
  eastl::string state_kind;
  eastl::string state_target;
  bool is_start_state{false};

  // Transition
  int edge_index{-1};
  eastl::string from_state;
  eastl::string to_state;
  float fade_duration{0.0f};
  bool at_end{false};
  int priority{0};
  eastl::vector<AnimationTreeTopologyData::TransitionConditionDef> conditions;

  // BlendSpace1D / BlendSpace2D
  eastl::string node_name;
  float default_scalar{0.0f};
  float min_scalar{0.0f};
  float max_scalar{1.0f};
  float default_x{0.0f};
  float default_y{0.0f};
  float min_x{-1.0f};
  float max_x{1.0f};
  float min_y{-1.0f};
  float max_y{1.0f};
  eastl::vector<AnimationTreeTopologyData::BlendSpace1DPointDef> points_1d;
  eastl::vector<AnimationTreeTopologyData::BlendSpace2DPointDef> points_2d;

  // BlendPoint1D / BlendPoint2D
  eastl::string parent_node_name;
  int point_index{-1};
  eastl::string point_clip_name;
  float coord_x{0.0f};
  float coord_y{0.0f};

  // Blend2 / OneShot / Add2
  eastl::string clip_a;
  eastl::string clip_b;
  float amount{0.0f};
  eastl::string clip_name;
  bool bone_filter_enabled{false};
  eastl::string bone_filter_csv;

  // Quick dual-track summary for main InspectorPanel
  eastl::string quick_edit_label;
  eastl::string quick_edit_value;

  // Authored parameters (always populated)
  eastl::vector<AnimationTreeTopologyData::TreeParamDef> parameters;
};

enum class AnimationTreeLiveBindMode : uint8_t {
  FollowSelection = 0,
  PinnedTarget = 1,
};

/// Pure C++ device-free, Slint-free controller for Animation Visual Editor
/// Slice 2. Operates on an external AnimationTreeCanvasDocument without owning
/// it and never caches raw AnimationTree* pointers across frames.
class BLUNDER_CORE_API AnimationTreeEditorController final {
 public:
  static constexpr float k_min_zoom = 0.35f;
  static constexpr float k_max_zoom = 2.0f;
  static constexpr float k_zoom_wheel_step = 0.1f;
  static constexpr float k_default_pan_x = 60.0f;
  static constexpr float k_default_pan_y = 80.0f;
  static constexpr float k_node_width = 192.0f;
  static constexpr float k_node_height = 76.0f;
  static constexpr float k_point_node_width = 128.0f;
  static constexpr float k_point_node_height = 48.0f;

  static constexpr float k_bs1d_domain_x0 = 40.0f;
  static constexpr float k_bs1d_domain_y0 = 120.0f;
  static constexpr float k_bs1d_domain_x1 = 600.0f;
  static constexpr float k_bs1d_domain_y1 = 220.0f;

  static constexpr float k_bs2d_domain_x0 = 40.0f;
  static constexpr float k_bs2d_domain_y0 = 40.0f;
  static constexpr float k_bs2d_domain_x1 = 520.0f;
  static constexpr float k_bs2d_domain_y1 = 420.0f;

  explicit AnimationTreeEditorController(AnimationTreeCanvasDocument* doc = nullptr);

  void setDocument(AnimationTreeCanvasDocument* doc);
  AnimationTreeCanvasDocument* document() const { return m_doc; }

  uint64_t revision() const { return m_revision; }
  uint64_t liveRevision() const { return m_live_revision; }

  // ---- Viewport ----
  const AnimationTreeCanvasViewState& viewState() const { return m_view; }
  void setViewportSize(float width, float height);
  void panByScreenDelta(float dx, float dy);
  void worldToScreen(float wx, float wy, float& out_sx, float& out_sy) const;
  void screenToWorld(float sx, float sy, float& out_wx, float& out_wy) const;
  void zoomAtCursor(float wheel_delta, float cursor_sx, float cursor_sy);
  void fitToView();
  void resetView();
  AnimationTreeGridMetrics buildGridMetrics() const;

  // ---- Projection ----
  AnimationTreeCanvasLayout buildCanvasLayout() const;

  // ---- Document / Lifecycle ----
  bool createNewInMemoryDocument(const eastl::string& label = "Untitled");
  bool undo(AnimationTree* live_tree = nullptr);
  bool redo(AnimationTree* live_tree = nullptr);
  bool save(FileSystem& file_system);

  // ---- Selection ----
  const AnimationTreeSelection& selection() const { return m_selection; }
  void selectRoot();
  void selectNode(const eastl::string& node_id);
  void selectTransition(int edge_index);
  void selectParameter(const eastl::string& param_name);
  void clearSelection();
  void reconcileSelection();

  // ---- Drag Session ----
  bool isDragging() const { return m_drag_active; }
  bool beginNodeDrag(const eastl::string& node_id);
  bool updateNodeDragDelta(const eastl::string& node_id, float total_screen_dx,
                           float total_screen_dy);
  bool endNodeDrag(const eastl::string& node_id,
                   AnimationTree* live_tree = nullptr);
  void cancelNodeDrag();

  // ---- Port Wiring ----
  bool isWireActive() const { return m_wire_active; }
  const AnimationTreePortRef& wireSource() const { return m_wire_source; }
  void beginPortWire(const AnimationTreePortRef& source, float screen_x,
                     float screen_y);
  void updatePortWirePointer(float screen_x, float screen_y);
  bool canConnectPorts(const AnimationTreePortRef& a,
                       const AnimationTreePortRef& b,
                       eastl::string* out_reason = nullptr) const;
  bool completePortWire(const AnimationTreePortRef& target,
                        eastl::string* out_error = nullptr,
                        AnimationTree* live_tree = nullptr);
  void cancelPortWire();
  bool buildPendingWireSvg(float& out_x, float& out_y, float& out_w,
                           float& out_h, eastl::string& out_cmd) const;
  bool disconnectPort(const AnimationTreePortRef& port,
                      AnimationTree* live_tree = nullptr);

  // ---- Node / Edge / Breadcrumb CRUD ----
  bool createNodeInCurrentGraph(const eastl::string& kind, float world_x,
                                float world_y,
                                eastl::string* out_created_id = nullptr,
                                AnimationTree* live_tree = nullptr);
  bool deleteSelected(AnimationTree* live_tree = nullptr);
  bool deleteNode(const eastl::string& node_id,
                  AnimationTree* live_tree = nullptr);
  bool deleteSelectedEdge(AnimationTree* live_tree = nullptr);
  bool deleteTransition(size_t index, AnimationTree* live_tree = nullptr);
  bool renameSelectedNode(const eastl::string& new_name,
                          AnimationTree* live_tree = nullptr);
  bool renameNode(const eastl::string& old_name, const eastl::string& new_name,
                  AnimationTree* live_tree = nullptr);
  bool setSelectedStateAsStart(AnimationTree* live_tree = nullptr);
  bool setStartState(const eastl::string& state_name,
                     AnimationTree* live_tree = nullptr);
  bool onNodeDoubleClicked(const eastl::string& node_id);
  bool navigateUp();
  bool jumpToBreadcrumb(size_t index);

  // ---- Dual-Track Inspector ----
  AnimationTreeInspectorModel buildInspectorModel() const;
  bool inspectorApplyQuickEdit(const eastl::string& value,
                               AnimationTree* live_tree = nullptr);
  bool inspectorUpdateState(const eastl::string& state_name,
                            const eastl::string& kind,
                            const eastl::string& target,
                            AnimationTree* live_tree = nullptr);
  bool inspectorSetStartState(const eastl::string& state_name,
                              AnimationTree* live_tree = nullptr);
  bool inspectorSetTransitionFade(size_t idx, float fade,
                                  AnimationTree* live_tree = nullptr);
  bool inspectorSetTransitionAtEnd(size_t idx, bool at_end,
                                   AnimationTree* live_tree = nullptr);
  bool inspectorSetTransitionPriority(size_t idx, int priority,
                                      AnimationTree* live_tree = nullptr);
  bool inspectorAddTransitionCondition(
      size_t idx,
      const AnimationTreeTopologyData::TransitionConditionDef& cond,
      AnimationTree* live_tree = nullptr);
  bool inspectorUpdateTransitionCondition(
      size_t idx, size_t cond_idx,
      const AnimationTreeTopologyData::TransitionConditionDef& cond,
      AnimationTree* live_tree = nullptr);
  bool inspectorRemoveTransitionCondition(size_t idx, size_t cond_idx,
                                          AnimationTree* live_tree = nullptr);
  bool inspectorReorderTransition(size_t from_idx, size_t to_idx,
                                  AnimationTree* live_tree = nullptr);

  bool inspectorSetBlendSpace1DScalar(const eastl::string& name, float val,
                                      AnimationTree* live_tree = nullptr);
  bool inspectorSetBlendSpace1DRange(const eastl::string& name, float min_s,
                                     float max_s,
                                     AnimationTree* live_tree = nullptr);
  bool inspectorAddBlendSpace1DPoint(const eastl::string& name,
                                     const eastl::string& clip, float s,
                                     AnimationTree* live_tree = nullptr);
  bool inspectorUpdateBlendSpace1DPoint(const eastl::string& name,
                                        size_t pt_idx,
                                        const eastl::string& clip, float s,
                                        AnimationTree* live_tree = nullptr);
  bool inspectorRemoveBlendSpace1DPoint(const eastl::string& name,
                                        size_t pt_idx,
                                        AnimationTree* live_tree = nullptr);

  bool inspectorSetBlendSpace2DParam(const eastl::string& name, float x,
                                     float y,
                                     AnimationTree* live_tree = nullptr);
  bool inspectorSetBlendSpace2DRange(const eastl::string& name, float min_x,
                                     float max_x, float min_y, float max_y,
                                     AnimationTree* live_tree = nullptr);
  bool inspectorAddBlendSpace2DPoint(const eastl::string& name,
                                     const eastl::string& clip, float x,
                                     float y,
                                     AnimationTree* live_tree = nullptr);
  bool inspectorUpdateBlendSpace2DPoint(const eastl::string& name,
                                        size_t pt_idx,
                                        const eastl::string& clip, float x,
                                        float y,
                                        AnimationTree* live_tree = nullptr);
  bool inspectorRemoveBlendSpace2DPoint(const eastl::string& name,
                                        size_t pt_idx,
                                        AnimationTree* live_tree = nullptr);

  bool inspectorSetBlend2Clips(const eastl::string& name,
                               const eastl::string& clip_a,
                               const eastl::string& clip_b,
                               AnimationTree* live_tree = nullptr);
  bool inspectorSetBlend2Amount(const eastl::string& name, float amount,
                                AnimationTree* live_tree = nullptr);
  bool inspectorSetBlend2BoneFilterEnabled(const eastl::string& name,
                                           bool enabled,
                                           AnimationTree* live_tree = nullptr);
  bool inspectorSetBlend2BoneFilterCsv(const eastl::string& name,
                                       const eastl::string& csv,
                                       AnimationTree* live_tree = nullptr);

  bool inspectorSetOneShotClip(const eastl::string& clip,
                               AnimationTree* live_tree = nullptr);
  bool inspectorSetAdd2Clip(const eastl::string& clip,
                            AnimationTree* live_tree = nullptr);
  bool inspectorSetAdd2BoneFilterEnabled(bool enabled,
                                         AnimationTree* live_tree = nullptr);
  bool inspectorSetAdd2BoneFilterCsv(const eastl::string& csv,
                                     AnimationTree* live_tree = nullptr);
  bool inspectorSetTimeSeekExplicitElapse(bool enabled,
                                          AnimationTree* live_tree = nullptr);

  bool inspectorAddParam(const eastl::string& name, const eastl::string& kind,
                         AnimationTree* live_tree = nullptr);
  bool inspectorRemoveParam(const eastl::string& name,
                            AnimationTree* live_tree = nullptr);
  bool inspectorRenameParam(const eastl::string& old_name,
                            const eastl::string& new_name,
                            AnimationTree* live_tree = nullptr);
  bool inspectorSetParamType(const eastl::string& name,
                             const eastl::string& new_kind,
                             AnimationTree* live_tree = nullptr);
  bool inspectorSetParamBoolDefault(const eastl::string& name, bool val,
                                    AnimationTree* live_tree = nullptr);
  bool inspectorSetParamFloatDefault(const eastl::string& name, float val,
                                     AnimationTree* live_tree = nullptr);
  bool inspectorSetParamIntDefault(const eastl::string& name, int val,
                                   AnimationTree* live_tree = nullptr);

  bool inspectorReplaceTopologyYaml(const eastl::string& yaml,
                                    AnimationTree* live_tree = nullptr);

  // ---- Live Binding, Hot-Apply, & Scrubbing ----
  void setLiveBindMode(AnimationTreeLiveBindMode mode);
  AnimationTreeLiveBindMode liveBindMode() const { return m_live_bind_mode; }
  void pinLiveTarget(ObjectId entity_id, const eastl::string& entity_name);
  void unpinLiveTarget();
  ObjectId pinnedTargetId() const { return m_pinned_entity_id; }
  const eastl::string& pinnedTargetName() const { return m_pinned_entity_name; }

  void updateLiveSnapshot(AnimationTree* live_tree, ObjectId entity_id,
                          const eastl::string& entity_name);
  bool isLiveOnline() const { return m_live_snapshot.valid; }
  const AnimationTreeLiveSnapshot& liveSnapshot() const {
    return m_live_snapshot;
  }

  bool hotApplyToLiveTree(AnimationTree* live_tree);
  bool lastHotApplyOk() const { return m_last_hot_apply_ok; }
  const eastl::string& lastHotApplyStatus() const {
    return m_last_hot_apply_status;
  }

  bool scrubParamBool(AnimationTree* live_tree, const eastl::string& name,
                      bool value);
  bool scrubParamFloat(AnimationTree* live_tree, const eastl::string& name,
                       float value);
  bool scrubParamInt(AnimationTree* live_tree, const eastl::string& name,
                     int value);
  bool fireParamTrigger(AnimationTree* live_tree, const eastl::string& name);
  bool scrubBlendSpace1D(AnimationTree* live_tree,
                         const eastl::string& node_name, float scalar);
  bool scrubBlendSpace2D(AnimationTree* live_tree,
                         const eastl::string& node_name, float x, float y);
  bool scrubBlendSpaceCanvasPointer(AnimationTree* live_tree, float screen_x,
                                    float screen_y);
  bool scrubBlend2Amount(AnimationTree* live_tree,
                         const eastl::string& node_name, float amount);
  bool scrubAdd2Weight(AnimationTree* live_tree, float weight);
  bool fireOneShot(AnimationTree* live_tree, const eastl::string& clip_name);
  bool forceTravelState(AnimationTree* live_tree,
                        const eastl::string& state_name,
                        float fade_duration = 0.0f);

 private:
  void bumpRevision();
  void finishLiveScrub(AnimationTree* live_tree);
  void afterDocumentMutation(AnimationTree* live_tree);
  bool lookupWorldPosition(const eastl::string& node_id, float& out_wx,
                           float& out_wy) const;
  eastl::string makeUniqueName(const char* prefix) const;
  void projectRootPipeline(AnimationTreeCanvasLayout& out) const;
  void projectStateMachine(AnimationTreeCanvasLayout& out) const;
  void projectBlendSpace1D(AnimationTreeCanvasLayout& out,
                           const eastl::string& space_name) const;
  void projectBlendSpace2D(AnimationTreeCanvasLayout& out,
                           const eastl::string& space_name) const;
  void projectBlend2(AnimationTreeCanvasLayout& out,
                     const eastl::string& node_name) const;
  void emitEdgeGeometry(AnimationTreeProjectedEdge& edge, float x0, float y0,
                        float x3, float y3, float bow_offset) const;

  AnimationTreeCanvasDocument* m_doc{nullptr};
  AnimationTreeCanvasViewState m_view{};
  AnimationTreeSelection m_selection{AnimationTreeSelectionKind::Root, {}, -1};

  uint64_t m_revision{1};
  uint64_t m_live_revision{0};

  // Drag state
  bool m_drag_active{false};
  eastl::string m_drag_node_id;
  float m_drag_start_world_x{0.0f};
  float m_drag_start_world_y{0.0f};
  int m_drag_point_index{-1};

  // Wire state
  bool m_wire_active{false};
  AnimationTreePortRef m_wire_source;
  float m_wire_start_screen_x{0.0f};
  float m_wire_start_screen_y{0.0f};
  float m_wire_end_screen_x{0.0f};
  float m_wire_end_screen_y{0.0f};

  // Live binding & telemetry
  AnimationTreeLiveBindMode m_live_bind_mode{
      AnimationTreeLiveBindMode::FollowSelection};
  ObjectId m_pinned_entity_id{k_invalid_object_id};
  eastl::string m_pinned_entity_name;
  AnimationTreeLiveSnapshot m_live_snapshot{};
  bool m_last_hot_apply_ok{false};
  eastl::string m_last_hot_apply_status;
};

}  // namespace Blunder
