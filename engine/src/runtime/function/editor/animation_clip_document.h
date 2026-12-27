#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"
#include "runtime/resource/asset/asset_descriptor.h"

namespace Blunder {

class AssetRegistry;
class FileSystem;

enum class AnimationClipOriginKind : uint8_t {
  NativeEditable = 0,
  ImportedGltfReadOnly = 1,
  InMemoryEditable = 2,
};

struct AnimationClipAssetOriginInfo {
  AnimationClipOriginKind kind{AnimationClipOriginKind::NativeEditable};
  bool read_only{false};
  eastl::string reason;
  eastl::string source_virtual_path;
};

/// Inspect a clip asset descriptor/path to determine whether it is an editable
/// native `.anim.asset` or a read-only imported glTF clip.
BLUNDER_CORE_API AnimationClipAssetOriginInfo inspectAnimationClipOrigin(
    FileSystem& file_system, const AssetRegistry& asset_registry,
    const eastl::string& guid, const eastl::string& virtual_path);

/// Device-free, Slint-free authoring document for an AnimationClip.
/// Mirrors AnimationTreeCanvasDocument: 100-entry coalesced Undo/Redo,
/// save-baseline dirty tracking, strict read-only protection for imported
/// glTF clips, and one-click Duplicate into a native editable `.anim.asset`.
class BLUNDER_CORE_API AnimationClipDocument final {
 public:
  static constexpr size_t k_max_undo_depth = 100;
  static constexpr float k_default_upsert_epsilon = 1.0e-4f;

  bool isOpen() const { return m_open; }
  bool isReadOnly() const { return m_open && m_read_only; }
  AnimationClipOriginKind originKind() const { return m_origin_kind; }
  const eastl::string& readOnlyReason() const { return m_read_only_reason; }
  const eastl::string& sourceVirtualPath() const {
    return m_source_virtual_path;
  }
  const eastl::string& duplicatedFromGuid() const {
    return m_duplicated_from_guid;
  }

  bool isDirty() const {
    return m_open && !m_read_only &&
           (m_undo_cursor != m_save_baseline ||
            (m_dragging && m_drag_mutated) ||
            (m_transaction_depth > 0 && m_transaction_mutated));
  }
  uint64_t revision() const { return m_revision; }
  const eastl::string& assetGuid() const { return m_guid; }
  const eastl::string& virtualPath() const { return m_virtual_path; }
  const AnimationClipData& clip() const { return m_clip; }

  /// Load a clip by GUID from AssetRegistry + FileSystem. Supports both
  /// self-contained `.anim.asset` (engine Z-up) and legacy `.animation.yaml`
  /// (intermediate Y-up converted once to engine Z-up on load).
  bool openFromAssetGuid(FileSystem& file_system,
                         const AssetRegistry& asset_registry,
                         const eastl::string& guid);

  /// Open an in-memory clip directly (used by unit tests and authoring helpers).
  bool openInMemory(
      const eastl::string& guid, const eastl::string& virtual_path,
      const AnimationClipData& clip,
      AnimationClipOriginKind origin = AnimationClipOriginKind::InMemoryEditable,
      const eastl::string& read_only_reason = {},
      const eastl::string& source_virtual_path = {});

  void close();

  // ---- Undo / Redo & Coalesced Drag / Transactions ----
  bool canUndo() const { return m_open && !m_read_only && m_undo_cursor > 0; }
  bool canRedo() const {
    return m_open && !m_read_only && m_undo_cursor < m_history.size();
  }
  size_t undoDepth() const { return m_undo_cursor; }
  size_t redoDepth() const {
    return m_history.size() > m_undo_cursor ? m_history.size() - m_undo_cursor
                                            : 0;
  }
  eastl::string undoLabel() const;
  eastl::string redoLabel() const;
  bool undo();
  bool redo();

  bool isDragging() const { return m_dragging; }
  void beginDrag(const eastl::string& label);
  bool endDrag();
  void cancelDrag();

  void beginTransaction(const eastl::string& label);
  bool endTransaction();
  void cancelTransaction();

  // ---- Track & Clip Queries ----
  int findTrackIndex(const eastl::string& bone, AnimationChannel channel) const;
  const AnimationTrack* findTrack(const eastl::string& bone,
                                  AnimationChannel channel) const;
  float maxKeyTime() const;

