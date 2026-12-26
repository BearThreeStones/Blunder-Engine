#include "runtime/function/editor/animation_clip_document.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/editor/animation_clip_binding_ops.h"
#include "runtime/function/editor/inspector_transform_ops.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset/asset_yaml.h"
#include "runtime/resource/asset_registry/asset_registry.h"

namespace Blunder {

namespace {

bool startsWithCaseInsensitive(const eastl::string& value, const char* prefix) {
  const size_t prefix_len = std::strlen(prefix);
  if (value.size() < prefix_len) {
    return false;
  }
  for (size_t i = 0; i < prefix_len; ++i) {
    const unsigned char a = static_cast<unsigned char>(value[i]);
    const unsigned char b = static_cast<unsigned char>(prefix[i]);
    if (std::tolower(a) != std::tolower(b)) {
      return false;
    }
  }
  return true;
}

bool endsWithCaseInsensitive(const eastl::string& value, const char* suffix) {
  const size_t suffix_len = std::strlen(suffix);
  if (value.size() < suffix_len) {
    return false;
  }
  const size_t offset = value.size() - suffix_len;
  for (size_t i = 0; i < suffix_len; ++i) {
    const unsigned char a = static_cast<unsigned char>(value[offset + i]);
    const unsigned char b = static_cast<unsigned char>(suffix[i]);
    if (std::tolower(a) != std::tolower(b)) {
      return false;
    }
  }
  return true;
}

void normalizeSlashes(eastl::string& path) {
  for (char& ch : path) {
    if (ch == '\\') {
      ch = '/';
    }
  }
}

std::filesystem::path resolveVirtualFile(FileSystem& file_system,
                                         const eastl::string& virtual_path) {
  eastl::string normalized = virtual_path;
  normalizeSlashes(normalized);
  if (startsWithCaseInsensitive(normalized, "assets/")) {
    return file_system.resolveAsset(
        std::filesystem::path(normalized.c_str() + 7));
  }
  if (startsWithCaseInsensitive(normalized, "resources/")) {
    return file_system.resolveResource(
        std::filesystem::path(normalized.c_str() + 10));
  }
  return file_system.resolveAsset(std::filesystem::path(normalized.c_str()));
}

void convertClipTracksGltfToEngine(AnimationClipData& clip) {
  for (AnimationTrack& track : clip.tracks) {
    for (AnimationKeyframe& key : track.keys) {
      if (track.channel == AnimationChannel::Translation &&
          key.value.size() >= 3) {
        const Vec3 engine = transformPointGltfToEngine(
            Vec3(key.value[0], key.value[1], key.value[2]));
        key.value[0] = engine.x;
        key.value[1] = engine.y;
        key.value[2] = engine.z;
      } else if (track.channel == AnimationChannel::Rotation &&
                 key.value.size() >= 4) {
        const Quat engine = transformRotationGltfToEngine(
            Quat(key.value[3], key.value[0], key.value[1], key.value[2]));
        key.value[0] = engine.x;
        key.value[1] = engine.y;
        key.value[2] = engine.z;
        key.value[3] = engine.w;
      } else if (track.channel == AnimationChannel::Scale &&
                 key.value.size() >= 3) {
        const Vec3 engine = transformScaleGltfToEngine(
            Vec3(key.value[0], key.value[1], key.value[2]));
        key.value[0] = engine.x;
        key.value[1] = engine.y;
        key.value[2] = engine.z;
      }
    }
  }
}

bool isFiniteVec3(const Vec3& v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool isFiniteQuat(const Quat& q) {
  return std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) &&
         std::isfinite(q.w);
}

Quat safeNormalizeQuat(const Quat& q) {
  if (!isFiniteQuat(q)) {
    return Quat(1.0f, 0.0f, 0.0f, 0.0f);
  }
  const float len_sq = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
  if (len_sq < 1.0e-12f) {
    return Quat(1.0f, 0.0f, 0.0f, 0.0f);
  }
  return normalizeQuaternion(q);
}

bool isValidTrimmedName(const eastl::string& name) {
  for (char ch : name) {
    if (!std::isspace(static_cast<unsigned char>(ch))) {
      return true;
    }
  }
  return false;
}

eastl::string sanitizeFileStem(const eastl::string& raw) {
  eastl::string stem;
  stem.reserve(raw.size());
  for (char ch : raw) {
    const unsigned char u = static_cast<unsigned char>(ch);
    if (std::isalnum(u) || ch == '_' || ch == '-' || ch == '.') {
      stem.push_back(ch);
    } else if (std::isspace(u)) {
      stem.push_back('_');
    }
  }
  while (!stem.empty() && (stem.back() == '.' || stem.back() == ' ')) {
    stem.pop_back();
  }
  if (stem.empty()) {
    stem = "clip";
  }
  return stem;
}

eastl::string stripCopySuffix(const eastl::string& stem) {
  eastl::string out = stem;
  const char* k_copy = "_copy";
  const size_t k_copy_len = 5;
  if (out.size() >= k_copy_len &&
      out.compare(out.size() - k_copy_len, k_copy_len, k_copy) == 0) {
    out.resize(out.size() - k_copy_len);
    return out.empty() ? eastl::string("clip") : out;
  }
  // Strip trailing `_copy_<digits>`.
  const size_t pos = out.rfind("_copy_");
  if (pos != eastl::string::npos && pos + 6 < out.size()) {
    bool all_digits = true;
    for (size_t i = pos + 6; i < out.size(); ++i) {
      if (!std::isdigit(static_cast<unsigned char>(out[i]))) {
        all_digits = false;
        break;
      }
    }
    if (all_digits) {
      out.resize(pos);
      return out.empty() ? eastl::string("clip") : out;
    }
  }
  return out;
}

eastl::string joinVirtual(const eastl::string& folder,
                          const eastl::string& name) {
  eastl::string out = folder;
  normalizeSlashes(out);
  while (!out.empty() && out.back() == '/') {
    out.pop_back();
  }
  if (out.empty()) {
    out = "assets/Animations";
  }
  out.push_back('/');
  out.append(name);
  return out;
}

bool areAllFloatsFinite(const eastl::vector<float>& values) {
  for (float v : values) {
    if (!std::isfinite(v)) {
      return false;
    }
  }
  return true;
}

eastl::vector<float> sanitizeChannelValue(AnimationChannel channel,
                                          const eastl::vector<float>& value,
                                          bool& out_ok) {
  out_ok = false;
  if (!areAllFloatsFinite(value)) {
    return {};
  }
  if (channel == AnimationChannel::Rotation) {
    if (value.size() != 4) {
      return {};
    }
    const Quat q =
        safeNormalizeQuat(Quat(value[3], value[0], value[1], value[2]));
    out_ok = true;
    return {q.x, q.y, q.z, q.w};
  }
  if (value.size() != 3) {
    return {};
  }
  out_ok = true;
  return value;
}

template <typename KeyT>
int stableRepositionKeyByTime(eastl::vector<KeyT>& keys, int old_index,
                              float new_time) {
  const int count = static_cast<int>(keys.size());
  if (old_index < 0 || old_index >= count) {
    return -1;
  }
  keys[static_cast<size_t>(old_index)].time = new_time;
  KeyT moved = eastl::move(keys[static_cast<size_t>(old_index)]);
  keys.erase(keys.begin() + old_index);
  int insert_at = static_cast<int>(keys.size());
  for (int i = 0; i < static_cast<int>(keys.size()); ++i) {
    if (keys[static_cast<size_t>(i)].time > new_time) {
      insert_at = i;
      break;
    }
  }
  keys.insert(keys.begin() + insert_at, eastl::move(moved));
  return insert_at;
}

template <typename KeyT>
int stableInsertKeyByTime(eastl::vector<KeyT>& keys, KeyT item) {
  int insert_at = static_cast<int>(keys.size());
  for (int i = 0; i < static_cast<int>(keys.size()); ++i) {
    if (keys[static_cast<size_t>(i)].time > item.time) {
      insert_at = i;
      break;
    }
  }
  keys.insert(keys.begin() + insert_at, eastl::move(item));
  return insert_at;
}

bool isImportedGltfSourcePath(const eastl::string& path) {
  eastl::string normalized = path;
  normalizeSlashes(normalized);
  return startsWithCaseInsensitive(normalized, "resources/Animations/") ||
         startsWithCaseInsensitive(normalized, "resources/Models/") ||
         endsWithCaseInsensitive(normalized, ".gltf") ||
         endsWithCaseInsensitive(normalized, ".glb");
}

}  // namespace

AnimationClipAssetOriginInfo inspectAnimationClipOrigin(
    FileSystem& file_system, const AssetRegistry& asset_registry,
    const eastl::string& guid, const eastl::string& virtual_path) {
  AnimationClipAssetOriginInfo info{};
  eastl::string resolved_path = virtual_path;
  if (resolved_path.empty() && !guid.empty()) {
    resolved_path = asset_registry.resolveGuid(guid);
  }
  normalizeSlashes(resolved_path);

  if (resolved_path.empty()) {
    info.kind = AnimationClipOriginKind::ImportedGltfReadOnly;
    info.read_only = true;
    info.reason = "Clip path could not be resolved.";
    return info;
  }

  if (endsWithCaseInsensitive(resolved_path, ".gltf") ||
      endsWithCaseInsensitive(resolved_path, ".glb")) {
    info.kind = AnimationClipOriginKind::ImportedGltfReadOnly;
    info.read_only = true;
    info.reason = "Imported glTF clip is read-only. Duplicate to edit.";
    info.source_virtual_path = resolved_path;
    return info;
  }

  eastl::string yaml_text;
  if (!file_system.readText(resolveVirtualFile(file_system, resolved_path),
                            yaml_text)) {
    info.kind = AnimationClipOriginKind::ImportedGltfReadOnly;
    info.read_only = true;
    info.reason = "Clip asset file is unreadable.";
    return info;
  }

  if (endsWithCaseInsensitive(resolved_path, ".anim.asset")) {
    eastl::string file_guid;
    AnimationClipData dummy_clip;
    bool file_read_only = false;
    if (!AssetYaml::parseNativeAnimationClipAsset(yaml_text, file_guid,
                                                  dummy_clip, &file_read_only)) {
      info.kind = AnimationClipOriginKind::ImportedGltfReadOnly;
      info.read_only = true;
      info.reason = "Native clip asset failed to parse.";
      return info;
    }
    info.kind = AnimationClipOriginKind::NativeEditable;
    info.read_only = file_read_only;
    if (file_read_only) {
      info.reason = "Clip asset is marked read-only. Duplicate to edit.";
    }
    return info;
  }

  AnimationClipAssetDescriptor descriptor{};
  if (!AssetYaml::parseAnimationClipDescriptor(yaml_text, descriptor)) {
    info.kind = AnimationClipOriginKind::ImportedGltfReadOnly;
    info.read_only = true;
    info.reason = "Clip descriptor failed to parse.";
    return info;
  }

  info.source_virtual_path = descriptor.source;
  const bool explicit_gltf =
      descriptor.read_only || descriptor.origin == "gltf" ||
      descriptor.origin == "GLTF";
  const bool source_gltf = isImportedGltfSourcePath(descriptor.source);
  const bool archived_gltf =
      endsWithCaseInsensitive(descriptor.archived_source, ".gltf") ||
      endsWithCaseInsensitive(descriptor.archived_source, ".glb");

  if (explicit_gltf || source_gltf || archived_gltf) {
    info.kind = AnimationClipOriginKind::ImportedGltfReadOnly;
    info.read_only = true;
    info.reason =
        "Imported glTF clip is read-only (overwritten on re-import). "
        "Duplicate to edit.";
    return info;
  }

  info.kind = AnimationClipOriginKind::ImportedGltfReadOnly;
  info.read_only = true;
  info.reason =
      "Descriptor clip (.animation.yaml) is read-only. Duplicate to an "
      "editable .anim.asset.";
  return info;
}

bool AnimationClipDocument::openFromAssetGuid(
    FileSystem& file_system, const AssetRegistry& asset_registry,
    const eastl::string& guid) {
  if (guid.empty()) {
    return false;
  }
  const eastl::string virtual_path = asset_registry.resolveGuid(guid);
  if (virtual_path.empty()) {
    return false;
  }

  eastl::string yaml_text;
  if (!file_system.readText(resolveVirtualFile(file_system, virtual_path),
                            yaml_text)) {
    return false;
  }

  AnimationClipData loaded_clip;
  eastl::string duplicated_from;
  AnimationClipAssetOriginInfo origin =
      inspectAnimationClipOrigin(file_system, asset_registry, guid, virtual_path);

  if (endsWithCaseInsensitive(virtual_path, ".anim.asset")) {
    eastl::string file_guid;
    bool file_ro = false;
    if (!AssetYaml::parseNativeAnimationClipAsset(
            yaml_text, file_guid, loaded_clip, &file_ro, &duplicated_from)) {
      return false;
    }
    if (loaded_clip.coordinate_space == AnimationClipCoordinateSpace::GltfYUp) {
      convertClipTracksGltfToEngine(loaded_clip);
    }
    loaded_clip.coordinate_space = AnimationClipCoordinateSpace::EngineZUp;
    origin.kind = AnimationClipOriginKind::NativeEditable;
    origin.read_only = file_ro;
  } else {
    AnimationClipAssetDescriptor descriptor{};
    if (!AssetYaml::parseAnimationClipDescriptor(yaml_text, descriptor) ||
        descriptor.source.empty()) {
      return false;
    }
    eastl::string body_yaml;
    if (!file_system.readText(resolveVirtualFile(file_system, descriptor.source),
                              body_yaml)) {
      return false;
    }
    if (!AssetYaml::parseAnimationClipData(body_yaml, loaded_clip)) {
      return false;
    }
    if (loaded_clip.coordinate_space == AnimationClipCoordinateSpace::GltfYUp) {
      convertClipTracksGltfToEngine(loaded_clip);
    }
    loaded_clip.coordinate_space = AnimationClipCoordinateSpace::EngineZUp;
    origin.source_virtual_path = descriptor.source;
  }

  m_open = true;
  m_guid = guid;
  m_virtual_path = virtual_path;
  normalizeSlashes(m_virtual_path);
  m_clip = eastl::move(loaded_clip);
  m_origin_kind = origin.kind;
  m_read_only = origin.read_only;
  m_read_only_reason = origin.reason;
  m_source_virtual_path = origin.source_virtual_path;
  m_duplicated_from_guid = duplicated_from;
  m_history.clear();
  m_undo_cursor = 0;
  m_save_baseline = 0;
  m_dragging = false;
  m_drag_mutated = false;
  m_drag_label.clear();
  m_transaction_depth = 0;
  m_transaction_mutated = false;
  m_transaction_label.clear();
  ++m_revision;
  return true;
}

bool AnimationClipDocument::openInMemory(
    const eastl::string& guid, const eastl::string& virtual_path,
    const AnimationClipData& clip, AnimationClipOriginKind origin,
    const eastl::string& read_only_reason,
    const eastl::string& source_virtual_path) {
  m_open = true;
  m_guid = guid;
  m_virtual_path = virtual_path;
  normalizeSlashes(m_virtual_path);
  m_clip = clip;
  m_origin_kind = origin;
  m_read_only = (origin == AnimationClipOriginKind::ImportedGltfReadOnly);
  m_read_only_reason = read_only_reason;
  if (m_read_only && m_read_only_reason.empty()) {
    m_read_only_reason = "Imported glTF clip is read-only. Duplicate to edit.";
  }
  m_source_virtual_path = source_virtual_path;
  m_duplicated_from_guid.clear();
  m_history.clear();
  m_undo_cursor = 0;
  m_save_baseline = 0;
  m_dragging = false;
  m_drag_mutated = false;
  m_drag_label.clear();
  m_transaction_depth = 0;
  m_transaction_mutated = false;
  m_transaction_label.clear();
  ++m_revision;
  return true;
}

void AnimationClipDocument::close() {
  m_open = false;
  m_read_only = false;
  m_origin_kind = AnimationClipOriginKind::NativeEditable;
  m_read_only_reason.clear();
  m_source_virtual_path.clear();
  m_duplicated_from_guid.clear();
  m_guid.clear();
  m_virtual_path.clear();
  m_clip = AnimationClipData{};
  m_history.clear();
  m_undo_cursor = 0;
  m_save_baseline = 0;
  m_dragging = false;
  m_drag_mutated = false;
  m_drag_label.clear();
  m_transaction_depth = 0;
  m_transaction_mutated = false;
  m_transaction_label.clear();
  ++m_revision;
}

eastl::string AnimationClipDocument::undoLabel() const {
  if (!canUndo()) {
    return {};
  }
  return m_history[m_undo_cursor - 1].label;
}

eastl::string AnimationClipDocument::redoLabel() const {
  if (!canRedo()) {
    return {};
  }
  return m_history[m_undo_cursor].label;
}

bool AnimationClipDocument::undo() {
  if (!canUndo()) {
    return false;
  }
  if (m_dragging) {
    cancelDrag();
  }
  if (m_transaction_depth > 0) {
    cancelTransaction();
  }
  --m_undo_cursor;
  m_clip = m_history[m_undo_cursor].before;
  ++m_revision;
  return true;
}

bool AnimationClipDocument::redo() {
  if (!canRedo()) {
    return false;
  }
  if (m_dragging) {
    cancelDrag();
  }
  if (m_transaction_depth > 0) {
    cancelTransaction();
  }
  m_clip = m_history[m_undo_cursor].after;
  ++m_undo_cursor;
  ++m_revision;
  return true;
}

void AnimationClipDocument::beginDrag(const eastl::string& label) {
  if (!canMutate() || m_dragging || m_transaction_depth > 0) {
    return;
  }
  m_dragging = true;
  m_drag_mutated = false;
  m_drag_label = label;
  m_drag_before = m_clip;
}

bool AnimationClipDocument::endDrag() {
  if (!m_dragging) {
    return false;
  }
  m_dragging = false;
  const bool mutated = m_drag_mutated;
  m_drag_mutated = false;
  if (!mutated || m_clip == m_drag_before) {
    m_drag_label.clear();
    return false;
  }
  pushHistoryEntry(m_drag_label, m_drag_before, m_clip);
  m_drag_label.clear();
  ++m_revision;
  return true;
}

void AnimationClipDocument::cancelDrag() {
  if (!m_dragging) {
    return;
  }
  const bool mutated = m_drag_mutated;
  m_dragging = false;
  m_drag_mutated = false;
  m_drag_label.clear();
  if (mutated) {
    m_clip = m_drag_before;
    ++m_revision;
  }
}

void AnimationClipDocument::beginTransaction(const eastl::string& label) {
  if (!canMutate()) {
    return;
  }
  if (m_transaction_depth == 0) {
    m_transaction_before = m_clip;
    m_transaction_label = label;
    m_transaction_mutated = false;
  }
  ++m_transaction_depth;
}

bool AnimationClipDocument::endTransaction() {
  if (m_transaction_depth <= 0) {
    return false;
  }
  --m_transaction_depth;
  if (m_transaction_depth > 0) {
    return false;
  }
  const bool mutated = m_transaction_mutated;
  m_transaction_mutated = false;
  if (!mutated || m_clip == m_transaction_before) {
    m_transaction_label.clear();
    return false;
  }
  pushHistoryEntry(m_transaction_label, m_transaction_before, m_clip);
  m_transaction_label.clear();
  ++m_revision;
  return true;
}

void AnimationClipDocument::cancelTransaction() {
  if (m_transaction_depth <= 0) {
    return;
  }
  const bool mutated = m_transaction_mutated;
  m_transaction_depth = 0;
  m_transaction_mutated = false;
  m_transaction_label.clear();
  if (mutated) {
    m_clip = m_transaction_before;
    ++m_revision;
  }
}

void AnimationClipDocument::captureBeforeChange(
    AnimationClipData& out_before) const {
  if (!m_dragging && m_transaction_depth == 0) {
    out_before = m_clip;
  }
}

void AnimationClipDocument::commitChange(const eastl::string& label,
                                         const AnimationClipData& before) {
  if (m_dragging) {
    m_drag_mutated = true;
    ++m_revision;
    return;
  }
  if (m_transaction_depth > 0) {
    m_transaction_mutated = true;
    ++m_revision;
    return;
  }
  if (m_clip == before) {
    return;
  }
  pushHistoryEntry(label, before, m_clip);
  ++m_revision;
}

void AnimationClipDocument::pushHistoryEntry(const eastl::string& label,
                                             const AnimationClipData& before,
                                             const AnimationClipData& after) {
  if (m_undo_cursor < m_history.size()) {
    m_history.erase(m_history.begin() +
                        static_cast<std::ptrdiff_t>(m_undo_cursor),
                    m_history.end());
    if (m_save_baseline != k_invalid_baseline &&
        m_save_baseline > m_undo_cursor) {
      m_save_baseline = k_invalid_baseline;
    }
  }
  HistoryEntry entry{};
  entry.label = label;
  entry.before = before;
  entry.after = after;
  m_history.push_back(eastl::move(entry));
  m_undo_cursor = m_history.size();

  if (m_history.size() > k_max_undo_depth) {
    m_history.erase(m_history.begin());
    --m_undo_cursor;
    if (m_save_baseline != k_invalid_baseline) {
      if (m_save_baseline == 0) {
        m_save_baseline = k_invalid_baseline;
      } else {
        --m_save_baseline;
      }
    }
  }
}

void AnimationClipDocument::expandDurationIfNeeded(float time) {
  if (time > m_clip.duration) {
    m_clip.duration = time;
  }
}

int AnimationClipDocument::findTrackIndex(const eastl::string& bone,
                                          AnimationChannel channel) const {
  for (int i = 0; i < static_cast<int>(m_clip.tracks.size()); ++i) {
    const AnimationTrack& track = m_clip.tracks[static_cast<size_t>(i)];
    if (track.bone == bone && track.channel == channel) {
      return i;
    }
  }
  return -1;
}

int AnimationClipDocument::findTrackIndexMutable(const eastl::string& bone,
                                                 AnimationChannel channel) {
  return findTrackIndex(bone, channel);
}

const AnimationTrack* AnimationClipDocument::findTrack(
    const eastl::string& bone, AnimationChannel channel) const {
  const int index = findTrackIndex(bone, channel);
  return index >= 0 ? &m_clip.tracks[static_cast<size_t>(index)] : nullptr;
}

float AnimationClipDocument::maxKeyTime() const {
  float max_t = 0.0f;
  for (const AnimationTrack& track : m_clip.tracks) {
    for (const AnimationKeyframe& key : track.keys) {
      if (key.time > max_t) {
        max_t = key.time;
      }
    }
  }
  for (const AnimationMethodKey& key : m_clip.method_keys) {
    if (key.time > max_t) {
      max_t = key.time;
    }
  }
  return max_t;
}

bool AnimationClipDocument::ensureTrack(const eastl::string& bone,
                                        AnimationChannel channel,
                                        AnimationInterpolation interpolation) {
  if (!canMutate() || !isValidTrimmedName(bone)) {
    return false;
  }
  if (findTrackIndex(bone, channel) >= 0) {
    return true;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  AnimationTrack track{};
  track.bone = bone;
  track.channel = channel;
  track.interpolation =
      (interpolation == AnimationInterpolation::Constant)
          ? AnimationInterpolation::Constant
          : AnimationInterpolation::Linear;
  m_clip.tracks.push_back(eastl::move(track));
  commitChange("Add Track", before);
  return true;
}

bool AnimationClipDocument::setTrackInterpolation(
    const eastl::string& bone, AnimationChannel channel,
    AnimationInterpolation interpolation) {
  if (!canMutate()) {
    return false;
  }
  const int track_index = findTrackIndexMutable(bone, channel);
  if (track_index < 0) {
    return false;
  }
  const AnimationInterpolation clamped =
      (interpolation == AnimationInterpolation::Constant)
          ? AnimationInterpolation::Constant
          : AnimationInterpolation::Linear;
  AnimationTrack& track = m_clip.tracks[static_cast<size_t>(track_index)];
  if (track.interpolation == clamped) {
    return true;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  track.interpolation = clamped;
  commitChange("Set Track Interpolation", before);
  return true;
}

bool AnimationClipDocument::addKeyframe(const eastl::string& bone,
                                        AnimationChannel channel, float time,
                                        const eastl::vector<float>& value,
                                        int* out_index, float upsert_epsilon) {
  if (!canMutate() || !isValidTrimmedName(bone) || !std::isfinite(time)) {
    return false;
  }
  bool ok = false;
  eastl::vector<float> clean_value = sanitizeChannelValue(channel, value, ok);
  if (!ok) {
    return false;
  }
  const float clamped_time = time < 0.0f ? 0.0f : time;

  AnimationClipData before;
  captureBeforeChange(before);

  int track_index = findTrackIndexMutable(bone, channel);
  if (track_index < 0) {
    AnimationTrack track{};
    track.bone = bone;
    track.channel = channel;
    track.interpolation = AnimationInterpolation::Linear;
    m_clip.tracks.push_back(eastl::move(track));
    track_index = static_cast<int>(m_clip.tracks.size()) - 1;
  }

  AnimationTrack& track = m_clip.tracks[static_cast<size_t>(track_index)];
  int result_index = -1;
  if (upsert_epsilon > 0.0f) {
    for (int i = 0; i < static_cast<int>(track.keys.size()); ++i) {
      if (std::fabs(track.keys[static_cast<size_t>(i)].time - clamped_time) <=
          upsert_epsilon) {
        track.keys[static_cast<size_t>(i)].value = eastl::move(clean_value);
        result_index = i;
        break;
      }
    }
  }
  if (result_index < 0) {
    AnimationKeyframe key{};
    key.time = clamped_time;
    key.value = eastl::move(clean_value);
    result_index = stableInsertKeyByTime(track.keys, eastl::move(key));
  }

  expandDurationIfNeeded(clamped_time);
  if (out_index != nullptr) {
    *out_index = result_index;
  }
  commitChange("Add Keyframe", before);
  return true;
}

bool AnimationClipDocument::deleteKeyframe(const eastl::string& bone,
                                           AnimationChannel channel,
                                           int key_index) {
  if (!canMutate()) {
    return false;
  }
  const int track_index = findTrackIndexMutable(bone, channel);
  if (track_index < 0) {
    return false;
  }
  AnimationTrack& track = m_clip.tracks[static_cast<size_t>(track_index)];
  if (key_index < 0 || key_index >= static_cast<int>(track.keys.size())) {
    return false;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  track.keys.erase(track.keys.begin() + key_index);
  commitChange("Delete Keyframe", before);
  return true;
}

bool AnimationClipDocument::setKeyframeTime(const eastl::string& bone,
                                            AnimationChannel channel,
                                            int key_index, float new_time,
                                            int* out_new_index) {
  if (!canMutate() || !std::isfinite(new_time)) {
    return false;
  }
  const int track_index = findTrackIndexMutable(bone, channel);
  if (track_index < 0) {
    return false;
  }
  AnimationTrack& track = m_clip.tracks[static_cast<size_t>(track_index)];
  if (key_index < 0 || key_index >= static_cast<int>(track.keys.size())) {
    return false;
  }
  const float clamped_time = new_time < 0.0f ? 0.0f : new_time;
  if (std::fabs(track.keys[static_cast<size_t>(key_index)].time - clamped_time) <
      1.0e-7f) {
    if (out_new_index != nullptr) {
      *out_new_index = key_index;
    }
    return true;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  const int new_index =
      stableRepositionKeyByTime(track.keys, key_index, clamped_time);
  expandDurationIfNeeded(clamped_time);
  if (out_new_index != nullptr) {
    *out_new_index = new_index;
  }
  commitChange("Move Keyframe", before);
  return true;
}

bool AnimationClipDocument::setKeyframeTranslation(const eastl::string& bone,
                                                   int key_index,
                                                   const Vec3& translation) {
  if (!canMutate() || !isFiniteVec3(translation)) {
    return false;
  }
  const int track_index =
      findTrackIndexMutable(bone, AnimationChannel::Translation);
  if (track_index < 0) {
    return false;
  }
  AnimationTrack& track = m_clip.tracks[static_cast<size_t>(track_index)];
  if (key_index < 0 || key_index >= static_cast<int>(track.keys.size())) {
    return false;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  track.keys[static_cast<size_t>(key_index)].value = {
      translation.x, translation.y, translation.z};
  commitChange("Edit Position Keyframe", before);
  return true;
}

bool AnimationClipDocument::setKeyframeRotationQuat(
    const eastl::string& bone, int key_index, const Quat& rotation_xyzw_quat) {
  if (!canMutate() || !isFiniteQuat(rotation_xyzw_quat)) {
    return false;
  }
  const int track_index =
      findTrackIndexMutable(bone, AnimationChannel::Rotation);
  if (track_index < 0) {
    return false;
  }
  AnimationTrack& track = m_clip.tracks[static_cast<size_t>(track_index)];
  if (key_index < 0 || key_index >= static_cast<int>(track.keys.size())) {
    return false;
  }
  const Quat q = safeNormalizeQuat(rotation_xyzw_quat);
  AnimationClipData before;
  captureBeforeChange(before);
  track.keys[static_cast<size_t>(key_index)].value = {q.x, q.y, q.z, q.w};
  commitChange("Edit Rotation Keyframe", before);
  return true;
}

bool AnimationClipDocument::setKeyframeRotationEulerDegrees(
    const eastl::string& bone, int key_index, const Vec3& euler_degrees) {
  if (!canMutate() || !isFiniteVec3(euler_degrees)) {
    return false;
  }
  const Quat q =
      safeNormalizeQuat(SceneSerializer::rotationFromEulerDegrees(euler_degrees));
  return setKeyframeRotationQuat(bone, key_index, q);
}

bool AnimationClipDocument::setKeyframeScale(const eastl::string& bone,
                                             int key_index,
                                             const Vec3& scale) {
  if (!canMutate() || !isFiniteVec3(scale)) {
    return false;
  }
  const int track_index = findTrackIndexMutable(bone, AnimationChannel::Scale);
  if (track_index < 0) {
    return false;
  }
  AnimationTrack& track = m_clip.tracks[static_cast<size_t>(track_index)];
  if (key_index < 0 || key_index >= static_cast<int>(track.keys.size())) {
    return false;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  track.keys[static_cast<size_t>(key_index)].value = {scale.x, scale.y, scale.z};
  commitChange("Edit Scale Keyframe", before);
  return true;
}

bool AnimationClipDocument::setDuration(float duration) {
  if (!canMutate() || !std::isfinite(duration)) {
    return false;
  }
  const float min_duration = maxKeyTime();
  const float clamped = duration < min_duration ? min_duration : duration;
  if (std::fabs(m_clip.duration - clamped) < 1.0e-7f) {
    return true;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  m_clip.duration = clamped;
  commitChange("Set Clip Duration", before);
  return true;
}

bool AnimationClipDocument::addMethodKey(const eastl::string& name, float time,
                                         const eastl::vector<float>& args,
                                         int* out_index) {
  if (!canMutate() || !isValidTrimmedName(name) || !std::isfinite(time) ||
      !areAllFloatsFinite(args)) {
    return false;
  }
  const float clamped_time = time < 0.0f ? 0.0f : time;
  AnimationClipData before;
  captureBeforeChange(before);

  AnimationMethodKey key{};
  key.name = name;
  key.time = clamped_time;
  key.args = args;
  const int inserted = stableInsertKeyByTime(m_clip.method_keys, eastl::move(key));
  expandDurationIfNeeded(clamped_time);
  if (out_index != nullptr) {
    *out_index = inserted;
  }
  commitChange("Add Method Event", before);
  return true;
}

bool AnimationClipDocument::deleteMethodKey(int index) {
  if (!canMutate()) {
    return false;
  }
  if (index < 0 || index >= static_cast<int>(m_clip.method_keys.size())) {
    return false;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  m_clip.method_keys.erase(m_clip.method_keys.begin() + index);
  commitChange("Delete Method Event", before);
  return true;
}

bool AnimationClipDocument::setMethodKeyTime(int index, float new_time,
                                             int* out_new_index) {
  if (!canMutate() || !std::isfinite(new_time)) {
    return false;
  }
  if (index < 0 || index >= static_cast<int>(m_clip.method_keys.size())) {
    return false;
  }
  const float clamped_time = new_time < 0.0f ? 0.0f : new_time;
  if (std::fabs(m_clip.method_keys[static_cast<size_t>(index)].time -
                clamped_time) < 1.0e-7f) {
    if (out_new_index != nullptr) {
      *out_new_index = index;
    }
    return true;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  const int new_index =
      stableRepositionKeyByTime(m_clip.method_keys, index, clamped_time);
  expandDurationIfNeeded(clamped_time);
  if (out_new_index != nullptr) {
    *out_new_index = new_index;
  }
  commitChange("Move Method Event", before);
  return true;
}

bool AnimationClipDocument::setMethodKeyName(int index,
                                             const eastl::string& name) {
  if (!canMutate() || !isValidTrimmedName(name)) {
    return false;
  }
  if (index < 0 || index >= static_cast<int>(m_clip.method_keys.size())) {
    return false;
  }
  AnimationMethodKey& key = m_clip.method_keys[static_cast<size_t>(index)];
  if (key.name == name) {
    return true;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  key.name = name;
  commitChange("Rename Method Event", before);
  return true;
}

bool AnimationClipDocument::setMethodKeyArgs(int index,
                                             const eastl::vector<float>& args) {
  if (!canMutate() || !areAllFloatsFinite(args)) {
    return false;
  }
  if (index < 0 || index >= static_cast<int>(m_clip.method_keys.size())) {
    return false;
  }
  AnimationMethodKey& key = m_clip.method_keys[static_cast<size_t>(index)];
  if (key.args == args) {
    return true;
  }
  AnimationClipData before;
  captureBeforeChange(before);
  key.args = args;
  commitChange("Edit Method Event Args", before);
  return true;
}

bool AnimationClipDocument::updateMethodKey(int index,
                                            const AnimationMethodKey& key,
                                            int* out_new_index) {
  if (!canMutate() || !isValidTrimmedName(key.name) ||
      !std::isfinite(key.time) || !areAllFloatsFinite(key.args)) {
    return false;
  }
  if (index < 0 || index >= static_cast<int>(m_clip.method_keys.size())) {
    return false;
  }
  const float clamped_time = key.time < 0.0f ? 0.0f : key.time;
  AnimationClipData before;
  captureBeforeChange(before);
  AnimationMethodKey& slot = m_clip.method_keys[static_cast<size_t>(index)];
  slot.name = key.name;
  slot.args = key.args;
  const int new_index =
      stableRepositionKeyByTime(m_clip.method_keys, index, clamped_time);
  expandDurationIfNeeded(clamped_time);
  if (out_new_index != nullptr) {
    *out_new_index = new_index;
  }
  commitChange("Edit Method Event", before);
  return true;
}

bool AnimationClipDocument::save(FileSystem& file_system) {
  if (!canMutate() || m_virtual_path.empty() ||
      !endsWithNativeAnimationClipAsset(m_virtual_path)) {
    return false;
  }
  if (m_dragging) {
    endDrag();
  }
  while (m_transaction_depth > 0) {
    endTransaction();
  }
  const float min_duration = maxKeyTime();
  if (m_clip.duration < min_duration) {
    m_clip.duration = min_duration;
  }
  m_clip.coordinate_space = AnimationClipCoordinateSpace::EngineZUp;

  const eastl::string yaml_text = AssetYaml::serializeNativeAnimationClipAsset(
      m_guid, m_clip, m_duplicated_from_guid);
  const std::filesystem::path abs_path =
      resolveVirtualFile(file_system, m_virtual_path);
  file_system.ensureParentDirectory(abs_path);
  if (!file_system.writeText(abs_path, yaml_text)) {
    return false;
  }
  m_save_baseline = m_undo_cursor;
  ++m_revision;
  return true;
}

eastl::string AnimationClipDocument::generateUniqueEditableClipPath(
    FileSystem& file_system, const AssetRegistry& asset_registry,
    const eastl::string& preferred_folder_virtual,
    const eastl::string& base_stem) {
  eastl::string clean_stem = stripCopySuffix(sanitizeFileStem(base_stem));
  eastl::string folder = preferred_folder_virtual;
  normalizeSlashes(folder);
  while (!folder.empty() && folder.back() == '/') {
    folder.pop_back();
  }
  if (folder.empty()) {
    folder = "assets/Animations";
  }

  auto try_candidate = [&](const eastl::string& file_stem) -> eastl::string {
    eastl::string file_name = file_stem;
    file_name.append(".anim.asset");
    const eastl::string candidate_virtual = joinVirtual(folder, file_name);
    if (!asset_registry.findGuidForPath(candidate_virtual).empty()) {
      return {};
    }
    const std::filesystem::path candidate_abs =
        resolveVirtualFile(file_system, candidate_virtual);
    if (file_system.exists(candidate_abs)) {
      return {};
    }
    return candidate_virtual;
  };

  eastl::string first = clean_stem;
  first.append("_copy");
  eastl::string candidate = try_candidate(first);
  if (!candidate.empty()) {
    return candidate;
  }
  for (uint32_t i = 2; i < 10000; ++i) {
    char num_buf[32];
    std::snprintf(num_buf, sizeof(num_buf), "_copy_%u", i);
    eastl::string indexed = clean_stem;
    indexed.append(num_buf);
    candidate = try_candidate(indexed);
    if (!candidate.empty()) {
      return candidate;
    }
  }
  return {};
}

bool AnimationClipDocument::duplicateToEditableAsset(
    FileSystem& file_system, AssetRegistry& asset_registry,
    const eastl::string& preferred_folder_virtual, eastl::string& out_new_guid,
    eastl::string& out_new_virtual_path) {
  out_new_guid.clear();
  out_new_virtual_path.clear();
  if (!m_open) {
    return false;
  }

  eastl::string base_stem = animationClipStemFromDescriptorPath(m_virtual_path);
  if (base_stem.empty()) {
    base_stem = m_clip.name.empty() ? eastl::string("clip") : m_clip.name;
  }

  eastl::string folder = preferred_folder_virtual;
  if (folder.empty()) {
    folder = "assets/Animations";
  }
  const eastl::string new_virtual_path =
      generateUniqueEditableClipPath(file_system, asset_registry, folder,
                                     base_stem);
  if (new_virtual_path.empty()) {
    return false;
  }

  const eastl::string new_guid = asset_registry.allocateGuid();
  if (new_guid.empty()) {
    return false;
  }

  AnimationClipData cloned = m_clip;
  const float min_duration = maxKeyTime();
  if (cloned.duration < min_duration) {
    cloned.duration = min_duration;
  }
  cloned.coordinate_space = AnimationClipCoordinateSpace::EngineZUp;
  cloned.name = animationClipStemFromDescriptorPath(new_virtual_path);
  if (cloned.name.empty()) {
    cloned.name = m_clip.name;
  }

  const eastl::string old_guid = m_guid;
  const eastl::string yaml_text =
      AssetYaml::serializeNativeAnimationClipAsset(new_guid, cloned, old_guid);
  const std::filesystem::path abs_path =
      resolveVirtualFile(file_system, new_virtual_path);
  file_system.ensureParentDirectory(abs_path);
  if (!file_system.writeText(abs_path, yaml_text)) {
    return false;
  }

  if (!asset_registry.registerAsset(new_guid, new_virtual_path)) {
    std::error_code ec;
    std::filesystem::remove(abs_path, ec);
    return false;
  }
  asset_registry.save();

  m_guid = new_guid;
  m_virtual_path = new_virtual_path;
  m_clip = eastl::move(cloned);
  m_origin_kind = AnimationClipOriginKind::NativeEditable;
  m_read_only = false;
  m_read_only_reason.clear();
  m_source_virtual_path.clear();
  m_duplicated_from_guid = old_guid;
  m_history.clear();
  m_undo_cursor = 0;
  m_save_baseline = 0;
  m_dragging = false;
  m_drag_mutated = false;
  m_drag_label.clear();
  m_transaction_depth = 0;
  m_transaction_mutated = false;
  m_transaction_label.clear();
  ++m_revision;

  out_new_guid = new_guid;
  out_new_virtual_path = new_virtual_path;
  return true;
}

}  // namespace Blunder
