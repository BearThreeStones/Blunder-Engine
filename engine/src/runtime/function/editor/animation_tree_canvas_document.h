#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/resource/asset/asset_descriptor.h"

namespace Blunder {

class FileSystem;

enum class AnimationTreeSubGraphKind : uint8_t {
  RootPipeline = 0,
  StateMachine = 1,
  BlendSpace1D = 2,
  BlendSpace2D = 3,
  Blend2 = 4,
};

struct AnimationTreeBreadcrumbEntry {
  AnimationTreeSubGraphKind kind{AnimationTreeSubGraphKind::RootPipeline};
  eastl::string node_name;
  eastl::string label;

  bool operator==(const AnimationTreeBreadcrumbEntry& rhs) const {
    return kind == rhs.kind && node_name == rhs.node_name;
  }
};

/// Editor document for AnimationTree Canvas — Asset body is the truth source.
/// Supports full topology CRUD with cascading integrity, 100-entry coalesced
/// Undo/Redo with saved-baseline dirty tracking, and sub-graph Breadcrumbs.
class BLUNDER_CORE_API AnimationTreeCanvasDocument final {
 public:
  static constexpr size_t k_max_undo_depth = 100;

  bool isOpen() const { return m_open; }
  bool isDirty() const {
    return m_open && (m_undo_cursor != m_save_baseline ||
                      (m_dragging && m_drag_mutated) ||
                      (m_transaction_depth > 0 && m_transaction_mutated));
  }
  uint64_t revision() const { return m_revision; }
  const eastl::string& assetGuid() const { return m_guid; }
  const eastl::string& descriptorPath() const { return m_descriptor_path; }
  const eastl::string& topologyPath() const { return m_topology_path; }
  const AnimationTreeTopologyData& topology() const { return m_topology; }

  /// Open from already-loaded descriptor + topology YAML (unit tests / dual-track).
  bool openFromYaml(const eastl::string& guid,
                    const eastl::string& descriptor_path,
                    const eastl::string& topology_path,
                    const eastl::string& topology_yaml);

  /// Open descriptor virtual path; loads descriptor then `source` topology body.
  bool openFromDescriptorPath(FileSystem& file_system,
                              const eastl::string& descriptor_virtual_path);

  /// Open by Asset GUID via registry resolve (descriptor path → source).
  bool openFromAssetGuid(FileSystem& file_system,
                         const eastl::string& asset_guid,
                         const eastl::string& descriptor_virtual_path);

  void close();

  // ---- Undo / Redo & Coalesced Drag ----
  bool canUndo() const { return m_open && m_undo_cursor > 0; }
  bool canRedo() const { return m_open && m_undo_cursor < m_history.size(); }
  size_t undoDepth() const { return m_undo_cursor; }
  size_t redoDepth() const {
    return m_history.size() > m_undo_cursor ? m_history.size() - m_undo_cursor
                                            : 0;
  }
  eastl::string undoLabel() const;
  eastl::string redoLabel() const;
  bool undo();
  bool redo();

  bool beginDrag(const eastl::string& label = "Drag");
  bool endDrag();
  void cancelDrag();
  bool isDragging() const { return m_dragging; }

  /// Group multiple mutations into a single atomic Undo entry.
  /// Nested transactions merge into the outermost one.
  void beginTransaction(const eastl::string& label);
  bool endTransaction();
  void cancelTransaction();
  bool inTransaction() const { return m_transaction_depth > 0; }

  // ---- Breadcrumb Sub-Graph Navigation ----
  const eastl::vector<AnimationTreeBreadcrumbEntry>& breadcrumbs() const {
    return m_breadcrumbs;
  }
  AnimationTreeBreadcrumbEntry currentBreadcrumb() const;
  bool enterSubGraph(AnimationTreeSubGraphKind kind,
                     const eastl::string& node_name = {});
  bool popBreadcrumb();
  bool jumpToBreadcrumb(size_t index);
  void resetBreadcrumbs();

  // ---- Top-Level Pipeline Nodes & Base Selection ----
  bool setBaseBlendSpace1D(const eastl::string& node_name);
  bool setBaseBlendSpace2D(const eastl::string& node_name);
  bool setBaseBlend2(const eastl::string& node_name);
  bool clearBaseNode();

