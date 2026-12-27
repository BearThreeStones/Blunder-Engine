#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/object_id.h"
#include "runtime/function/editor/animation_clip_document.h"
#include "runtime/resource/asset/asset_descriptor.h"

namespace Blunder {

class AnimationPreviewController;
class AnimationTree;
class AssetRegistry;
class FileSystem;

enum class AnimationClipSelectionKind : uint8_t {
  None = 0,
  TrsKeyframe = 1,
  MethodEvent = 2,
};

enum class AnimationRotationEditMode : uint8_t {
  EulerDegrees = 0,
  QuaternionXYZW = 1,
};

struct AnimationClipSelection {
  AnimationClipSelectionKind kind{AnimationClipSelectionKind::None};
  eastl::string bone;
  AnimationChannel channel{AnimationChannel::Translation};
  int key_index{-1};

  bool operator==(const AnimationClipSelection& o) const {
    return kind == o.kind && bone == o.bone && channel == o.channel &&
           key_index == o.key_index;
  }
  bool operator!=(const AnimationClipSelection& o) const {
    return !(*this == o);
  }
};

struct AnimationClipTimelineKeyView {
  int key_index{-1};
  float time{0.0f};
  bool selected{false};
  eastl::string label;
};

struct AnimationClipTimelineRowView {
  bool is_group{false};
  bool is_method_track{false};
  eastl::string bone;
  eastl::string label;
  /// 0 Position, 1 Rotation, 2 Scale, 3 Events.
  int channel{0};
  bool collapsed{false};
  eastl::vector<AnimationClipTimelineKeyView> keys;
};

struct AnimationClipInspectorView {
  AnimationClipSelectionKind kind{AnimationClipSelectionKind::None};
  eastl::string header_text;
  eastl::string bone;
  int channel{0};
  int interpolation{1};  // 0 Constant, 1 Linear
  float time{0.0f};
  Vec3 vec3_value{0.0f, 0.0f, 0.0f};
  Vec3 euler_degrees{0.0f, 0.0f, 0.0f};
  Quat quat_xyzw{1.0f, 0.0f, 0.0f, 0.0f};
  bool rotation_mode_euler{true};
  eastl::string method_name;
  eastl::string method_args_csv;
  bool method_args_over_cap{false};
};

struct AnimationClipTimelineProjection {
  bool open{false};
  bool read_only{false};
  eastl::string read_only_reason;
  eastl::string clip_virtual_path;
  bool dirty{false};
  bool can_undo{false};
  bool can_redo{false};
  bool can_save{false};
  bool can_duplicate{false};
  bool snap_enabled{true};
  float snap_fps{30.0f};
  eastl::string undo_label;
  eastl::string redo_label;
  float duration{0.0f};
  eastl::vector<AnimationClipTimelineRowView> rows;
  AnimationClipInspectorView inspector;
};

/// Formats float args as comma-separated text (e.g. "1.00, 0.50").
BLUNDER_CORE_API eastl::string formatMethodArgsCsv(const eastl::vector<float>& args);

/// Parses comma/whitespace-separated floats. Rejects malformed or non-finite
/// tokens. Empty/whitespace-only string succeeds with an empty vector.
BLUNDER_CORE_API bool parseMethodArgsCsv(const eastl::string& text,
                        eastl::vector<float>& out_args);

/// Device-free, Slint-free authoring controller for AnimationWindowPanel.
/// Owns AnimationClipDocument, selection, snap settings, coalesced drag
/// tracking (dynamically following re-sorted key indices), and runtime sync.
class BLUNDER_CORE_API AnimationClipEditorController final {
 public:
  AnimationClipDocument& document() { return m_document; }
  const AnimationClipDocument& document() const { return m_document; }

  uint64_t controllerRevision() const { return m_controller_revision; }

  void bindToObjectId(ObjectId object_id) { m_target_object_id = object_id; }
  ObjectId targetObjectId() const { return m_target_object_id; }

  const eastl::string& activeClipName() const { return m_active_clip_name; }
  void setActiveClipName(const eastl::string& name) {
    m_active_clip_name = name;
  }

  const eastl::string& statusMessage() const { return m_status_message; }

  // ---- Selection & Display Mode ----
  const AnimationClipSelection& selection() const { return m_selection; }
  bool selectTrsKeyframe(const eastl::string& bone, AnimationChannel channel,
                         int key_index);
  bool selectMethodEvent(int event_index);
  void clearSelection();

  AnimationRotationEditMode rotationEditMode() const {
    return m_rotation_mode;
  }
  void setRotationEditMode(AnimationRotationEditMode mode);

  // ---- Snap Settings ----
  bool isSnapEnabled() const { return m_snap_enabled; }
  void setSnapEnabled(bool enabled);
  float snapFps() const { return m_snap_fps; }
  void setSnapFps(float fps);
  float snapTime(float raw_seconds) const;

