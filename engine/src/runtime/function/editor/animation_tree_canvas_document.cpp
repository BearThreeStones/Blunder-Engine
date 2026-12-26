#include "runtime/function/editor/animation_tree_canvas_document.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>

#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset/asset_yaml.h"

namespace Blunder {
namespace {

bool endsWithSuffix(const eastl::string& value, const char* suffix) {
  const size_t suffix_len = std::strlen(suffix);
  return value.size() >= suffix_len &&
         value.compare(value.size() - suffix_len, suffix_len, suffix) == 0;
}

std::filesystem::path resolveVirtualPath(FileSystem& file_system,
                                         const eastl::string& virtual_path) {
  if (virtual_path.compare(0, 7, "assets/") == 0) {
    return file_system.resolveAsset(
        std::filesystem::path(virtual_path.c_str() + 7));
  }
  if (virtual_path.compare(0, 10, "resources/") == 0) {
    return file_system.resolveResource(
        std::filesystem::path(virtual_path.c_str() + 10));
  }
  return file_system.resolve(std::filesystem::path(virtual_path.c_str()));
}

float clampUnit(float value) {
  if (!std::isfinite(value) || value <= 0.0f) {
    return 0.0f;
  }
  if (value >= 1.0f) {
    return 1.0f;
  }
  return value;
}

bool isValidStateKind(const eastl::string& kind) {
  return kind == "clip" || kind == "blendSpace1D" || kind == "blendSpace2D" ||
         kind == "blend2";
}

bool isValidParamKind(const eastl::string& kind) {
  return kind == "bool" || kind == "float" || kind == "int" ||
         kind == "trigger";
}

bool isValidCompareOp(const eastl::string& op) {
  return op == "eq" || op == "ne" || op == "lt" || op == "le" || op == "gt" ||
         op == "ge";
}

bool isValidConditionSource(const eastl::string& source) {
  return source == "treeParam" || source == "blendSpace1DScalar" ||
         source == "blendSpace2DX" || source == "blendSpace2DY" ||
         source == "add2Weight";
}

AnimationTreeTopologyData::BlendSpace1DDef* findBlend1D(
    AnimationTreeTopologyData& topology, const eastl::string& node_name) {
  for (AnimationTreeTopologyData::BlendSpace1DDef& space :
       topology.blend_spaces_1d) {
    if (space.node_name == node_name) {
      return &space;
    }
  }
  return nullptr;
}

const AnimationTreeTopologyData::BlendSpace1DDef* findBlend1D(
    const AnimationTreeTopologyData& topology, const eastl::string& node_name) {
  for (const AnimationTreeTopologyData::BlendSpace1DDef& space :
       topology.blend_spaces_1d) {
    if (space.node_name == node_name) {
      return &space;
    }
  }
  return nullptr;
}

AnimationTreeTopologyData::BlendSpace2DDef* findBlend2D(
    AnimationTreeTopologyData& topology, const eastl::string& node_name) {
  for (AnimationTreeTopologyData::BlendSpace2DDef& space :
       topology.blend_spaces_2d) {
    if (space.node_name == node_name) {
      return &space;
    }
  }
  return nullptr;
}

const AnimationTreeTopologyData::BlendSpace2DDef* findBlend2D(
    const AnimationTreeTopologyData& topology, const eastl::string& node_name) {
  for (const AnimationTreeTopologyData::BlendSpace2DDef& space :
       topology.blend_spaces_2d) {
    if (space.node_name == node_name) {
      return &space;
    }
  }
  return nullptr;
}

AnimationTreeTopologyData::Blend2Def* findBlend2(
    AnimationTreeTopologyData& topology, const eastl::string& node_name) {
  for (AnimationTreeTopologyData::Blend2Def& node : topology.blend2_nodes) {
    if (node.node_name == node_name) {
      return &node;
    }
  }
  return nullptr;
}

const AnimationTreeTopologyData::Blend2Def* findBlend2(
    const AnimationTreeTopologyData& topology, const eastl::string& node_name) {
  for (const AnimationTreeTopologyData::Blend2Def& node :
       topology.blend2_nodes) {
    if (node.node_name == node_name) {
      return &node;
    }
  }
  return nullptr;
}

AnimationTreeTopologyData::StateDef* findState(
    AnimationTreeTopologyData& topology, const eastl::string& state_name) {
  for (AnimationTreeTopologyData::StateDef& state : topology.states) {
    if (state.name == state_name) {
      return &state;
    }
  }
  return nullptr;
}

const AnimationTreeTopologyData::StateDef* findState(
    const AnimationTreeTopologyData& topology,
    const eastl::string& state_name) {
  for (const AnimationTreeTopologyData::StateDef& state : topology.states) {
    if (state.name == state_name) {
      return &state;
    }
  }
  return nullptr;
}

AnimationTreeTopologyData::TreeParamDef* findParam(
    AnimationTreeTopologyData& topology, const eastl::string& name) {
  for (AnimationTreeTopologyData::TreeParamDef& param : topology.tree_params) {
    if (param.name == name) {
      return &param;
    }
  }
  return nullptr;
}

eastl::vector<eastl::string> deduplicateAndSortBones(
    const eastl::vector<eastl::string>& bones) {
  eastl::vector<eastl::string> out;
  out.reserve(bones.size());
  for (const eastl::string& bone : bones) {
    if (!bone.empty()) {
      out.push_back(bone);
    }
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

void syncFlatFieldsFromConditions(
    AnimationTreeTopologyData::TransitionDef& edge) {
  if (!edge.conditions.empty()) {
    const AnimationTreeTopologyData::TransitionConditionDef& first =
        edge.conditions[0];
    edge.source = first.source;
    edge.param_name = first.param_name;
    edge.is_bool_predicate = first.is_bool_predicate;
    edge.op = first.op;
    edge.float_operand = first.float_operand;
    edge.bool_operand = first.bool_operand;
  } else {
    edge.source = "treeParam";
    edge.param_name.clear();
    edge.is_bool_predicate = false;
    edge.op = "eq";
    edge.float_operand = 0.0f;
    edge.bool_operand = true;
  }
}

bool normalizeCondition(
    AnimationTreeTopologyData::TransitionConditionDef& cond) {
  if (cond.source.empty()) {
    cond.source = "treeParam";
  }
  if (!isValidConditionSource(cond.source)) {
    return false;
  }
  if (cond.source != "add2Weight" && cond.param_name.empty()) {
    return false;
  }
  if (cond.op.empty()) {
    cond.op = "eq";
  }
  if (!isValidCompareOp(cond.op)) {
    return false;
  }
  if (cond.is_bool_predicate && cond.is_int_predicate) {
    cond.is_int_predicate = false;
  }
  return true;
}

bool normalizeTransition(AnimationTreeTopologyData::TransitionDef& edge,
                         const AnimationTreeTopologyData& topology) {
  if (edge.from_state.empty() || edge.to_state.empty()) {
    return false;
  }
  if (findState(topology, edge.from_state) == nullptr ||
      findState(topology, edge.to_state) == nullptr) {
    return false;
  }
  if (!std::isfinite(edge.fade_duration) || edge.fade_duration < 0.0f) {
    edge.fade_duration = 0.0f;
  }
  if (edge.source.empty()) {
    edge.source = "treeParam";
  }
  if (edge.op.empty()) {
    edge.op = "eq";
  }

  if (edge.conditions.empty() &&
      (!edge.param_name.empty() || edge.source == "add2Weight")) {
    AnimationTreeTopologyData::TransitionConditionDef cond;
    cond.source = edge.source;
    cond.param_name = edge.param_name;
    cond.is_bool_predicate = edge.is_bool_predicate;
    cond.op = edge.op;
    cond.float_operand = edge.float_operand;
    cond.bool_operand = edge.bool_operand;
    edge.conditions.push_back(eastl::move(cond));
  }

  for (AnimationTreeTopologyData::TransitionConditionDef& cond :
       edge.conditions) {
    if (!normalizeCondition(cond)) {
      return false;
    }
  }

  if (edge.conditions.empty() && !edge.at_end) {
    return false;
  }
  syncFlatFieldsFromConditions(edge);
  return true;
}

void ensureEdgeHasSyncedConditions(
    AnimationTreeTopologyData::TransitionDef& edge) {
  if (edge.conditions.empty() &&
      (!edge.param_name.empty() || edge.source == "add2Weight")) {
    AnimationTreeTopologyData::TransitionConditionDef cond;
    cond.source = edge.source;
    cond.param_name = edge.param_name;
    cond.is_bool_predicate = edge.is_bool_predicate;
    cond.op = edge.op;
    cond.float_operand = edge.float_operand;
    cond.bool_operand = edge.bool_operand;
    edge.conditions.push_back(eastl::move(cond));
  }
}

template <typename Predicate>
void pruneConditionsFromTransitions(
    eastl::vector<AnimationTreeTopologyData::TransitionDef>& transitions,
    Predicate should_remove) {
  for (size_t i = transitions.size(); i > 0; --i) {
    AnimationTreeTopologyData::TransitionDef& edge = transitions[i - 1];
    ensureEdgeHasSyncedConditions(edge);
    for (size_t c = edge.conditions.size(); c > 0; --c) {
      if (should_remove(edge.conditions[c - 1])) {
        edge.conditions.erase(edge.conditions.begin() +
                              static_cast<std::ptrdiff_t>(c - 1));
      }
    }
    if (edge.conditions.empty() && !edge.at_end) {
      transitions.erase(transitions.begin() +
                        static_cast<std::ptrdiff_t>(i - 1));
    } else {
      syncFlatFieldsFromConditions(edge);
    }
  }
}

void removeStatesReferencingBlendNode(AnimationTreeTopologyData& topology,
                                      const char* state_kind,
                                      const eastl::string& node_name) {
  for (size_t i = topology.states.size(); i > 0; --i) {
    const AnimationTreeTopologyData::StateDef& state = topology.states[i - 1];
    if (state.kind != state_kind || state.blend_space_node != node_name) {
      continue;
    }
    const eastl::string removed_name = state.name;
    topology.states.erase(topology.states.begin() +
                          static_cast<std::ptrdiff_t>(i - 1));
    for (size_t t = topology.transitions.size(); t > 0; --t) {
      const AnimationTreeTopologyData::TransitionDef& edge =
          topology.transitions[t - 1];
      if (edge.from_state == removed_name || edge.to_state == removed_name) {
        topology.transitions.erase(topology.transitions.begin() +
                                     static_cast<std::ptrdiff_t>(t - 1));
      }
    }
    if (topology.start_state == removed_name) {
      topology.start_state.clear();
    }
    for (size_t l = topology.canvas_layout.size(); l > 0; --l) {
      if (topology.canvas_layout[l - 1].node_id == removed_name) {
        topology.canvas_layout.erase(topology.canvas_layout.begin() +
                                       static_cast<std::ptrdiff_t>(l - 1));
      }
    }
  }
}

void syncTransitionConditionsForParamKind(
    eastl::vector<AnimationTreeTopologyData::TransitionDef>& transitions,
    const eastl::string& name, const eastl::string& new_kind) {
  const bool is_bool = (new_kind == "bool" || new_kind == "trigger");
  const bool is_int = (new_kind == "int");
  for (AnimationTreeTopologyData::TransitionDef& edge : transitions) {
    ensureEdgeHasSyncedConditions(edge);
    bool touched = false;
    for (AnimationTreeTopologyData::TransitionConditionDef& cond :
         edge.conditions) {
      if (cond.source == "treeParam" && cond.param_name == name) {
        cond.is_bool_predicate = is_bool;
        cond.is_int_predicate = is_int;
        touched = true;
      }
    }
    if (touched) {
      syncFlatFieldsFromConditions(edge);
    }
  }
}

}  // namespace

bool isAnimationTreeAssetDescriptorPath(const eastl::string& virtual_path) {
  return endsWithSuffix(virtual_path, ".animationtree.yaml");
}

bool AnimationTreeCanvasDocument::openFromYaml(
    const eastl::string& guid, const eastl::string& descriptor_path,
    const eastl::string& topology_path, const eastl::string& topology_yaml) {
  AnimationTreeTopologyData parsed;
  if (!AssetYaml::parseAnimationTreeTopologyData(topology_yaml, parsed)) {
    return false;
  }
  m_guid = guid;
  m_descriptor_path = descriptor_path;
  m_topology_path = topology_path;
  m_topology = eastl::move(parsed);
  m_open = true;
  m_history.clear();
  m_undo_cursor = 0;
  m_save_baseline = 0;
  m_dragging = false;
  m_drag_mutated = false;
  m_drag_label.clear();
  m_drag_before_topology = AnimationTreeTopologyData{};
  ++m_revision;
  resetBreadcrumbs();
  return true;
}

bool AnimationTreeCanvasDocument::openFromDescriptorPath(
    FileSystem& file_system, const eastl::string& descriptor_virtual_path) {
  if (!isAnimationTreeAssetDescriptorPath(descriptor_virtual_path)) {
    return false;
  }
  eastl::string descriptor_yaml;
  if (!file_system.readText(resolveVirtualPath(file_system, descriptor_virtual_path),
                            descriptor_yaml)) {
    return false;
  }
  AnimationTreeAssetDescriptor descriptor;
  if (!AssetYaml::parseAnimationTreeAssetDescriptor(descriptor_yaml,
                                                    descriptor) ||
      descriptor.guid.empty() || descriptor.source.empty()) {
    return false;
  }
  eastl::string topology_yaml;
  if (!file_system.readText(resolveVirtualPath(file_system, descriptor.source),
                            topology_yaml)) {
    return false;
  }
  return openFromYaml(descriptor.guid, descriptor_virtual_path, descriptor.source,
                      topology_yaml);
}

bool AnimationTreeCanvasDocument::openFromAssetGuid(
    FileSystem& file_system, const eastl::string& asset_guid,
    const eastl::string& descriptor_virtual_path) {
  if (asset_guid.empty()) {
    return false;
  }
  if (!openFromDescriptorPath(file_system, descriptor_virtual_path)) {
    return false;
  }
  if (m_guid != asset_guid) {
    close();
    return false;
  }
  return true;
}

void AnimationTreeCanvasDocument::close() {
  m_open = false;
  m_guid.clear();
  m_descriptor_path.clear();
  m_topology_path.clear();
  m_topology = AnimationTreeTopologyData{};
  m_history.clear();
  m_undo_cursor = 0;
  m_save_baseline = 0;
  m_dragging = false;
  m_drag_mutated = false;
  m_drag_label.clear();
  m_drag_before_topology = AnimationTreeTopologyData{};
  m_transaction_depth = 0;
  m_transaction_mutated = false;
  m_transaction_label.clear();
  m_transaction_before_topology = AnimationTreeTopologyData{};
  m_breadcrumbs.clear();
  ++m_revision;
}

// ============================================================================
// Undo / Redo & Coalesced Drag
// ============================================================================

eastl::string AnimationTreeCanvasDocument::undoLabel() const {
  if (!canUndo()) {
    return {};
  }
  return m_history[m_undo_cursor - 1].label;
}

eastl::string AnimationTreeCanvasDocument::redoLabel() const {
  if (!canRedo()) {
    return {};
  }
  return m_history[m_undo_cursor].label;
}

void AnimationTreeCanvasDocument::finalizePendingDrag() {
  if (m_dragging) {
    endDrag();
  }
}

bool AnimationTreeCanvasDocument::commitMutation(
    const eastl::string& label, const AnimationTreeTopologyData& before) {
  if (m_topology == before) {
    return false;
  }
  if (m_transaction_depth > 0) {
    m_transaction_mutated = true;
    ++m_revision;
    return true;
  }
  if (m_undo_cursor < m_history.size()) {
    m_history.erase(m_history.begin() + static_cast<std::ptrdiff_t>(m_undo_cursor),
                    m_history.end());
    if (m_save_baseline != k_invalid_save_baseline &&
        m_save_baseline > m_undo_cursor) {
      m_save_baseline = k_invalid_save_baseline;
    }
  }
  HistoryEntry entry;
  entry.label = label;
  entry.before = before;
  entry.after = m_topology;
  m_history.push_back(eastl::move(entry));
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
  ++m_revision;
  return true;
}

bool AnimationTreeCanvasDocument::undo() {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  if (m_undo_cursor == 0) {
    return false;
  }
  --m_undo_cursor;
  m_topology = m_history[m_undo_cursor].before;
  reconcileBreadcrumbs();
  ++m_revision;
  return true;
}

bool AnimationTreeCanvasDocument::redo() {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  if (m_undo_cursor >= m_history.size()) {
    return false;
  }
  m_topology = m_history[m_undo_cursor].after;
  ++m_undo_cursor;
  reconcileBreadcrumbs();
  ++m_revision;
  return true;
}

bool AnimationTreeCanvasDocument::beginDrag(const eastl::string& label) {
  if (!m_open) {
    return false;
  }
  if (m_dragging) {
    endDrag();
  }
  m_dragging = true;
  m_drag_mutated = false;
  m_drag_label = label.empty() ? eastl::string("Drag") : label;
  m_drag_before_topology = m_topology;
  return true;
}

bool AnimationTreeCanvasDocument::endDrag() {
  if (!m_dragging) {
    return false;
  }
  const bool mutated = m_drag_mutated;
  const eastl::string label = m_drag_label;
  const AnimationTreeTopologyData before = m_drag_before_topology;
  m_dragging = false;
  m_drag_mutated = false;
  m_drag_label.clear();
  m_drag_before_topology = AnimationTreeTopologyData{};
  if (!mutated) {
    return false;
  }
  return commitMutation(label, before);
}

void AnimationTreeCanvasDocument::cancelDrag() {
  if (!m_dragging) {
    return;
  }
  m_topology = m_drag_before_topology;
  m_dragging = false;
  m_drag_mutated = false;
  m_drag_label.clear();
  m_drag_before_topology = AnimationTreeTopologyData{};
  ++m_revision;
}

void AnimationTreeCanvasDocument::beginTransaction(const eastl::string& label) {
  if (!m_open) {
    return;
  }
  if (m_transaction_depth == 0) {
    finalizePendingDrag();
    m_transaction_mutated = false;
    m_transaction_label = label.empty() ? eastl::string("Edit") : label;
    m_transaction_before_topology = m_topology;
  }
  ++m_transaction_depth;
}

bool AnimationTreeCanvasDocument::endTransaction() {
  if (m_transaction_depth <= 0) {
    return false;
  }
  --m_transaction_depth;
  if (m_transaction_depth > 0) {
    return false;
  }
  const bool mutated = m_transaction_mutated;
  const eastl::string label = m_transaction_label;
  const AnimationTreeTopologyData before = m_transaction_before_topology;
  m_transaction_mutated = false;
  m_transaction_label.clear();
  m_transaction_before_topology = AnimationTreeTopologyData{};
  if (!mutated) {
    return false;
  }
  return commitMutation(label, before);
}

void AnimationTreeCanvasDocument::cancelTransaction() {
  if (m_transaction_depth <= 0) {
    return;
  }
  --m_transaction_depth;
  if (m_transaction_depth > 0) {
    return;
  }
  m_topology = m_transaction_before_topology;
  m_transaction_mutated = false;
  m_transaction_label.clear();
  m_transaction_before_topology = AnimationTreeTopologyData{};
  reconcileBreadcrumbs();
  ++m_revision;
}

// ============================================================================
// Breadcrumb Navigation
// ============================================================================

AnimationTreeBreadcrumbEntry
AnimationTreeCanvasDocument::currentBreadcrumb() const {
  if (!m_open || m_breadcrumbs.empty()) {
    return AnimationTreeBreadcrumbEntry{};
  }
  return m_breadcrumbs.back();
}

void AnimationTreeCanvasDocument::resetBreadcrumbs() {
  m_breadcrumbs.clear();
  if (!m_open) {
    return;
  }
  AnimationTreeBreadcrumbEntry root;
  root.kind = AnimationTreeSubGraphKind::RootPipeline;
  root.label = "Root";
  m_breadcrumbs.push_back(eastl::move(root));
}

bool AnimationTreeCanvasDocument::enterSubGraph(
    AnimationTreeSubGraphKind kind, const eastl::string& node_name) {
  if (!m_open) {
    return false;
  }
  if (m_breadcrumbs.empty()) {
    resetBreadcrumbs();
  }
  if (kind == AnimationTreeSubGraphKind::RootPipeline) {
    return jumpToBreadcrumb(0);
  }
  if (kind == AnimationTreeSubGraphKind::StateMachine) {
    for (size_t i = 0; i < m_breadcrumbs.size(); ++i) {
      if (m_breadcrumbs[i].kind == AnimationTreeSubGraphKind::StateMachine) {
        return jumpToBreadcrumb(i);
      }
    }
    if (m_breadcrumbs.back().kind != AnimationTreeSubGraphKind::RootPipeline) {
      m_breadcrumbs.resize(1);
    }
    AnimationTreeBreadcrumbEntry sm;
    sm.kind = AnimationTreeSubGraphKind::StateMachine;
    sm.label = "StateMachine";
    m_breadcrumbs.push_back(eastl::move(sm));
    return true;
  }

  bool exists = false;
  if (kind == AnimationTreeSubGraphKind::BlendSpace1D) {
    exists = findBlend1D(m_topology, node_name) != nullptr;
  } else if (kind == AnimationTreeSubGraphKind::BlendSpace2D) {
    exists = findBlend2D(m_topology, node_name) != nullptr;
  } else if (kind == AnimationTreeSubGraphKind::Blend2) {
    exists = findBlend2(m_topology, node_name) != nullptr;
  }
  if (!exists) {
    return false;
  }

  AnimationTreeBreadcrumbEntry target;
  target.kind = kind;
  target.node_name = node_name;
  target.label = node_name;

  for (size_t i = 0; i < m_breadcrumbs.size(); ++i) {
    if (m_breadcrumbs[i] == target) {
      return jumpToBreadcrumb(i);
    }
  }

  const AnimationTreeSubGraphKind top_kind = m_breadcrumbs.back().kind;
  if (top_kind == AnimationTreeSubGraphKind::RootPipeline ||
      top_kind == AnimationTreeSubGraphKind::StateMachine) {
    m_breadcrumbs.push_back(eastl::move(target));
  } else {
    m_breadcrumbs.back() = eastl::move(target);
  }
  return true;
}

bool AnimationTreeCanvasDocument::popBreadcrumb() {
  if (!m_open || m_breadcrumbs.size() <= 1) {
    return false;
  }
  m_breadcrumbs.pop_back();
  return true;
}

bool AnimationTreeCanvasDocument::jumpToBreadcrumb(size_t index) {
  if (!m_open || index >= m_breadcrumbs.size()) {
    return false;
  }
  m_breadcrumbs.resize(index + 1);
  return true;
}

void AnimationTreeCanvasDocument::reconcileBreadcrumbs() {
  if (!m_open) {
    m_breadcrumbs.clear();
    return;
  }
  if (m_breadcrumbs.empty()) {
    resetBreadcrumbs();
    return;
  }
  for (size_t i = 1; i < m_breadcrumbs.size(); ++i) {
    const AnimationTreeBreadcrumbEntry& entry = m_breadcrumbs[i];
    bool valid = true;
    if (entry.kind == AnimationTreeSubGraphKind::BlendSpace1D) {
      valid = findBlend1D(m_topology, entry.node_name) != nullptr;
    } else if (entry.kind == AnimationTreeSubGraphKind::BlendSpace2D) {
      valid = findBlend2D(m_topology, entry.node_name) != nullptr;
    } else if (entry.kind == AnimationTreeSubGraphKind::Blend2) {
      valid = findBlend2(m_topology, entry.node_name) != nullptr;
    }
    if (!valid) {
      m_breadcrumbs.resize(i);
      return;
    }
  }
}

void AnimationTreeCanvasDocument::renameBreadcrumbEntry(
    AnimationTreeSubGraphKind kind, const eastl::string& old_name,
    const eastl::string& new_name) {
  for (AnimationTreeBreadcrumbEntry& entry : m_breadcrumbs) {
    if (entry.kind == kind && entry.node_name == old_name) {
      entry.node_name = new_name;
      entry.label = new_name;
    }
  }
}

// ============================================================================
// Internal Layout Helpers
// ============================================================================

void AnimationTreeCanvasDocument::ensureNodePositionInternal(
    const eastl::string& node_id, float x, float y) {
  for (const AnimationTreeTopologyData::CanvasLayoutNodeDef& layout :
       m_topology.canvas_layout) {
    if (layout.node_id == node_id) {
      return;
    }
  }
  AnimationTreeTopologyData::CanvasLayoutNodeDef layout;
  layout.node_id = node_id;
  layout.x = x;
  layout.y = y;
  m_topology.canvas_layout.push_back(eastl::move(layout));
}

void AnimationTreeCanvasDocument::upsertNodePositionInternal(
    const eastl::string& node_id, float x, float y) {
  for (AnimationTreeTopologyData::CanvasLayoutNodeDef& layout :
       m_topology.canvas_layout) {
    if (layout.node_id == node_id) {
      layout.x = x;
      layout.y = y;
      return;
    }
  }
  AnimationTreeTopologyData::CanvasLayoutNodeDef layout;
  layout.node_id = node_id;
  layout.x = x;
  layout.y = y;
  m_topology.canvas_layout.push_back(eastl::move(layout));
}

void AnimationTreeCanvasDocument::removeNodePositionInternal(
    const eastl::string& node_id) {
  for (size_t i = m_topology.canvas_layout.size(); i > 0; --i) {
    if (m_topology.canvas_layout[i - 1].node_id == node_id) {
      m_topology.canvas_layout.erase(m_topology.canvas_layout.begin() +
                                     static_cast<std::ptrdiff_t>(i - 1));
    }
  }
}

void AnimationTreeCanvasDocument::renameNodePositionInternal(
    const eastl::string& old_id, const eastl::string& new_id) {
  if (old_id == new_id) {
    return;
  }
  bool has_old = false;
  for (const AnimationTreeTopologyData::CanvasLayoutNodeDef& layout :
       m_topology.canvas_layout) {
    if (layout.node_id == old_id) {
      has_old = true;
      break;
    }
  }
  if (!has_old) {
    return;
  }
  removeNodePositionInternal(new_id);
  bool renamed_first = false;
  for (size_t i = 0; i < m_topology.canvas_layout.size();) {
    if (m_topology.canvas_layout[i].node_id == old_id) {
      if (!renamed_first) {
        m_topology.canvas_layout[i].node_id = new_id;
        renamed_first = true;
        ++i;
      } else {
        m_topology.canvas_layout.erase(m_topology.canvas_layout.begin() +
                                       static_cast<std::ptrdiff_t>(i));
      }
    } else {
      ++i;
    }
  }
}

// ============================================================================
// Top-Level Pipeline Nodes & Base Selection
// ============================================================================

bool AnimationTreeCanvasDocument::setBaseBlendSpace1D(
    const eastl::string& node_name) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  if (findBlend1D(m_topology, node_name) == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.base_blend_space_node = node_name;
  m_topology.base_blend_space_2d_node.clear();
  m_topology.base_blend2_node.clear();
  commitMutation("Set Base BlendSpace1D", before);
  return true;
}

bool AnimationTreeCanvasDocument::setBaseBlendSpace2D(
    const eastl::string& node_name) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  if (findBlend2D(m_topology, node_name) == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.base_blend_space_2d_node = node_name;
  m_topology.base_blend_space_node.clear();
  m_topology.base_blend2_node.clear();
  commitMutation("Set Base BlendSpace2D", before);
  return true;
}

bool AnimationTreeCanvasDocument::setBaseBlend2(
    const eastl::string& node_name) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  if (findBlend2(m_topology, node_name) == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.base_blend2_node = node_name;
  m_topology.base_blend_space_node.clear();
  m_topology.base_blend_space_2d_node.clear();
  commitMutation("Set Base Blend2", before);
  return true;
}

bool AnimationTreeCanvasDocument::clearBaseNode() {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  if (m_topology.base_blend_space_node.empty() &&
      m_topology.base_blend_space_2d_node.empty() &&
      m_topology.base_blend2_node.empty()) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.base_blend_space_node.clear();
  m_topology.base_blend_space_2d_node.clear();
  m_topology.base_blend2_node.clear();
  commitMutation("Clear Base Node", before);
  return true;
}

bool AnimationTreeCanvasDocument::addBlend2(const eastl::string& node_name,
                                            const eastl::string& clip_a,
                                            const eastl::string& clip_b,
                                            float amount) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  if (findBlend2(m_topology, node_name) != nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  AnimationTreeTopologyData::Blend2Def node;
  node.node_name = node_name;
  node.clip_a = clip_a;
  node.clip_b = clip_b;
  node.amount = clampUnit(amount);
  m_topology.blend2_nodes.push_back(eastl::move(node));
  ensureNodePositionInternal(node_name, 0.0f, 0.0f);
  commitMutation("Add Blend2", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeBlend2(const eastl::string& node_name) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  size_t idx = m_topology.blend2_nodes.size();
  for (size_t i = 0; i < m_topology.blend2_nodes.size(); ++i) {
    if (m_topology.blend2_nodes[i].node_name == node_name) {
      idx = i;
      break;
    }
  }
  if (idx == m_topology.blend2_nodes.size()) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.blend2_nodes.erase(m_topology.blend2_nodes.begin() +
                                static_cast<std::ptrdiff_t>(idx));
  if (m_topology.base_blend2_node == node_name) {
    m_topology.base_blend2_node.clear();
  }
  removeStatesReferencingBlendNode(m_topology, "blend2", node_name);
  removeNodePositionInternal(node_name);
  reconcileBreadcrumbs();
  commitMutation("Remove Blend2", before);
  return true;
}

bool AnimationTreeCanvasDocument::renameBlend2(const eastl::string& old_name,
                                               const eastl::string& new_name) {
  if (!m_open || old_name.empty() || new_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::Blend2Def* node = findBlend2(m_topology, old_name);
  if (node == nullptr) {
    return false;
  }
  if (old_name == new_name) {
    return false;
  }
  if (findBlend2(m_topology, new_name) != nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  node->node_name = new_name;
  if (m_topology.base_blend2_node == old_name) {
    m_topology.base_blend2_node = new_name;
  }
  for (AnimationTreeTopologyData::StateDef& state : m_topology.states) {
    if (state.kind == "blend2" && state.blend_space_node == old_name) {
      state.blend_space_node = new_name;
    }
  }
  renameNodePositionInternal(old_name, new_name);
  renameBreadcrumbEntry(AnimationTreeSubGraphKind::Blend2, old_name, new_name);
  commitMutation("Rename Blend2", before);
  return true;
}

bool AnimationTreeCanvasDocument::setBlend2Clips(const eastl::string& node_name,
                                                 const eastl::string& clip_a,
                                                 const eastl::string& clip_b) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::Blend2Def* node =
      findBlend2(m_topology, node_name);
  if (node == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  node->clip_a = clip_a;
  node->clip_b = clip_b;
  commitMutation("Set Blend2 Clips", before);
  return true;
}

bool AnimationTreeCanvasDocument::setBlend2Amount(
    const eastl::string& node_name, float amount) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::Blend2Def* node =
      findBlend2(m_topology, node_name);
  if (node == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  node->amount = clampUnit(amount);
  commitMutation("Set Blend2 Amount", before);
  return true;
}

bool AnimationTreeCanvasDocument::setBlend2BoneFilterEnabled(
    const eastl::string& node_name, bool enabled) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::Blend2Def* node =
      findBlend2(m_topology, node_name);
  if (node == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  node->bone_filter_enabled = enabled;
  commitMutation("Toggle Blend2 Bone Filter", before);
  return true;
}

bool AnimationTreeCanvasDocument::addBlend2BoneFilterBone(
    const eastl::string& node_name, const eastl::string& bone) {
  if (!m_open || node_name.empty() || bone.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::Blend2Def* node =
      findBlend2(m_topology, node_name);
  if (node == nullptr) {
    return false;
  }
  for (const eastl::string& existing : node->bone_filter) {
    if (existing == bone) {
      return false;
    }
  }
  const AnimationTreeTopologyData before = m_topology;
  node->bone_filter.push_back(bone);
  std::sort(node->bone_filter.begin(), node->bone_filter.end());
  commitMutation("Add Blend2 Filter Bone", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeBlend2BoneFilterBone(
    const eastl::string& node_name, const eastl::string& bone) {
  if (!m_open || node_name.empty() || bone.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::Blend2Def* node =
      findBlend2(m_topology, node_name);
  if (node == nullptr) {
    return false;
  }
  for (size_t i = 0; i < node->bone_filter.size(); ++i) {
    if (node->bone_filter[i] == bone) {
      const AnimationTreeTopologyData before = m_topology;
      node->bone_filter.erase(node->bone_filter.begin() +
                              static_cast<std::ptrdiff_t>(i));
      commitMutation("Remove Blend2 Filter Bone", before);
      return true;
    }
  }
  return false;
}

bool AnimationTreeCanvasDocument::setBlend2BoneFilter(
    const eastl::string& node_name,
    const eastl::vector<eastl::string>& bones) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::Blend2Def* node =
      findBlend2(m_topology, node_name);
  if (node == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  node->bone_filter = deduplicateAndSortBones(bones);
  commitMutation("Set Blend2 Bone Filter", before);
  return true;
}

bool AnimationTreeCanvasDocument::clearBlend2BoneFilter(
    const eastl::string& node_name) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::Blend2Def* node =
      findBlend2(m_topology, node_name);
  if (node == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  node->bone_filter.clear();
  commitMutation("Clear Blend2 Bone Filter", before);
  return true;
}

bool AnimationTreeCanvasDocument::setOneShotClip(
    const eastl::string& clip_name) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.oneshot_clip = clip_name;
  if (!clip_name.empty()) {
    ensureNodePositionInternal("OneShot", 0.0f, 0.0f);
  }
  commitMutation("Set OneShot Clip", before);
  return true;
}

bool AnimationTreeCanvasDocument::clearOneShotClip() {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.oneshot_clip.clear();
  commitMutation("Clear OneShot Clip", before);
  return true;
}

bool AnimationTreeCanvasDocument::setAdd2Clip(const eastl::string& clip_name) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.add2_clip = clip_name;
  if (!clip_name.empty()) {
    ensureNodePositionInternal("Add2", 0.0f, 0.0f);
  }
  commitMutation("Set Add2 Clip", before);
  return true;
}

bool AnimationTreeCanvasDocument::clearAdd2Clip() {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.add2_clip.clear();
  commitMutation("Clear Add2 Clip", before);
  return true;
}

bool AnimationTreeCanvasDocument::setAdd2BoneFilterEnabled(bool enabled) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.add2_bone_filter_enabled = enabled;
  commitMutation("Toggle Add2 Bone Filter", before);
  return true;
}

bool AnimationTreeCanvasDocument::addAdd2BoneFilterBone(
    const eastl::string& bone) {
  if (!m_open || bone.empty()) {
    return false;
  }
  finalizePendingDrag();
  for (const eastl::string& existing : m_topology.add2_bone_filter) {
    if (existing == bone) {
      return false;
    }
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.add2_bone_filter.push_back(bone);
  std::sort(m_topology.add2_bone_filter.begin(),
            m_topology.add2_bone_filter.end());
  commitMutation("Add Add2 Filter Bone", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeAdd2BoneFilterBone(
    const eastl::string& bone) {
  if (!m_open || bone.empty()) {
    return false;
  }
  finalizePendingDrag();
  for (size_t i = 0; i < m_topology.add2_bone_filter.size(); ++i) {
    if (m_topology.add2_bone_filter[i] == bone) {
      const AnimationTreeTopologyData before = m_topology;
      m_topology.add2_bone_filter.erase(m_topology.add2_bone_filter.begin() +
                                        static_cast<std::ptrdiff_t>(i));
      commitMutation("Remove Add2 Filter Bone", before);
      return true;
    }
  }
  return false;
}

bool AnimationTreeCanvasDocument::setAdd2BoneFilter(
    const eastl::vector<eastl::string>& bones) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.add2_bone_filter = deduplicateAndSortBones(bones);
  commitMutation("Set Add2 Bone Filter", before);
  return true;
}

bool AnimationTreeCanvasDocument::clearAdd2BoneFilter() {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.add2_bone_filter.clear();
  commitMutation("Clear Add2 Bone Filter", before);
  return true;
}

bool AnimationTreeCanvasDocument::setTimeSeekExplicitElapse(bool enabled) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.time_seek_explicit_elapse = enabled;
  commitMutation("Set TimeSeek Explicit Elapse", before);
  return true;
}

bool AnimationTreeCanvasDocument::setNodePosition(const eastl::string& node_id,
                                                  float x, float y) {
  if (!m_open || node_id.empty()) {
    return false;
  }
  if (m_dragging) {
    upsertNodePositionInternal(node_id, x, y);
    m_drag_mutated = true;
    ++m_revision;
    return true;
  }
  const AnimationTreeTopologyData before = m_topology;
  upsertNodePositionInternal(node_id, x, y);
  commitMutation("Move Node", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeNodePosition(
    const eastl::string& node_id) {
  if (!m_open || node_id.empty()) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  removeNodePositionInternal(node_id);
  return commitMutation("Remove Node Layout", before);
}

// ============================================================================
// StateMachine Sub-Graph
// ============================================================================

bool AnimationTreeCanvasDocument::addState(
    const eastl::string& state_name, const eastl::string& kind,
    const eastl::string& clip_or_blend_node) {
  if (!m_open || state_name.empty() || !isValidStateKind(kind)) {
    return false;
  }
  finalizePendingDrag();
  if (findState(m_topology, state_name) != nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  AnimationTreeTopologyData::StateDef state;
  state.name = state_name;
  state.kind = kind;
  if (kind == "clip") {
    state.clip_name = clip_or_blend_node;
  } else {
    state.blend_space_node = clip_or_blend_node;
  }
  m_topology.states.push_back(eastl::move(state));
  ensureNodePositionInternal(state_name, 0.0f, 0.0f);
  commitMutation("Add State", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeState(const eastl::string& state_name) {
  if (!m_open || state_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  size_t idx = m_topology.states.size();
  for (size_t i = 0; i < m_topology.states.size(); ++i) {
    if (m_topology.states[i].name == state_name) {
      idx = i;
      break;
    }
  }
  if (idx == m_topology.states.size()) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.states.erase(m_topology.states.begin() +
                          static_cast<std::ptrdiff_t>(idx));
  for (size_t i = m_topology.transitions.size(); i > 0; --i) {
    const AnimationTreeTopologyData::TransitionDef& edge =
        m_topology.transitions[i - 1];
    if (edge.from_state == state_name || edge.to_state == state_name) {
      m_topology.transitions.erase(m_topology.transitions.begin() +
                                   static_cast<std::ptrdiff_t>(i - 1));
    }
  }
  if (m_topology.start_state == state_name) {
    m_topology.start_state.clear();
  }
  removeNodePositionInternal(state_name);
  commitMutation("Remove State", before);
  return true;
}

bool AnimationTreeCanvasDocument::renameState(const eastl::string& old_name,
                                              const eastl::string& new_name) {
  if (!m_open || old_name.empty() || new_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::StateDef* state = findState(m_topology, old_name);
  if (state == nullptr || old_name == new_name ||
      findState(m_topology, new_name) != nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  state->name = new_name;
  for (AnimationTreeTopologyData::TransitionDef& edge :
       m_topology.transitions) {
    if (edge.from_state == old_name) {
      edge.from_state = new_name;
    }
    if (edge.to_state == old_name) {
      edge.to_state = new_name;
    }
  }
  if (m_topology.start_state == old_name) {
    m_topology.start_state = new_name;
  }
  renameNodePositionInternal(old_name, new_name);
  commitMutation("Rename State", before);
  return true;
}

bool AnimationTreeCanvasDocument::updateState(
    const eastl::string& state_name, const eastl::string& kind,
    const eastl::string& clip_or_blend_node) {
  if (!m_open || state_name.empty() || !isValidStateKind(kind)) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::StateDef* state =
      findState(m_topology, state_name);
  if (state == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  state->kind = kind;
  if (kind == "clip") {
    state->clip_name = clip_or_blend_node;
    state->blend_space_node.clear();
  } else {
    state->blend_space_node = clip_or_blend_node;
    state->clip_name.clear();
  }
  commitMutation("Update State", before);
  return true;
}

bool AnimationTreeCanvasDocument::setStartState(
    const eastl::string& state_name) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  if (!state_name.empty() && findState(m_topology, state_name) == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.start_state = state_name;
  commitMutation("Set Start State", before);
  return true;
}

bool AnimationTreeCanvasDocument::addTransition(
    const AnimationTreeTopologyData::TransitionDef& edge) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TransitionDef normalized = edge;
  if (!normalizeTransition(normalized, m_topology)) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.transitions.push_back(eastl::move(normalized));
  commitMutation("Add Transition", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeTransition(size_t index) {
  if (!m_open || index >= m_topology.transitions.size()) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.transitions.erase(m_topology.transitions.begin() +
                               static_cast<std::ptrdiff_t>(index));
  commitMutation("Remove Transition", before);
  return true;
}

bool AnimationTreeCanvasDocument::updateTransition(
    size_t index, const AnimationTreeTopologyData::TransitionDef& edge) {
  if (!m_open || index >= m_topology.transitions.size()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TransitionDef normalized = edge;
  if (!normalizeTransition(normalized, m_topology)) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.transitions[index] = eastl::move(normalized);
  commitMutation("Update Transition", before);
  return true;
}

bool AnimationTreeCanvasDocument::reorderTransition(size_t from_index,
                                                    size_t to_index) {
  if (!m_open || from_index >= m_topology.transitions.size() ||
      to_index >= m_topology.transitions.size()) {
    return false;
  }
  if (from_index == to_index) {
    return true;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  AnimationTreeTopologyData::TransitionDef moved =
      m_topology.transitions[from_index];
  m_topology.transitions.erase(m_topology.transitions.begin() +
                               static_cast<std::ptrdiff_t>(from_index));
  m_topology.transitions.insert(
      m_topology.transitions.begin() + static_cast<std::ptrdiff_t>(to_index),
      eastl::move(moved));
  commitMutation("Reorder Transition", before);
  return true;
}

bool AnimationTreeCanvasDocument::setTransitionFadeDuration(
    size_t index, float fade_duration) {
  if (!m_open || index >= m_topology.transitions.size()) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.transitions[index].fade_duration =
      (!std::isfinite(fade_duration) || fade_duration < 0.0f)
          ? 0.0f
          : fade_duration;
  commitMutation("Set Transition Fade", before);
  return true;
}

bool AnimationTreeCanvasDocument::setTransitionAtEnd(size_t index,
                                                     bool at_end) {
  if (!m_open || index >= m_topology.transitions.size()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TransitionDef& edge =
      m_topology.transitions[index];
  if (!at_end && edge.conditions.empty() && edge.param_name.empty() &&
      edge.source != "add2Weight") {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  edge.at_end = at_end;
  commitMutation("Set Transition At-End", before);
  return true;
}

bool AnimationTreeCanvasDocument::setTransitionPriority(size_t index,
                                                        int priority) {
  if (!m_open || index >= m_topology.transitions.size()) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  m_topology.transitions[index].priority = priority;
  commitMutation("Set Transition Priority", before);
  return true;
}

bool AnimationTreeCanvasDocument::addTransitionCondition(
    size_t edge_index,
    const AnimationTreeTopologyData::TransitionConditionDef& cond) {
  if (!m_open || edge_index >= m_topology.transitions.size()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TransitionConditionDef normalized = cond;
  if (!normalizeCondition(normalized)) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  AnimationTreeTopologyData::TransitionDef& edge =
      m_topology.transitions[edge_index];
  ensureEdgeHasSyncedConditions(edge);
  edge.conditions.push_back(eastl::move(normalized));
  syncFlatFieldsFromConditions(edge);
  commitMutation("Add Transition Condition", before);
  return true;
}

bool AnimationTreeCanvasDocument::updateTransitionCondition(
    size_t edge_index, size_t cond_index,
    const AnimationTreeTopologyData::TransitionConditionDef& cond) {
  if (!m_open || edge_index >= m_topology.transitions.size()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TransitionDef& edge =
      m_topology.transitions[edge_index];
  ensureEdgeHasSyncedConditions(edge);
  if (cond_index >= edge.conditions.size()) {
    return false;
  }
  AnimationTreeTopologyData::TransitionConditionDef normalized = cond;
  if (!normalizeCondition(normalized)) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  edge.conditions[cond_index] = eastl::move(normalized);
  if (cond_index == 0) {
    syncFlatFieldsFromConditions(edge);
  }
  commitMutation("Update Transition Condition", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeTransitionCondition(size_t edge_index,
                                                            size_t cond_index) {
  if (!m_open || edge_index >= m_topology.transitions.size()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TransitionDef& edge =
      m_topology.transitions[edge_index];
  ensureEdgeHasSyncedConditions(edge);
  if (cond_index >= edge.conditions.size()) {
    return false;
  }
  if (edge.conditions.size() == 1 && !edge.at_end) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  edge.conditions.erase(edge.conditions.begin() +
                        static_cast<std::ptrdiff_t>(cond_index));
  syncFlatFieldsFromConditions(edge);
  commitMutation("Remove Transition Condition", before);
  return true;
}

// ============================================================================
// BlendSpace1D Sub-Graph
// ============================================================================

bool AnimationTreeCanvasDocument::addBlendSpace1D(
    const eastl::string& node_name) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  if (findBlend1D(m_topology, node_name) != nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  AnimationTreeTopologyData::BlendSpace1DDef space;
  space.node_name = node_name;
  m_topology.blend_spaces_1d.push_back(eastl::move(space));
  ensureNodePositionInternal(node_name, 0.0f, 0.0f);
  commitMutation("Add BlendSpace1D", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeBlendSpace1D(
    const eastl::string& node_name) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  size_t idx = m_topology.blend_spaces_1d.size();
  for (size_t i = 0; i < m_topology.blend_spaces_1d.size(); ++i) {
    if (m_topology.blend_spaces_1d[i].node_name == node_name) {
      idx = i;
      break;
    }
  }
  if (idx == m_topology.blend_spaces_1d.size()) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.blend_spaces_1d.erase(m_topology.blend_spaces_1d.begin() +
                                   static_cast<std::ptrdiff_t>(idx));
  if (m_topology.base_blend_space_node == node_name) {
    m_topology.base_blend_space_node.clear();
  }
  removeStatesReferencingBlendNode(m_topology, "blendSpace1D", node_name);
  pruneConditionsFromTransitions(
      m_topology.transitions,
      [&](const AnimationTreeTopologyData::TransitionConditionDef& cond) {
        return cond.source == "blendSpace1DScalar" &&
               cond.param_name == node_name;
      });
  removeNodePositionInternal(node_name);
  reconcileBreadcrumbs();
  commitMutation("Remove BlendSpace1D", before);
  return true;
}

bool AnimationTreeCanvasDocument::renameBlendSpace1D(
    const eastl::string& old_name, const eastl::string& new_name) {
  if (!m_open || old_name.empty() || new_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace1DDef* space =
      findBlend1D(m_topology, old_name);
  if (space == nullptr || old_name == new_name ||
      findBlend1D(m_topology, new_name) != nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->node_name = new_name;
  if (m_topology.base_blend_space_node == old_name) {
    m_topology.base_blend_space_node = new_name;
  }
  for (AnimationTreeTopologyData::StateDef& state : m_topology.states) {
    if (state.kind == "blendSpace1D" && state.blend_space_node == old_name) {
      state.blend_space_node = new_name;
    }
  }
  for (AnimationTreeTopologyData::TransitionDef& edge :
       m_topology.transitions) {
    ensureEdgeHasSyncedConditions(edge);
    bool touched = false;
    for (AnimationTreeTopologyData::TransitionConditionDef& cond :
         edge.conditions) {
      if (cond.source == "blendSpace1DScalar" && cond.param_name == old_name) {
        cond.param_name = new_name;
        touched = true;
      }
    }
    if (touched) {
      syncFlatFieldsFromConditions(edge);
    }
  }
  renameNodePositionInternal(old_name, new_name);
  renameBreadcrumbEntry(AnimationTreeSubGraphKind::BlendSpace1D, old_name,
                        new_name);
  commitMutation("Rename BlendSpace1D", before);
  return true;
}

bool AnimationTreeCanvasDocument::setBlendSpace1DScalar(
    const eastl::string& node_name, float scalar) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace1DDef* space =
      findBlend1D(m_topology, node_name);
  if (space == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->scalar = scalar;
  commitMutation("Set BlendSpace1D Scalar", before);
  return true;
}

bool AnimationTreeCanvasDocument::setBlendSpace1DRange(
    const eastl::string& node_name, float min_scalar, float max_scalar) {
  if (!m_open || node_name.empty() || !(min_scalar < max_scalar)) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace1DDef* space =
      findBlend1D(m_topology, node_name);
  if (space == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->min_scalar = min_scalar;
  space->max_scalar = max_scalar;
  commitMutation("Set BlendSpace1D Range", before);
  return true;
}

bool AnimationTreeCanvasDocument::addBlendSpace1DPoint(
    const eastl::string& node_name, const eastl::string& clip_name,
    float scalar) {
  if (!m_open || clip_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace1DDef* space =
      findBlend1D(m_topology, node_name);
  if (space == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  AnimationTreeTopologyData::BlendSpace1DPointDef point;
  point.clip_name = clip_name;
  point.scalar = scalar;
  space->points.push_back(eastl::move(point));
  commitMutation("Add BlendSpace1D Point", before);
  return true;
}

bool AnimationTreeCanvasDocument::updateBlendSpace1DPoint(
    const eastl::string& node_name, size_t point_index,
    const eastl::string& clip_name, float scalar) {
  if (!m_open || clip_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace1DDef* space =
      findBlend1D(m_topology, node_name);
  if (space == nullptr || point_index >= space->points.size()) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->points[point_index].clip_name = clip_name;
  space->points[point_index].scalar = scalar;
  commitMutation("Update BlendSpace1D Point", before);
  return true;
}

bool AnimationTreeCanvasDocument::moveBlendSpace1DPoint(
    const eastl::string& node_name, size_t point_index, float scalar) {
  if (!m_open) {
    return false;
  }
  AnimationTreeTopologyData::BlendSpace1DDef* space =
      findBlend1D(m_topology, node_name);
  if (space == nullptr || point_index >= space->points.size()) {
    return false;
  }
  if (m_dragging) {
    space->points[point_index].scalar = scalar;
    m_drag_mutated = true;
    ++m_revision;
    return true;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->points[point_index].scalar = scalar;
  commitMutation("Move BlendSpace1D Point", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeBlendSpace1DPoint(
    const eastl::string& node_name, size_t point_index) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace1DDef* space =
      findBlend1D(m_topology, node_name);
  if (space == nullptr || point_index >= space->points.size()) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->points.erase(space->points.begin() +
                      static_cast<std::ptrdiff_t>(point_index));
  commitMutation("Remove BlendSpace1D Point", before);
  return true;
}

// ============================================================================
// BlendSpace2D Sub-Graph
// ============================================================================

bool AnimationTreeCanvasDocument::addBlendSpace2D(
    const eastl::string& node_name) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  if (findBlend2D(m_topology, node_name) != nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  AnimationTreeTopologyData::BlendSpace2DDef space;
  space.node_name = node_name;
  m_topology.blend_spaces_2d.push_back(eastl::move(space));
  ensureNodePositionInternal(node_name, 0.0f, 0.0f);
  commitMutation("Add BlendSpace2D", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeBlendSpace2D(
    const eastl::string& node_name) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  size_t idx = m_topology.blend_spaces_2d.size();
  for (size_t i = 0; i < m_topology.blend_spaces_2d.size(); ++i) {
    if (m_topology.blend_spaces_2d[i].node_name == node_name) {
      idx = i;
      break;
    }
  }
  if (idx == m_topology.blend_spaces_2d.size()) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.blend_spaces_2d.erase(m_topology.blend_spaces_2d.begin() +
                                   static_cast<std::ptrdiff_t>(idx));
  if (m_topology.base_blend_space_2d_node == node_name) {
    m_topology.base_blend_space_2d_node.clear();
  }
  removeStatesReferencingBlendNode(m_topology, "blendSpace2D", node_name);
  pruneConditionsFromTransitions(
      m_topology.transitions,
      [&](const AnimationTreeTopologyData::TransitionConditionDef& cond) {
        return (cond.source == "blendSpace2DX" ||
                cond.source == "blendSpace2DY") &&
               cond.param_name == node_name;
      });
  removeNodePositionInternal(node_name);
  reconcileBreadcrumbs();
  commitMutation("Remove BlendSpace2D", before);
  return true;
}

bool AnimationTreeCanvasDocument::renameBlendSpace2D(
    const eastl::string& old_name, const eastl::string& new_name) {
  if (!m_open || old_name.empty() || new_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace2DDef* space =
      findBlend2D(m_topology, old_name);
  if (space == nullptr || old_name == new_name ||
      findBlend2D(m_topology, new_name) != nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->node_name = new_name;
  if (m_topology.base_blend_space_2d_node == old_name) {
    m_topology.base_blend_space_2d_node = new_name;
  }
  for (AnimationTreeTopologyData::StateDef& state : m_topology.states) {
    if (state.kind == "blendSpace2D" && state.blend_space_node == old_name) {
      state.blend_space_node = new_name;
    }
  }
  for (AnimationTreeTopologyData::TransitionDef& edge :
       m_topology.transitions) {
    ensureEdgeHasSyncedConditions(edge);
    bool touched = false;
    for (AnimationTreeTopologyData::TransitionConditionDef& cond :
         edge.conditions) {
      if ((cond.source == "blendSpace2DX" || cond.source == "blendSpace2DY") &&
          cond.param_name == old_name) {
        cond.param_name = new_name;
        touched = true;
      }
    }
    if (touched) {
      syncFlatFieldsFromConditions(edge);
    }
  }
  renameNodePositionInternal(old_name, new_name);
  renameBreadcrumbEntry(AnimationTreeSubGraphKind::BlendSpace2D, old_name,
                        new_name);
  commitMutation("Rename BlendSpace2D", before);
  return true;
}

bool AnimationTreeCanvasDocument::setBlendSpace2DParam(
    const eastl::string& node_name, float x, float y) {
  if (!m_open || node_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace2DDef* space =
      findBlend2D(m_topology, node_name);
  if (space == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->x = x;
  space->y = y;
  commitMutation("Set BlendSpace2D Param", before);
  return true;
}

bool AnimationTreeCanvasDocument::setBlendSpace2DRange(
    const eastl::string& node_name, float min_x, float max_x, float min_y,
    float max_y) {
  if (!m_open || node_name.empty() || !(min_x < max_x && min_y < max_y)) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace2DDef* space =
      findBlend2D(m_topology, node_name);
  if (space == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->min_x = min_x;
  space->max_x = max_x;
  space->min_y = min_y;
  space->max_y = max_y;
  commitMutation("Set BlendSpace2D Range", before);
  return true;
}

bool AnimationTreeCanvasDocument::addBlendSpace2DPoint(
    const eastl::string& node_name, const eastl::string& clip_name, float x,
    float y) {
  if (!m_open || clip_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace2DDef* space =
      findBlend2D(m_topology, node_name);
  if (space == nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  AnimationTreeTopologyData::BlendSpace2DPointDef point;
  point.clip_name = clip_name;
  point.x = x;
  point.y = y;
  space->points.push_back(eastl::move(point));
  commitMutation("Add BlendSpace2D Point", before);
  return true;
}

bool AnimationTreeCanvasDocument::updateBlendSpace2DPoint(
    const eastl::string& node_name, size_t point_index,
    const eastl::string& clip_name, float x, float y) {
  if (!m_open || clip_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace2DDef* space =
      findBlend2D(m_topology, node_name);
  if (space == nullptr || point_index >= space->points.size()) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->points[point_index].clip_name = clip_name;
  space->points[point_index].x = x;
  space->points[point_index].y = y;
  commitMutation("Update BlendSpace2D Point", before);
  return true;
}

bool AnimationTreeCanvasDocument::moveBlendSpace2DPoint(
    const eastl::string& node_name, size_t point_index, float x, float y) {
  if (!m_open) {
    return false;
  }
  AnimationTreeTopologyData::BlendSpace2DDef* space =
      findBlend2D(m_topology, node_name);
  if (space == nullptr || point_index >= space->points.size()) {
    return false;
  }
  if (m_dragging) {
    space->points[point_index].x = x;
    space->points[point_index].y = y;
    m_drag_mutated = true;
    ++m_revision;
    return true;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->points[point_index].x = x;
  space->points[point_index].y = y;
  commitMutation("Move BlendSpace2D Point", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeBlendSpace2DPoint(
    const eastl::string& node_name, size_t point_index) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::BlendSpace2DDef* space =
      findBlend2D(m_topology, node_name);
  if (space == nullptr || point_index >= space->points.size()) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  space->points.erase(space->points.begin() +
                      static_cast<std::ptrdiff_t>(point_index));
  commitMutation("Remove BlendSpace2D Point", before);
  return true;
}

// ============================================================================
// Parameter Table (bool, float, int, trigger)
// ============================================================================

bool AnimationTreeCanvasDocument::declareTreeParamBool(
    const eastl::string& name, bool default_value) {
  if (!m_open || name.empty()) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  if (AnimationTreeTopologyData::TreeParamDef* existing =
          findParam(m_topology, name)) {
    const bool kind_changed = (existing->kind != "bool");
    existing->kind = "bool";
    existing->bool_default = default_value;
    existing->float_default = 0.0f;
    existing->int_default = 0;
    if (kind_changed) {
      syncTransitionConditionsForParamKind(m_topology.transitions, name,
                                           "bool");
    }
  } else {
    AnimationTreeTopologyData::TreeParamDef param;
    param.name = name;
    param.kind = "bool";
    param.bool_default = default_value;
    m_topology.tree_params.push_back(eastl::move(param));
  }
  commitMutation("Declare Bool Param", before);
  return true;
}

bool AnimationTreeCanvasDocument::declareTreeParamFloat(
    const eastl::string& name, float default_value) {
  if (!m_open || name.empty()) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  if (AnimationTreeTopologyData::TreeParamDef* existing =
          findParam(m_topology, name)) {
    const bool kind_changed = (existing->kind != "float");
    existing->kind = "float";
    existing->float_default = default_value;
    existing->bool_default = false;
    existing->int_default = 0;
    if (kind_changed) {
      syncTransitionConditionsForParamKind(m_topology.transitions, name,
                                           "float");
    }
  } else {
    AnimationTreeTopologyData::TreeParamDef param;
    param.name = name;
    param.kind = "float";
    param.float_default = default_value;
    m_topology.tree_params.push_back(eastl::move(param));
  }
  commitMutation("Declare Float Param", before);
  return true;
}

bool AnimationTreeCanvasDocument::declareTreeParamInt(const eastl::string& name,
                                                      int default_value) {
  if (!m_open || name.empty()) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  if (AnimationTreeTopologyData::TreeParamDef* existing =
          findParam(m_topology, name)) {
    const bool kind_changed = (existing->kind != "int");
    existing->kind = "int";
    existing->int_default = default_value;
    existing->bool_default = false;
    existing->float_default = 0.0f;
    if (kind_changed) {
      syncTransitionConditionsForParamKind(m_topology.transitions, name, "int");
    }
  } else {
    AnimationTreeTopologyData::TreeParamDef param;
    param.name = name;
    param.kind = "int";
    param.int_default = default_value;
    m_topology.tree_params.push_back(eastl::move(param));
  }
  commitMutation("Declare Int Param", before);
  return true;
}

bool AnimationTreeCanvasDocument::declareTreeParamTrigger(
    const eastl::string& name) {
  if (!m_open || name.empty()) {
    return false;
  }
  finalizePendingDrag();
  const AnimationTreeTopologyData before = m_topology;
  if (AnimationTreeTopologyData::TreeParamDef* existing =
          findParam(m_topology, name)) {
    const bool kind_changed = (existing->kind != "trigger");
    existing->kind = "trigger";
    existing->bool_default = false;
    existing->float_default = 0.0f;
    existing->int_default = 0;
    if (kind_changed) {
      syncTransitionConditionsForParamKind(m_topology.transitions, name,
                                           "trigger");
    }
  } else {
    AnimationTreeTopologyData::TreeParamDef param;
    param.name = name;
    param.kind = "trigger";
    param.bool_default = false;
    m_topology.tree_params.push_back(eastl::move(param));
  }
  commitMutation("Declare Trigger Param", before);
  return true;
}

bool AnimationTreeCanvasDocument::addTreeParam(
    const AnimationTreeTopologyData::TreeParamDef& param) {
  if (!m_open || param.name.empty() || !isValidParamKind(param.kind)) {
    return false;
  }
  finalizePendingDrag();
  if (findParam(m_topology, param.name) != nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  AnimationTreeTopologyData::TreeParamDef copy = param;
  if (copy.kind == "trigger") {
    copy.bool_default = false;
  }
  m_topology.tree_params.push_back(eastl::move(copy));
  commitMutation("Add Param", before);
  return true;
}

bool AnimationTreeCanvasDocument::removeTreeParam(const eastl::string& name) {
  if (!m_open || name.empty()) {
    return false;
  }
  finalizePendingDrag();
  size_t idx = m_topology.tree_params.size();
  for (size_t i = 0; i < m_topology.tree_params.size(); ++i) {
    if (m_topology.tree_params[i].name == name) {
      idx = i;
      break;
    }
  }
  if (idx == m_topology.tree_params.size()) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology.tree_params.erase(m_topology.tree_params.begin() +
                               static_cast<std::ptrdiff_t>(idx));
  pruneConditionsFromTransitions(
      m_topology.transitions,
      [&](const AnimationTreeTopologyData::TransitionConditionDef& cond) {
        return cond.source == "treeParam" && cond.param_name == name;
      });
  commitMutation("Remove Param", before);
  return true;
}

bool AnimationTreeCanvasDocument::renameTreeParam(
    const eastl::string& old_name, const eastl::string& new_name) {
  if (!m_open || old_name.empty() || new_name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TreeParamDef* param =
      findParam(m_topology, old_name);
  if (param == nullptr || old_name == new_name ||
      findParam(m_topology, new_name) != nullptr) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  param->name = new_name;
  for (AnimationTreeTopologyData::TransitionDef& edge :
       m_topology.transitions) {
    ensureEdgeHasSyncedConditions(edge);
    bool touched = false;
    for (AnimationTreeTopologyData::TransitionConditionDef& cond :
         edge.conditions) {
      if (cond.source == "treeParam" && cond.param_name == old_name) {
        cond.param_name = new_name;
        touched = true;
      }
    }
    if (touched) {
      syncFlatFieldsFromConditions(edge);
    }
  }
  commitMutation("Rename Param", before);
  return true;
}

bool AnimationTreeCanvasDocument::setTreeParamType(
    const eastl::string& name, const eastl::string& new_kind) {
  if (!m_open || name.empty() || !isValidParamKind(new_kind)) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TreeParamDef* param = findParam(m_topology, name);
  if (param == nullptr) {
    return false;
  }
  if (param->kind == new_kind) {
    return true;
  }
  const AnimationTreeTopologyData before = m_topology;
  param->kind = new_kind;
  param->bool_default = false;
  param->float_default = 0.0f;
  param->int_default = 0;

  syncTransitionConditionsForParamKind(m_topology.transitions, name, new_kind);
  commitMutation("Change Param Type", before);
  return true;
}

bool AnimationTreeCanvasDocument::setTreeParamBoolDefault(
    const eastl::string& name, bool value) {
  if (!m_open || name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TreeParamDef* param = findParam(m_topology, name);
  if (param == nullptr || param->kind != "bool") {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  param->bool_default = value;
  commitMutation("Set Bool Default", before);
  return true;
}

bool AnimationTreeCanvasDocument::setTreeParamFloatDefault(
    const eastl::string& name, float value) {
  if (!m_open || name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TreeParamDef* param = findParam(m_topology, name);
  if (param == nullptr || param->kind != "float") {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  param->float_default = value;
  commitMutation("Set Float Default", before);
  return true;
}

bool AnimationTreeCanvasDocument::setTreeParamIntDefault(
    const eastl::string& name, int value) {
  if (!m_open || name.empty()) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData::TreeParamDef* param = findParam(m_topology, name);
  if (param == nullptr || param->kind != "int") {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  param->int_default = value;
  commitMutation("Set Int Default", before);
  return true;
}

// ============================================================================
// Inspector Dual-Track & Save
// ============================================================================

bool AnimationTreeCanvasDocument::replaceTopologyFromInspectorYaml(
    const eastl::string& topology_yaml) {
  if (!m_open) {
    return false;
  }
  finalizePendingDrag();
  AnimationTreeTopologyData parsed;
  if (!AssetYaml::parseAnimationTreeTopologyData(topology_yaml, parsed)) {
    return false;
  }
  const AnimationTreeTopologyData before = m_topology;
  m_topology = eastl::move(parsed);
  reconcileBreadcrumbs();
  commitMutation("Replace Topology YAML", before);
  return true;
}

eastl::string AnimationTreeCanvasDocument::exportTopologyYaml() const {
  if (!m_open) {
    return {};
  }
  return AssetYaml::serializeAnimationTreeTopologyData(m_topology);
}

bool AnimationTreeCanvasDocument::save(FileSystem& file_system) {
  if (!m_open || m_topology_path.empty()) {
    return false;
  }
  finalizePendingDrag();
  const eastl::string yaml = exportTopologyYaml();
  if (!file_system.writeText(resolveVirtualPath(file_system, m_topology_path),
                             yaml)) {
    return false;
  }
  m_save_baseline = m_undo_cursor;
  ++m_revision;
  return true;
}

AnimationTreeCanvasSession& AnimationTreeCanvasSession::instance() {
  static AnimationTreeCanvasSession session;
  return session;
}

bool AnimationTreeCanvasSession::openDescriptor(
    FileSystem& file_system, const eastl::string& descriptor_virtual_path) {
  return m_document.openFromDescriptorPath(file_system, descriptor_virtual_path);
}

bool AnimationTreeCanvasSession::openGuid(
    FileSystem& file_system, const eastl::string& asset_guid,
    const eastl::string& descriptor_virtual_path) {
  return m_document.openFromAssetGuid(file_system, asset_guid,
                                      descriptor_virtual_path);
}

void AnimationTreeCanvasSession::close() { m_document.close(); }

}  // namespace Blunder
