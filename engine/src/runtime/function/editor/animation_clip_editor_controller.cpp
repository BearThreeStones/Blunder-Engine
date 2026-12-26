#include "runtime/function/editor/animation_clip_editor_controller.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/function/editor/animation_clip_anatomy.h"
#include "runtime/function/editor/animation_preview_controller.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset_registry/asset_registry.h"

namespace Blunder {

namespace {

eastl::string toLowerAscii(const eastl::string& s) {
  eastl::string out = s;
  for (char& ch : out) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

eastl::string formatMethodEventChip(const AnimationMethodKey& key) {
  if (key.args.empty()) {
    return key.name;
  }
  char suffix[32];
  std::snprintf(suffix, sizeof(suffix), "(%u)",
                static_cast<unsigned>(key.args.size()));
  eastl::string label = key.name;
  label.append(suffix);
  return label;
}

const char* channelShortName(AnimationChannel channel) {
  switch (channel) {
    case AnimationChannel::Rotation:
      return "Rotation";
    case AnimationChannel::Scale:
      return "Scale";
    case AnimationChannel::Translation:
    default:
      return "Position";
  }
}

eastl::vector<float> defaultValueForChannel(AnimationChannel channel) {
  switch (channel) {
    case AnimationChannel::Rotation:
      return {0.0f, 0.0f, 0.0f, 1.0f};
    case AnimationChannel::Scale:
      return {1.0f, 1.0f, 1.0f};
    case AnimationChannel::Translation:
    default:
      return {0.0f, 0.0f, 0.0f};
  }
}

eastl::vector<float> sampleValueAtOrDefault(const AnimationTrack* track,
                                            float time,
                                            AnimationChannel channel) {
  if (track == nullptr || track->keys.empty()) {
    return defaultValueForChannel(channel);
  }
  // Nearest left key value keeps newly added keys intuitive without altering
  // existing keyframe values.
  size_t chosen = 0;
  for (size_t i = 0; i < track->keys.size(); ++i) {
    if (track->keys[i].time <= time) {
      chosen = i;
    } else {
      break;
    }
  }
  return track->keys[chosen].value;
}

}  // namespace

eastl::string formatMethodArgsCsv(const eastl::vector<float>& args) {
  eastl::string out;
  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) {
      out.append(", ");
    }
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.7g", static_cast<double>(args[i]));
    out.append(buf);
  }
  return out;
}

bool parseMethodArgsCsv(const eastl::string& text,
                        eastl::vector<float>& out_args) {
  eastl::vector<float> parsed;
  const char* p = text.c_str();
  const char* end = p + text.size();
  while (p < end) {
    while (p < end &&
           (*p == ',' || *p == ';' ||
            std::isspace(static_cast<unsigned char>(*p)))) {
      ++p;
    }
    if (p >= end) {
      break;
    }
    char* token_end = nullptr;
    const float value = std::strtof(p, &token_end);
    if (token_end == p || !std::isfinite(value)) {
      return false;
    }
    parsed.push_back(value);
    p = token_end;
    if (p < end && *p != ',' && *p != ';' &&
        !std::isspace(static_cast<unsigned char>(*p))) {
      return false;
    }
  }
  out_args = eastl::move(parsed);
  return true;
}