  // ---- Coalesced Horizontal Keyframe / Method Drag ----
  bool isDraggingKey() const { return m_document.isDragging(); }
  bool beginTrsKeyframeDrag(const eastl::string& bone, AnimationChannel channel,
                            int key_index);
  bool beginMethodEventDrag(int event_index);
  bool updateKeyDrag(float raw_time_seconds, AnimationPlayer* player = nullptr,
                     AnimationTree* tree = nullptr,
                     AnimationPreviewController* preview = nullptr);
  bool commitKeyDrag(AnimationPlayer* player = nullptr,
                     AnimationTree* tree = nullptr,
                     AnimationPreviewController* preview = nullptr);
  void cancelKeyDrag(AnimationPlayer* player = nullptr,
                     AnimationTree* tree = nullptr,
                     AnimationPreviewController* preview = nullptr);

  // ---- High-Level Authoring Operations ----
  bool addTrsKeyframeAtTime(const eastl::string& bone, AnimationChannel channel,
                            float raw_time_seconds,
                            AnimationPlayer* player = nullptr,
                            AnimationTree* tree = nullptr,
                            AnimationPreviewController* preview = nullptr);
  bool addMethodEventAtTime(float raw_time_seconds, const eastl::string& name,
                            AnimationPlayer* player = nullptr,
                            AnimationTree* tree = nullptr,
                            AnimationPreviewController* preview = nullptr);
  bool deleteSelected(AnimationPlayer* player = nullptr,
                      AnimationTree* tree = nullptr,
                      AnimationPreviewController* preview = nullptr);
  bool editSelectedTime(float raw_time_seconds,
                        AnimationPlayer* player = nullptr,
                        AnimationTree* tree = nullptr,
                        AnimationPreviewController* preview = nullptr);
  bool editSelectedVec3(const Vec3& value, AnimationPlayer* player = nullptr,
                        AnimationTree* tree = nullptr,
                        AnimationPreviewController* preview = nullptr);
  bool editSelectedRotationEulerDegrees(
      const Vec3& euler_degrees, AnimationPlayer* player = nullptr,
      AnimationTree* tree = nullptr,
      AnimationPreviewController* preview = nullptr);
  bool editSelectedRotationQuat(const Quat& quat_xyzw,
                                AnimationPlayer* player = nullptr,
                                AnimationTree* tree = nullptr,
                                AnimationPreviewController* preview = nullptr);
  bool setSelectedTrackInterpolation(
      AnimationInterpolation interpolation, AnimationPlayer* player = nullptr,
      AnimationTree* tree = nullptr,
      AnimationPreviewController* preview = nullptr);
  bool editSelectedMethodName(const eastl::string& name,
                              AnimationPlayer* player = nullptr,
                              AnimationTree* tree = nullptr,
                              AnimationPreviewController* preview = nullptr);
  bool editSelectedMethodArgs(const eastl::vector<float>& args,
                              AnimationPlayer* player = nullptr,
                              AnimationTree* tree = nullptr,
                              AnimationPreviewController* preview = nullptr);
  bool editSelectedMethodArgsCsv(const eastl::string& csv,
                                 AnimationPlayer* player = nullptr,
                                 AnimationTree* tree = nullptr,
                                 AnimationPreviewController* preview = nullptr);

  bool undo(AnimationPlayer* player = nullptr, AnimationTree* tree = nullptr,
            AnimationPreviewController* preview = nullptr);
  bool redo(AnimationPlayer* player = nullptr, AnimationTree* tree = nullptr,
            AnimationPreviewController* preview = nullptr);
  bool save(FileSystem& file_system);

  /// Clones the currently open (read-only) clip into an editable `.anim.asset`,
  /// rebinds the logical clip name on \a player to the new GUID, injects the
  /// cloned clip data, refreshes anatomy/preview, and returns before/after
  /// bindings so the UI shell can record an undoable scene command.
  bool duplicateReadOnlyClip(
      FileSystem& file_system, AssetRegistry& asset_registry,
      AnimationPlayer* player, AnimationTree* tree,
      AnimationPreviewController* preview,
      eastl::vector<AnimationPlayer::ClipBinding>* out_before_bindings = nullptr,
      eastl::vector<AnimationPlayer::ClipBinding>* out_after_bindings = nullptr,
      const eastl::string& preferred_folder_virtual = "assets/Animations");

  // ---- Runtime Sync & View-Model Projection ----
  bool syncActiveClipFromRuntime(AnimationPreviewController* preview,
                                 FileSystem* file_system,
                                 AssetRegistry* asset_registry);
  void pushEditedClipToRuntime(AnimationPlayer* player, AnimationTree* tree,
                               AnimationPreviewController* preview);
  AnimationClipTimelineProjection buildProjection(
      const AnimationPreviewController* preview) const;

 private:
  bool preserveDirtyDocumentBeforeSwitch(FileSystem* file_system);
  void setStatusMessage(const eastl::string& message);
  void validateSelection();
  void bumpRevision() { ++m_controller_revision; }

  AnimationClipDocument m_document;
  ObjectId m_target_object_id{k_invalid_object_id};
  eastl::string m_active_clip_name;
  eastl::string m_last_failed_clip_guid;
  eastl::string m_status_message;
  AnimationClipSelection m_selection;
  AnimationClipSelection m_drag_selection_before;
  AnimationRotationEditMode m_rotation_mode{
      AnimationRotationEditMode::EulerDegrees};
  bool m_snap_enabled{true};
  float m_snap_fps{30.0f};
  uint64_t m_controller_revision{0};
};

}  // namespace Blunder