  bool addBlend2(const eastl::string& node_name,
                 const eastl::string& clip_a = {},
                 const eastl::string& clip_b = {}, float amount = 0.0f);
  bool removeBlend2(const eastl::string& node_name);
  bool renameBlend2(const eastl::string& old_name,
                    const eastl::string& new_name);
  bool setBlend2Clips(const eastl::string& node_name,
                      const eastl::string& clip_a,
                      const eastl::string& clip_b);
  bool setBlend2Amount(const eastl::string& node_name, float amount);
  bool setBlend2BoneFilterEnabled(const eastl::string& node_name, bool enabled);
  bool addBlend2BoneFilterBone(const eastl::string& node_name,
                               const eastl::string& bone);
  bool removeBlend2BoneFilterBone(const eastl::string& node_name,
                                  const eastl::string& bone);
  bool setBlend2BoneFilter(const eastl::string& node_name,
                           const eastl::vector<eastl::string>& bones);
  bool clearBlend2BoneFilter(const eastl::string& node_name);

  bool setOneShotClip(const eastl::string& clip_name);
  bool clearOneShotClip();
  bool setAdd2Clip(const eastl::string& clip_name);
  bool clearAdd2Clip();
  bool setAdd2BoneFilterEnabled(bool enabled);
  bool addAdd2BoneFilterBone(const eastl::string& bone);
  bool removeAdd2BoneFilterBone(const eastl::string& bone);
  bool setAdd2BoneFilter(const eastl::vector<eastl::string>& bones);
  bool clearAdd2BoneFilter();
  bool setTimeSeekExplicitElapse(bool enabled);

  bool setNodePosition(const eastl::string& node_id, float x, float y);
  bool removeNodePosition(const eastl::string& node_id);

  // ---- StateMachine Sub-Graph ----
  bool addState(const eastl::string& state_name, const eastl::string& kind,
                const eastl::string& clip_or_blend_node);
  bool removeState(const eastl::string& state_name);
  bool renameState(const eastl::string& old_name,
                   const eastl::string& new_name);
  bool updateState(const eastl::string& state_name, const eastl::string& kind,
                   const eastl::string& clip_or_blend_node);
  bool setStartState(const eastl::string& state_name);

  bool addTransition(const AnimationTreeTopologyData::TransitionDef& edge);
  bool removeTransition(size_t index);
  bool updateTransition(size_t index,
                        const AnimationTreeTopologyData::TransitionDef& edge);
  bool reorderTransition(size_t from_index, size_t to_index);
  bool setTransitionFadeDuration(size_t index, float fade_duration);
  bool setTransitionAtEnd(size_t index, bool at_end);
  bool setTransitionPriority(size_t index, int priority);
  bool addTransitionCondition(
      size_t edge_index,
      const AnimationTreeTopologyData::TransitionConditionDef& cond);
  bool updateTransitionCondition(
      size_t edge_index, size_t cond_index,
      const AnimationTreeTopologyData::TransitionConditionDef& cond);
  bool removeTransitionCondition(size_t edge_index, size_t cond_index);

  // ---- BlendSpace1D Sub-Graph ----
  bool addBlendSpace1D(const eastl::string& node_name);
  bool removeBlendSpace1D(const eastl::string& node_name);
  bool renameBlendSpace1D(const eastl::string& old_name,
                          const eastl::string& new_name);
  bool setBlendSpace1DScalar(const eastl::string& node_name, float scalar);
  bool setBlendSpace1DRange(const eastl::string& node_name, float min_scalar,
                            float max_scalar);
  bool addBlendSpace1DPoint(const eastl::string& node_name,
                            const eastl::string& clip_name, float scalar);
  bool updateBlendSpace1DPoint(const eastl::string& node_name,
                               size_t point_index,
                               const eastl::string& clip_name, float scalar);
  bool moveBlendSpace1DPoint(const eastl::string& node_name, size_t point_index,
                             float scalar);
  bool removeBlendSpace1DPoint(const eastl::string& node_name,
                               size_t point_index);