  // ---- TRS Track & Keyframe CRUD (blocked when isReadOnly()) ----
  bool ensureTrack(
      const eastl::string& bone, AnimationChannel channel,
      AnimationInterpolation interpolation = AnimationInterpolation::Linear);
  bool setTrackInterpolation(const eastl::string& bone,
                             AnimationChannel channel,
                             AnimationInterpolation interpolation);
  bool addKeyframe(const eastl::string& bone, AnimationChannel channel,
                   float time, const eastl::vector<float>& value,
                   int* out_index = nullptr,
                   float upsert_epsilon = k_default_upsert_epsilon);
  bool deleteKeyframe(const eastl::string& bone, AnimationChannel channel,
                      int key_index);
  bool setKeyframeTime(const eastl::string& bone, AnimationChannel channel,
                       int key_index, float new_time,
                       int* out_new_index = nullptr);
  bool setKeyframeTranslation(const eastl::string& bone, int key_index,
                              const Vec3& translation);
  bool setKeyframeRotationQuat(const eastl::string& bone, int key_index,
                               const Quat& rotation_xyzw_quat);
  bool setKeyframeRotationEulerDegrees(const eastl::string& bone, int key_index,
                                       const Vec3& euler_degrees);
  bool setKeyframeScale(const eastl::string& bone, int key_index,
                        const Vec3& scale);
  bool setDuration(float duration);

  // ---- Method Event Track CRUD (blocked when isReadOnly()) ----
  bool addMethodKey(const eastl::string& name, float time,
                    const eastl::vector<float>& args,
                    int* out_index = nullptr);
  bool deleteMethodKey(int index);
  bool setMethodKeyTime(int index, float new_time,
                        int* out_new_index = nullptr);
  bool setMethodKeyName(int index, const eastl::string& name);
  bool setMethodKeyArgs(int index, const eastl::vector<float>& args);
  bool updateMethodKey(int index, const AnimationMethodKey& key,
                       int* out_new_index = nullptr);

  // ---- Persistence & One-Click Duplicate ----
  /// Saves the document to its native `.anim.asset` virtual path. Fails on
  /// read-only clips or non-`.anim.asset` paths.
  bool save(FileSystem& file_system);

  /// Generates a unique `<preferred_folder>/<stem>_copy[_N].anim.asset` path
  /// avoiding collisions in both FileSystem and AssetRegistry.
  static eastl::string generateUniqueEditableClipPath(
      FileSystem& file_system, const AssetRegistry& asset_registry,
      const eastl::string& preferred_folder_virtual,
      const eastl::string& base_stem);

  /// Clones the currently open clip into a brand-new native editable
  /// `.anim.asset` file (preserving engine Z-up coordinates without double
  /// conversion), registers and saves it in AssetRegistry, and switches this
  /// document to the new editable asset with clean history/baseline.
  bool duplicateToEditableAsset(FileSystem& file_system,
                                AssetRegistry& asset_registry,
                                const eastl::string& preferred_folder_virtual,
                                eastl::string& out_new_guid,
                                eastl::string& out_new_virtual_path);

 private:
  struct HistoryEntry {
    eastl::string label;
    AnimationClipData before;
    AnimationClipData after;
  };

  static constexpr size_t k_invalid_baseline = static_cast<size_t>(-1);

  bool canMutate() const { return m_open && !m_read_only; }
  void captureBeforeChange(AnimationClipData& out_before) const;
  void commitChange(const eastl::string& label, const AnimationClipData& before);
  void pushHistoryEntry(const eastl::string& label,
                        const AnimationClipData& before,
                        const AnimationClipData& after);
  void expandDurationIfNeeded(float time);
  int findTrackIndexMutable(const eastl::string& bone,
                            AnimationChannel channel);

  bool m_open{false};
  bool m_read_only{false};
  AnimationClipOriginKind m_origin_kind{AnimationClipOriginKind::NativeEditable};
  eastl::string m_read_only_reason;
  eastl::string m_source_virtual_path;
  eastl::string m_duplicated_from_guid;

  eastl::string m_guid;
  eastl::string m_virtual_path;
  AnimationClipData m_clip;

  uint64_t m_revision{0};
  eastl::vector<HistoryEntry> m_history;
  size_t m_undo_cursor{0};
  size_t m_save_baseline{0};

  bool m_dragging{false};
  bool m_drag_mutated{false};
  eastl::string m_drag_label;
  AnimationClipData m_drag_before;

  int m_transaction_depth{0};
  bool m_transaction_mutated{false};
  eastl::string m_transaction_label;
  AnimationClipData m_transaction_before;
};

}  // namespace Blunder