bool AnimationClipEditorController::selectTrsKeyframe(
    const eastl::string& bone, AnimationChannel channel, int key_index) {
  const AnimationTrack* track = m_document.findTrack(bone, channel);
  if (track == nullptr || key_index < 0 ||
      key_index >= static_cast<int>(track->keys.size())) {
    return false;
  }
  AnimationClipSelection next{};
  next.kind = AnimationClipSelectionKind::TrsKeyframe;
  next.bone = bone;
  next.channel = channel;
  next.key_index = key_index;
  if (m_selection == next) {
    return true;
  }
  m_selection = next;
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::selectMethodEvent(int event_index) {
  if (!m_document.isOpen() || event_index < 0 ||
      event_index >= static_cast<int>(m_document.clip().method_keys.size())) {
    return false;
  }
  AnimationClipSelection next{};
  next.kind = AnimationClipSelectionKind::MethodEvent;
  next.key_index = event_index;
  if (m_selection == next) {
    return true;
  }
  m_selection = next;
  bumpRevision();
  return true;
}

void AnimationClipEditorController::clearSelection() {
  if (m_selection.kind == AnimationClipSelectionKind::None) {
    return;
  }
  m_selection = AnimationClipSelection{};
  bumpRevision();
}

void AnimationClipEditorController::setRotationEditMode(
    AnimationRotationEditMode mode) {
  if (m_rotation_mode == mode) {
    return;
  }
  m_rotation_mode = mode;
  bumpRevision();
}

void AnimationClipEditorController::setSnapEnabled(bool enabled) {
  if (m_snap_enabled == enabled) {
    return;
  }
  m_snap_enabled = enabled;
  bumpRevision();
}

void AnimationClipEditorController::setSnapFps(float fps) {
  if (!std::isfinite(fps)) {
    return;
  }
  const float clamped = std::max(1.0f, std::min(240.0f, fps));
  if (std::fabs(m_snap_fps - clamped) < 1.0e-5f) {
    return;
  }
  m_snap_fps = clamped;
  bumpRevision();
}

float AnimationClipEditorController::snapTime(float raw_seconds) const {
  if (!std::isfinite(raw_seconds)) {
    return 0.0f;
  }
  const float non_negative = raw_seconds < 0.0f ? 0.0f : raw_seconds;
  if (!m_snap_enabled || m_snap_fps <= 0.0f) {
    return non_negative;
  }
  return std::round(non_negative * m_snap_fps) / m_snap_fps;
}

bool AnimationClipEditorController::beginTrsKeyframeDrag(
    const eastl::string& bone, AnimationChannel channel, int key_index) {
  if (!m_document.isOpen() || m_document.isReadOnly()) {
    return false;
  }
  if (!selectTrsKeyframe(bone, channel, key_index)) {
    return false;
  }
  m_drag_selection_before = m_selection;
  m_document.beginDrag("Move Keyframe");
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::beginMethodEventDrag(int event_index) {
  if (!m_document.isOpen() || m_document.isReadOnly()) {
    return false;
  }
  if (!selectMethodEvent(event_index)) {
    return false;
  }
  m_drag_selection_before = m_selection;
  m_document.beginDrag("Move Method Event");
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::updateKeyDrag(
    float raw_time_seconds, AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (!m_document.isDragging() || !std::isfinite(raw_time_seconds)) {
    return false;
  }
  const float target_time = snapTime(raw_time_seconds);
  int new_index = m_selection.key_index;
  bool ok = false;
  if (m_selection.kind == AnimationClipSelectionKind::TrsKeyframe) {
    ok = m_document.setKeyframeTime(m_selection.bone, m_selection.channel,
                                    m_selection.key_index, target_time,
                                    &new_index);
  } else if (m_selection.kind == AnimationClipSelectionKind::MethodEvent) {
    ok = m_document.setMethodKeyTime(m_selection.key_index, target_time,
                                     &new_index);
  }
  if (!ok) {
    return false;
  }
  m_selection.key_index = new_index;
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::commitKeyDrag(
    AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (!m_document.isDragging()) {
    return false;
  }
  const bool committed = m_document.endDrag();
  validateSelection();
  if (committed) {
    pushEditedClipToRuntime(player, tree, preview);
  }
  bumpRevision();
  return committed;
}

void AnimationClipEditorController::cancelKeyDrag(
    AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (!m_document.isDragging()) {
    return;
  }
  m_document.cancelDrag();
  m_selection = m_drag_selection_before;
  validateSelection();
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
}

bool AnimationClipEditorController::addTrsKeyframeAtTime(
    const eastl::string& bone, AnimationChannel channel, float raw_time_seconds,
    AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (!m_document.isOpen() || m_document.isReadOnly()) {
    return false;
  }
  eastl::string target_bone = bone;
  AnimationChannel target_channel = channel;
  if (target_bone.empty()) {
    if (m_selection.kind == AnimationClipSelectionKind::TrsKeyframe) {
      target_bone = m_selection.bone;
      target_channel = m_selection.channel;
    } else if (!m_document.clip().tracks.empty()) {
      target_bone = m_document.clip().tracks.front().bone;
      target_channel = m_document.clip().tracks.front().channel;
    } else {
      target_bone = "Root";
      target_channel = AnimationChannel::Translation;
    }
  }
  const float time = snapTime(raw_time_seconds);
  const eastl::vector<float> value = sampleValueAtOrDefault(
      m_document.findTrack(target_bone, target_channel), time, target_channel);
  int new_index = -1;
  if (!m_document.addKeyframe(target_bone, target_channel, time, value,
                              &new_index)) {
    return false;
  }
  m_selection.kind = AnimationClipSelectionKind::TrsKeyframe;
  m_selection.bone = target_bone;
  m_selection.channel = target_channel;
  m_selection.key_index = new_index;
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::addMethodEventAtTime(
    float raw_time_seconds, const eastl::string& name, AnimationPlayer* player,
    AnimationTree* tree, AnimationPreviewController* preview) {
  if (!m_document.isOpen() || m_document.isReadOnly()) {
    return false;
  }
  const eastl::string event_name =
      name.empty() ? eastl::string("OnEvent") : name;
  const float time = snapTime(raw_time_seconds);
  int new_index = -1;
  if (!m_document.addMethodKey(event_name, time, {}, &new_index)) {
    return false;
  }
  m_selection.kind = AnimationClipSelectionKind::MethodEvent;
  m_selection.bone.clear();
  m_selection.key_index = new_index;
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::deleteSelected(
    AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (!m_document.isOpen() || m_document.isReadOnly()) {
    return false;
  }
  bool ok = false;
  if (m_selection.kind == AnimationClipSelectionKind::TrsKeyframe) {
    ok = m_document.deleteKeyframe(m_selection.bone, m_selection.channel,
                                   m_selection.key_index);
  } else if (m_selection.kind == AnimationClipSelectionKind::MethodEvent) {
    ok = m_document.deleteMethodKey(m_selection.key_index);
  }
  if (!ok) {
    return false;
  }
  clearSelection();
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::editSelectedTime(
    float raw_time_seconds, AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (!m_document.isOpen() || m_document.isReadOnly() ||
      !std::isfinite(raw_time_seconds)) {
    return false;
  }
  const float target_time = raw_time_seconds < 0.0f ? 0.0f : raw_time_seconds;
  int new_index = m_selection.key_index;
  bool ok = false;
  if (m_selection.kind == AnimationClipSelectionKind::TrsKeyframe) {
    ok = m_document.setKeyframeTime(m_selection.bone, m_selection.channel,
                                    m_selection.key_index, target_time,
                                    &new_index);
  } else if (m_selection.kind == AnimationClipSelectionKind::MethodEvent) {
    ok = m_document.setMethodKeyTime(m_selection.key_index, target_time,
                                     &new_index);
  }
  if (!ok) {
    return false;
  }
  m_selection.key_index = new_index;
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::editSelectedVec3(
    const Vec3& value, AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (m_selection.kind != AnimationClipSelectionKind::TrsKeyframe) {
    return false;
  }
  bool ok = false;
  if (m_selection.channel == AnimationChannel::Translation) {
    ok = m_document.setKeyframeTranslation(m_selection.bone,
                                           m_selection.key_index, value);
  } else if (m_selection.channel == AnimationChannel::Scale) {
    ok = m_document.setKeyframeScale(m_selection.bone, m_selection.key_index,
                                     value);
  }
  if (!ok) {
    return false;
  }
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::editSelectedRotationEulerDegrees(
    const Vec3& euler_degrees, AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (m_selection.kind != AnimationClipSelectionKind::TrsKeyframe ||
      m_selection.channel != AnimationChannel::Rotation) {
    return false;
  }
  if (!m_document.setKeyframeRotationEulerDegrees(
          m_selection.bone, m_selection.key_index, euler_degrees)) {
    return false;
  }
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::editSelectedRotationQuat(
    const Quat& quat_xyzw, AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (m_selection.kind != AnimationClipSelectionKind::TrsKeyframe ||
      m_selection.channel != AnimationChannel::Rotation) {
    return false;
  }
  if (!m_document.setKeyframeRotationQuat(m_selection.bone,
                                          m_selection.key_index, quat_xyzw)) {
    return false;
  }
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::setSelectedTrackInterpolation(
    AnimationInterpolation interpolation, AnimationPlayer* player,
    AnimationTree* tree, AnimationPreviewController* preview) {
  if (m_selection.kind != AnimationClipSelectionKind::TrsKeyframe) {
    return false;
  }
  if (!m_document.setTrackInterpolation(m_selection.bone, m_selection.channel,
                                        interpolation)) {
    return false;
  }
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::editSelectedMethodName(
    const eastl::string& name, AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (m_selection.kind != AnimationClipSelectionKind::MethodEvent) {
    return false;
  }
  if (!m_document.setMethodKeyName(m_selection.key_index, name)) {
    return false;
  }
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::editSelectedMethodArgs(
    const eastl::vector<float>& args, AnimationPlayer* player,
    AnimationTree* tree, AnimationPreviewController* preview) {
  if (m_selection.kind != AnimationClipSelectionKind::MethodEvent) {
    return false;
  }
  if (!m_document.setMethodKeyArgs(m_selection.key_index, args)) {
    return false;
  }
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::editSelectedMethodArgsCsv(
    const eastl::string& csv, AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  eastl::vector<float> args;
  if (!parseMethodArgsCsv(csv, args)) {
    return false;
  }
  return editSelectedMethodArgs(args, player, tree, preview);
}

bool AnimationClipEditorController::undo(AnimationPlayer* player,
                                         AnimationTree* tree,
                                         AnimationPreviewController* preview) {
  if (!m_document.undo()) {
    return false;
  }
  validateSelection();
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::redo(AnimationPlayer* player,
                                         AnimationTree* tree,
                                         AnimationPreviewController* preview) {
  if (!m_document.redo()) {
    return false;
  }
  validateSelection();
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

bool AnimationClipEditorController::save(FileSystem& file_system) {
  const bool saved = m_document.save(file_system);
  if (saved) {
    m_status_message.clear();
    bumpRevision();
  }
  return saved;
}

bool AnimationClipEditorController::duplicateReadOnlyClip(
    FileSystem& file_system, AssetRegistry& asset_registry,
    AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview,
    eastl::vector<AnimationPlayer::ClipBinding>* out_before_bindings,
    eastl::vector<AnimationPlayer::ClipBinding>* out_after_bindings,
    const eastl::string& preferred_folder_virtual) {
  if (!m_document.isOpen()) {
    return false;
  }

  const eastl::string old_guid = m_document.assetGuid();
  if (player != nullptr && out_before_bindings != nullptr) {
    *out_before_bindings = player->getClipBindings();
  }

  eastl::string new_guid;
  eastl::string new_virtual_path;
  if (!m_document.duplicateToEditableAsset(file_system, asset_registry,
                                           preferred_folder_virtual, new_guid,
                                           new_virtual_path)) {
    return false;
  }

  if (player != nullptr) {
    bool rebound = false;
    if (!m_active_clip_name.empty()) {
      eastl::string bound_guid;
      if (player->getClipGuid(m_active_clip_name, bound_guid) &&
          (bound_guid == old_guid || bound_guid.empty())) {
        player->setClipGuid(m_active_clip_name, new_guid);
        rebound = true;
      }
    }
    if (!rebound && !old_guid.empty()) {
      const eastl::vector<AnimationPlayer::ClipBinding> bindings =
          player->getClipBindings();
      for (const AnimationPlayer::ClipBinding& b : bindings) {
        if (b.guid == old_guid) {
          player->setClipGuid(b.name, new_guid);
          if (m_active_clip_name.empty()) {
            m_active_clip_name = b.name;
          }
          break;
        }
      }
    }
    if (out_after_bindings != nullptr) {
      *out_after_bindings = player->getClipBindings();
    }
  }

  m_last_failed_clip_guid.clear();
  pushEditedClipToRuntime(player, tree, preview);
  bumpRevision();
  return true;
}

void AnimationClipEditorController::setStatusMessage(
    const eastl::string& message) {
  if (m_status_message == message) {
    return;
  }
  m_status_message = message;
  bumpRevision();
}

bool AnimationClipEditorController::preserveDirtyDocumentBeforeSwitch(
    FileSystem* file_system) {
  if (!m_document.isOpen() || m_document.isReadOnly() ||
      !m_document.isDirty()) {
    return true;
  }
  if (file_system == nullptr) {
    setStatusMessage(
        "Failed to auto-save unsaved animation clip edits before switching "
        "(file system unavailable). Keeping current clip open.");
    return false;
  }
  if (!m_document.save(*file_system)) {
    setStatusMessage(
        "Failed to auto-save unsaved animation clip edits before switching. "
        "Keeping current clip open.");
    return false;
  }
  setStatusMessage({});
  return true;
}

bool AnimationClipEditorController::syncActiveClipFromRuntime(
    AnimationPreviewController* preview, FileSystem* file_system,
    AssetRegistry* asset_registry) {
  if (preview == nullptr || !preview->windowBound()) {
    m_last_failed_clip_guid.clear();
    if (m_document.isOpen()) {
      if (!preserveDirtyDocumentBeforeSwitch(file_system)) {
        return false;
      }
      setStatusMessage({});
      m_document.close();
      clearSelection();
      m_active_clip_name.clear();
      bumpRevision();
      return true;
    }
    return false;
  }

  const eastl::string clip_name = preview->rulerClipName();
  eastl::string clip_guid;
  if (const AnimationTree* tree = preview->targetAnimationTree()) {
    if (!tree->resolveClipGuid(clip_name, clip_guid)) {
      clip_guid.clear();
    }
  }

  if (clip_guid.empty()) {
    m_last_failed_clip_guid.clear();
    if (m_document.isOpen()) {
      if (!preserveDirtyDocumentBeforeSwitch(file_system)) {
        return false;
      }
      setStatusMessage({});
      m_document.close();
      clearSelection();
      m_active_clip_name.clear();
      bumpRevision();
      return true;
    }
    return false;
  }

  if (m_document.isOpen() && m_document.assetGuid() == clip_guid) {
    m_active_clip_name = clip_name;
    m_last_failed_clip_guid.clear();
    setStatusMessage({});
    return false;
  }

  if (clip_guid == m_last_failed_clip_guid) {
    return false;
  }

  if (file_system == nullptr || asset_registry == nullptr) {
    return false;
  }

  if (!preserveDirtyDocumentBeforeSwitch(file_system)) {
    return false;
  }

  clearSelection();
  const bool opened =
      m_document.openFromAssetGuid(*file_system, *asset_registry, clip_guid);
  if (opened) {
    m_active_clip_name = clip_name;
    m_last_failed_clip_guid.clear();
    setStatusMessage({});
  } else {
    if (m_document.isOpen()) {
      m_document.close();
    }
    m_active_clip_name = clip_name;
    m_last_failed_clip_guid = clip_guid;
  }
  bumpRevision();
  return opened;
}

void AnimationClipEditorController::pushEditedClipToRuntime(
    AnimationPlayer* player, AnimationTree* tree,
    AnimationPreviewController* preview) {
  if (!m_document.isOpen()) {
    return;
  }
  if (player != nullptr && !m_document.assetGuid().empty()) {
    player->injectClipData(m_document.assetGuid(), m_document.clip());
  }
  if (tree != nullptr) {
    const float duration = m_document.clip().duration;
    const float pos = tree->rulerPosition();
    const float clamped =
        duration > 0.0f ? std::max(0.0f, std::min(pos, duration)) : 0.0f;
    tree->seekRuler(clamped);
  }
  if (preview != nullptr) {
    preview->invalidateClipAnatomy();
    preview->refreshClipAnatomy(true);
    preview->resampleBoundSkeleton();
  } else if (player != nullptr) {
    player->resampleBoundSkeleton();
  }
}

void AnimationClipEditorController::validateSelection() {
  if (!m_document.isOpen()) {
    m_selection = AnimationClipSelection{};
    return;
  }
  if (m_selection.kind == AnimationClipSelectionKind::TrsKeyframe) {
    const AnimationTrack* track =
        m_document.findTrack(m_selection.bone, m_selection.channel);
    if (track == nullptr || m_selection.key_index < 0 ||
        m_selection.key_index >= static_cast<int>(track->keys.size())) {
      m_selection = AnimationClipSelection{};
    }
  } else if (m_selection.kind == AnimationClipSelectionKind::MethodEvent) {
    if (m_selection.key_index < 0 ||
        m_selection.key_index >=
            static_cast<int>(m_document.clip().method_keys.size())) {
      m_selection = AnimationClipSelection{};
    }
  }
}

AnimationClipTimelineProjection AnimationClipEditorController::buildProjection(
    const AnimationPreviewController* preview) const {
  AnimationClipTimelineProjection out{};
  out.open = m_document.isOpen();
  out.read_only = m_document.isReadOnly();
  out.read_only_reason = m_document.readOnlyReason();
  out.clip_virtual_path = m_document.virtualPath();
  out.dirty = m_document.isDirty();
  out.can_undo = m_document.canUndo();
  out.can_redo = m_document.canRedo();
  out.can_save = m_document.isOpen() && !m_document.isReadOnly() &&
                 m_document.isDirty() && !m_document.virtualPath().empty();
  out.can_duplicate = m_document.isOpen() && m_document.isReadOnly();
  out.snap_enabled = m_snap_enabled;
  out.snap_fps = m_snap_fps;
  out.undo_label = m_document.undoLabel();
  out.redo_label = m_document.redoLabel();

  if (!m_document.isOpen()) {
    return out;
  }

  const AnimationClipData& clip = m_document.clip();
  out.duration = clip.duration;

  // Dedicated Method Events track row at the top of the timeline.
  {
    AnimationClipTimelineRowView events_row{};
    events_row.is_group = false;
    events_row.is_method_track = true;
    events_row.bone = "";
    events_row.label = "Events";
    events_row.channel = 3;
    events_row.collapsed = false;
    events_row.keys.reserve(clip.method_keys.size());
    for (int i = 0; i < static_cast<int>(clip.method_keys.size()); ++i) {
      const AnimationMethodKey& key = clip.method_keys[static_cast<size_t>(i)];
      AnimationClipTimelineKeyView kv{};
      kv.key_index = i;
      kv.time = key.time;
      kv.selected =
          m_selection.kind == AnimationClipSelectionKind::MethodEvent &&
          m_selection.key_index == i;
      kv.label = formatMethodEventChip(key);
      events_row.keys.push_back(eastl::move(kv));
    }
    out.rows.push_back(eastl::move(events_row));
  }

  // Bone groups + TRS rows honoring preview's filter & collapse chrome.
  const eastl::string filter_lower =
      preview != nullptr ? toLowerAscii(preview->anatomyFilter())
                         : eastl::string();
  const AnimationClipAnatomy anatomy = buildClipAnatomy(clip);
  for (const AnimationAnatomyGroup& group : anatomy.groups) {
    if (!filter_lower.empty()) {
      if (toLowerAscii(group.bone).find(filter_lower) == eastl::string::npos) {
        continue;
      }
    }
    const bool collapsed =
        preview != nullptr && preview->isAnatomyGroupCollapsed(group.bone);
    AnimationClipTimelineRowView group_row{};
    group_row.is_group = true;
    group_row.is_method_track = false;
    group_row.bone = group.bone;
    group_row.label = group.bone;
    group_row.channel = 0;
    group_row.collapsed = collapsed;
    out.rows.push_back(eastl::move(group_row));

    if (collapsed) {
      continue;
    }

    for (const AnimationAnatomyChannelRow& ch_row : group.channels) {
      AnimationChannel channel = AnimationChannel::Translation;
      if (ch_row.channel == AnimationAnatomyChannel::Rotation) {
        channel = AnimationChannel::Rotation;
      } else if (ch_row.channel == AnimationAnatomyChannel::Scale) {
        channel = AnimationChannel::Scale;
      }
      AnimationClipTimelineRowView row{};
      row.is_group = false;
      row.is_method_track = false;
      row.bone = group.bone;
      row.label = animationAnatomyChannelLabel(ch_row.channel);
      row.channel = static_cast<int>(ch_row.channel);
      row.collapsed = false;
      if (const AnimationTrack* track = m_document.findTrack(group.bone, channel)) {
        row.keys.reserve(track->keys.size());
        for (int i = 0; i < static_cast<int>(track->keys.size()); ++i) {
          const AnimationKeyframe& key = track->keys[static_cast<size_t>(i)];
          AnimationClipTimelineKeyView kv{};
          kv.key_index = i;
          kv.time = key.time;
          kv.selected =
              m_selection.kind == AnimationClipSelectionKind::TrsKeyframe &&
              m_selection.bone == group.bone &&
              m_selection.channel == channel && m_selection.key_index == i;
          row.keys.push_back(eastl::move(kv));
        }
      }
      out.rows.push_back(eastl::move(row));
    }
  }

  // Inspector projection for the currently selected keyframe / method event.
  out.inspector.rotation_mode_euler =
      (m_rotation_mode == AnimationRotationEditMode::EulerDegrees);
  if (m_selection.kind == AnimationClipSelectionKind::TrsKeyframe) {
    if (const AnimationTrack* track =
            m_document.findTrack(m_selection.bone, m_selection.channel)) {
      if (m_selection.key_index >= 0 &&
          m_selection.key_index < static_cast<int>(track->keys.size())) {
        const AnimationKeyframe& key =
            track->keys[static_cast<size_t>(m_selection.key_index)];
        out.inspector.kind = AnimationClipSelectionKind::TrsKeyframe;
        out.inspector.bone = m_selection.bone;
        out.inspector.channel = static_cast<int>(m_selection.channel);
        out.inspector.interpolation = static_cast<int>(track->interpolation);
        out.inspector.time = key.time;
        out.inspector.header_text = m_selection.bone;
        out.inspector.header_text.append(" / ");
        out.inspector.header_text.append(channelShortName(m_selection.channel));
        if (m_selection.channel == AnimationChannel::Rotation &&
            key.value.size() >= 4) {
          const float qx = key.value[0];
          const float qy = key.value[1];
          const float qz = key.value[2];
          const float qw = key.value[3];
          const float len_sq = qx * qx + qy * qy + qz * qz + qw * qw;
          Quat q(1.0f, 0.0f, 0.0f, 0.0f);
          if (std::isfinite(len_sq) && len_sq > 1.0e-12f) {
            const float inv_len = 1.0f / std::sqrt(len_sq);
            q = Quat(qw * inv_len, qx * inv_len, qy * inv_len, qz * inv_len);
          }
          out.inspector.quat_xyzw = q;
          out.inspector.euler_degrees = SceneSerializer::rotationToEulerDegrees(q);
        } else if (key.value.size() >= 3) {
          out.inspector.vec3_value =
              Vec3(key.value[0], key.value[1], key.value[2]);
        }
      }
    }
  } else if (m_selection.kind == AnimationClipSelectionKind::MethodEvent) {
    if (m_selection.key_index >= 0 &&
        m_selection.key_index < static_cast<int>(clip.method_keys.size())) {
      const AnimationMethodKey& key =
          clip.method_keys[static_cast<size_t>(m_selection.key_index)];
      out.inspector.kind = AnimationClipSelectionKind::MethodEvent;
      out.inspector.header_text = "Method Event";
      out.inspector.time = key.time;
      out.inspector.method_name = key.name;
      out.inspector.method_args_csv = formatMethodArgsCsv(key.args);
      out.inspector.method_args_over_cap = key.args.size() > 4;
    }
  }

  return out;
}

}  // namespace Blunder