  // ---- BlendSpace2D Sub-Graph ----
  bool addBlendSpace2D(const eastl::string& node_name);
  bool removeBlendSpace2D(const eastl::string& node_name);
  bool renameBlendSpace2D(const eastl::string& old_name,
                          const eastl::string& new_name);
  bool setBlendSpace2DParam(const eastl::string& node_name, float x, float y);
  bool setBlendSpace2DRange(const eastl::string& node_name, float min_x,
                            float max_x, float min_y, float max_y);
  bool addBlendSpace2DPoint(const eastl::string& node_name,
                            const eastl::string& clip_name, float x, float y);
  bool updateBlendSpace2DPoint(const eastl::string& node_name,
                               size_t point_index,
                               const eastl::string& clip_name, float x,
                               float y);
  bool moveBlendSpace2DPoint(const eastl::string& node_name, size_t point_index,
                             float x, float y);
  bool removeBlendSpace2DPoint(const eastl::string& node_name,
                               size_t point_index);

  // ---- Parameter Table (bool, float, int, trigger) ----
  bool declareTreeParamBool(const eastl::string& name, bool default_value);
  bool declareTreeParamFloat(const eastl::string& name, float default_value);
  bool declareTreeParamInt(const eastl::string& name, int default_value);
  bool declareTreeParamTrigger(const eastl::string& name);
  bool addTreeParam(const AnimationTreeTopologyData::TreeParamDef& param);
  bool removeTreeParam(const eastl::string& name);
  bool renameTreeParam(const eastl::string& old_name,
                       const eastl::string& new_name);
  bool setTreeParamType(const eastl::string& name,
                        const eastl::string& new_kind);
  bool setTreeParamBoolDefault(const eastl::string& name, bool value);
  bool setTreeParamFloatDefault(const eastl::string& name, float value);
  bool setTreeParamIntDefault(const eastl::string& name, int value);

  /// Dual-track: Inspector YAML replaces working topology (same Asset).
  bool replaceTopologyFromInspectorYaml(const eastl::string& topology_yaml);
  eastl::string exportTopologyYaml() const;

  bool save(FileSystem& file_system);

 private:
  static constexpr size_t k_invalid_save_baseline = static_cast<size_t>(-1);

  struct HistoryEntry {
    eastl::string label;
    AnimationTreeTopologyData before;
    AnimationTreeTopologyData after;
  };

  void finalizePendingDrag();
  bool commitMutation(const eastl::string& label,
                      const AnimationTreeTopologyData& before);
  void ensureNodePositionInternal(const eastl::string& node_id, float x,
                                  float y);
  void upsertNodePositionInternal(const eastl::string& node_id, float x,
                                  float y);
  void removeNodePositionInternal(const eastl::string& node_id);
  void renameNodePositionInternal(const eastl::string& old_id,
                                  const eastl::string& new_id);
  void reconcileBreadcrumbs();
  void renameBreadcrumbEntry(AnimationTreeSubGraphKind kind,
                             const eastl::string& old_name,
                             const eastl::string& new_name);

  bool m_open{false};
  eastl::string m_guid;
  eastl::string m_descriptor_path;
  eastl::string m_topology_path;
  AnimationTreeTopologyData m_topology;

  eastl::vector<HistoryEntry> m_history;
  size_t m_undo_cursor{0};
  size_t m_save_baseline{0};
  uint64_t m_revision{1};

  bool m_dragging{false};
  bool m_drag_mutated{false};
  eastl::string m_drag_label;
  AnimationTreeTopologyData m_drag_before_topology;

  int m_transaction_depth{0};
  bool m_transaction_mutated{false};
  eastl::string m_transaction_label;
  AnimationTreeTopologyData m_transaction_before_topology;

  eastl::vector<AnimationTreeBreadcrumbEntry> m_breadcrumbs;
};

/// Process-wide open Canvas document (one Asset at a time for v1).
class BLUNDER_CORE_API AnimationTreeCanvasSession final {
 public:
  static AnimationTreeCanvasSession& instance();

  AnimationTreeCanvasDocument& document() { return m_document; }
  const AnimationTreeCanvasDocument& document() const { return m_document; }

  bool openDescriptor(FileSystem& file_system,
                      const eastl::string& descriptor_virtual_path);
  bool openGuid(FileSystem& file_system, const eastl::string& asset_guid,
                const eastl::string& descriptor_virtual_path);
  void close();

 private:
  AnimationTreeCanvasDocument m_document;
};

BLUNDER_CORE_API bool isAnimationTreeAssetDescriptorPath(const eastl::string& virtual_path);

}  // namespace Blunder
