#include "runtime/core/object/skeleton.h"

#include <chrono>

#include <glm/gtc/matrix_inverse.hpp>

#include "runtime/core/debug/physics_frame_trace.h"

namespace Blunder {

namespace {

bool g_time_pose_rebuild = false;

double elapsedMs(std::chrono::steady_clock::time_point t0) {
  return std::chrono::duration<double, std::milli>(
             std::chrono::steady_clock::now() - t0)
      .count();
}

}  // namespace

void Skeleton::clear() {
  m_bones.clear();
  m_global_pose_cache.clear();
  m_matrix_palette.clear();
  m_pose_buffers_valid = false;
  m_name_to_index.clear();
  m_name_index_dirty = true;
}

int Skeleton::addBone(eastl::string name, int parent_index) {
  if (parent_index >= static_cast<int>(m_bones.size())) {
    return -1;
  }
  Bone bone;
  bone.name = eastl::move(name);
  bone.parent_index = parent_index;
  bone.pose_local = bone.rest_local;
  m_bones.push_back(eastl::move(bone));
  invalidatePoseBuffers();
  invalidateNameIndex();
  return static_cast<int>(m_bones.size()) - 1;
}

void Skeleton::invalidateNameIndex() {
  m_name_index_dirty = true;
}

void Skeleton::ensureNameIndex() const {
  if (!m_name_index_dirty) {
    return;
  }
  m_name_to_index.clear();
  m_name_to_index.reserve(m_bones.size());
  for (size_t i = 0; i < m_bones.size(); ++i) {
    // insert/emplace keeps the first index when names collide.
    m_name_to_index.emplace(m_bones[i].name, static_cast<int>(i));
  }
  m_name_index_dirty = false;
}

int Skeleton::findBoneIndex(const eastl::string& name) const {
  BehaviourFrameTrace& trace = BehaviourFrameTrace::current();
  if (!trace.in_advance) {
    ensureNameIndex();
    const auto it = m_name_to_index.find(name);
    if (it == m_name_to_index.end()) {
      return -1;
    }
    return it->second;
  }
  const auto t0 = std::chrono::steady_clock::now();
  ensureNameIndex();
  const auto it = m_name_to_index.find(name);
  const int index = it == m_name_to_index.end() ? -1 : it->second;
  trace.anim_sample_find_bone_ms += elapsedMs(t0);
  ++trace.anim_sample_find_bone_n;
  return index;
}

const eastl::string& Skeleton::getBoneName(size_t index) const {
  static const eastl::string k_empty;
  if (index >= m_bones.size()) {
    return k_empty;
  }
  return m_bones[index].name;
}

int Skeleton::getParentIndex(size_t index) const {
  if (index >= m_bones.size()) {
    return -1;
  }
  return m_bones[index].parent_index;
}

void Skeleton::setParentIndex(size_t index, int parent_index) {
  if (index >= m_bones.size()) {
    return;
  }
  if (parent_index >= static_cast<int>(m_bones.size()) ||
      parent_index == static_cast<int>(index)) {
    return;
  }
  m_bones[index].parent_index = parent_index;
  invalidatePoseBuffers();
}

void Skeleton::setBoneRestLocal(size_t index, const BoneTransform& transform) {
  if (index >= m_bones.size()) {
    return;
  }
  m_bones[index].rest_local = transform;
}

BoneTransform Skeleton::getBoneRestLocal(size_t index) const {
  if (index >= m_bones.size()) {
    return {};
  }
  return m_bones[index].rest_local;
}

void Skeleton::setBonePoseLocal(size_t index, const BoneTransform& transform) {
  if (index >= m_bones.size()) {
    return;
  }
  m_bones[index].pose_local = transform;
  invalidatePoseBuffers();
}

BoneTransform Skeleton::getBonePoseLocal(size_t index) const {
  if (index >= m_bones.size()) {
    return {};
  }
  return m_bones[index].pose_local;
}

void Skeleton::setBoneInverseBind(size_t index, const Mat4& matrix) {
  if (index >= m_bones.size()) {
    return;
  }
  m_bones[index].inverse_bind = matrix;
  invalidatePoseBuffers();
}

Mat4 Skeleton::getBoneInverseBind(size_t index) const {
  if (index >= m_bones.size()) {
    return Mat4(1.0f);
  }
  return m_bones[index].inverse_bind;
}

void Skeleton::rebuildInverseBindsFromRest() {
  for (size_t i = 0; i < m_bones.size(); ++i) {
    m_bones[i].inverse_bind = glm::inverse(getBoneGlobalRestMatrix(i));
  }
  invalidatePoseBuffers();
}

Mat4 Skeleton::getBoneGlobalRestMatrix(size_t index) const {
  return computeGlobalMatrix(index, false);
}

Mat4 Skeleton::getBoneGlobalPoseMatrix(size_t index) const {
  if (index >= m_bones.size()) {
    return Mat4(1.0f);
  }
  if (m_pose_buffers_valid && index < m_global_pose_cache.size()) {
    return m_global_pose_cache[index];
  }
  return computeGlobalMatrix(index, true);
}

void Skeleton::resetPoseToRest() {
  for (Bone& bone : m_bones) {
    bone.pose_local = bone.rest_local;
  }
  invalidatePoseBuffers();
}

void Skeleton::invalidatePoseBuffers() {
  m_pose_buffers_valid = false;
}

void Skeleton::rebuildPoseBuffers() {
  const size_t count = m_bones.size();
  BehaviourFrameTrace& trace = BehaviourFrameTrace::current();
  const bool time_split = trace.in_advance;
  const bool previous_rebuild = trace.in_pose_rebuild;
  const bool previous_time = g_time_pose_rebuild;
  if (time_split) {
    trace.in_pose_rebuild = true;
    g_time_pose_rebuild = true;
  }

  double resize_ms = 0;
  if (time_split) {
    const auto resize_t0 = std::chrono::steady_clock::now();
    m_global_pose_cache.resize(count);
    m_matrix_palette.resize(count);
    resize_ms = elapsedMs(resize_t0);
  } else {
    m_global_pose_cache.resize(count);
    m_matrix_palette.resize(count);
  }

  double global_ms = 0;
  double palette_ms = 0;
  eastl::vector<char> filled(count, 0);
  // Parents may have a higher index than children (glTF skin joint order).
  // One tree pass: each bone converts local TRS once, then parent * local once.
  if (time_split) {
    const auto global_t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < count; ++i) {
      fillGlobalPose(i, filled.data());
    }
    global_ms = elapsedMs(global_t0);
    const auto palette_t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < count; ++i) {
      m_matrix_palette[i] =
          m_global_pose_cache[i] * m_bones[i].inverse_bind;
    }
    palette_ms = elapsedMs(palette_t0);
  } else {
    for (size_t i = 0; i < count; ++i) {
      fillGlobalPose(i, filled.data());
    }
    for (size_t i = 0; i < count; ++i) {
      m_matrix_palette[i] =
          m_global_pose_cache[i] * m_bones[i].inverse_bind;
    }
  }
  m_pose_buffers_valid = true;
  if (time_split) {
    trace.anim_rebuild_resize_ms += resize_ms;
    trace.anim_rebuild_global_ms += global_ms;
    trace.anim_rebuild_palette_ms += palette_ms;
    trace.anim_rebuild_bones += static_cast<uint32_t>(count);
    trace.in_pose_rebuild = previous_rebuild;
    g_time_pose_rebuild = previous_time;
  }
}

Mat4 Skeleton::getBoneSkinMatrix(size_t index) const {
  if (!m_pose_buffers_valid || index >= m_matrix_palette.size()) {
    if (index >= m_bones.size()) {
      return Mat4(1.0f);
    }
    return computeGlobalMatrix(index, true) * m_bones[index].inverse_bind;
  }
  return m_matrix_palette[index];
}

Mat4 Skeleton::boneTransformToMatrix(const BoneTransform& transform) {
  const Mat4 translation = glm::translate(Mat4(1.0f), transform.translation);
  const Mat4 rotation = glm::mat4_cast(transform.rotation);
  const Mat4 scale = glm::scale(Mat4(1.0f), transform.scale);
  return translation * rotation * scale;
}

void Skeleton::fillGlobalPose(size_t index, char* filled) {
  if (index >= m_bones.size() || filled == nullptr || filled[index] != 0) {
    return;
  }
  const Bone& bone = m_bones[index];
  Mat4 local;
  if (g_time_pose_rebuild) {
    BehaviourFrameTrace& trace = BehaviourFrameTrace::current();
    ++trace.anim_rebuild_global_calls;
    const auto local_t0 = std::chrono::steady_clock::now();
    local = boneTransformToMatrix(bone.pose_local);
    trace.anim_rebuild_local_ms += elapsedMs(local_t0);
  } else {
    local = boneTransformToMatrix(bone.pose_local);
  }
  if (bone.parent_index >= 0) {
    const size_t parent = static_cast<size_t>(bone.parent_index);
    Mat4 parent_mat(1.0f);
    if (parent < m_bones.size()) {
      fillGlobalPose(parent, filled);
      parent_mat = m_global_pose_cache[parent];
    }
    if (g_time_pose_rebuild) {
      const auto mul_t0 = std::chrono::steady_clock::now();
      m_global_pose_cache[index] = parent_mat * local;
      BehaviourFrameTrace::current().anim_rebuild_parent_ms += elapsedMs(mul_t0);
    } else {
      m_global_pose_cache[index] = parent_mat * local;
    }
  } else {
    m_global_pose_cache[index] = local;
  }
  filled[index] = 1;
}

Mat4 Skeleton::computeGlobalMatrix(size_t index, bool use_pose) const {
  if (index >= m_bones.size()) {
    return Mat4(1.0f);
  }
  const Bone& bone = m_bones[index];
  if (!g_time_pose_rebuild) {
    const Mat4 local =
        boneTransformToMatrix(use_pose ? bone.pose_local : bone.rest_local);
    if (bone.parent_index >= 0) {
      return computeGlobalMatrix(static_cast<size_t>(bone.parent_index),
                                 use_pose) *
             local;
    }
    return local;
  }

  BehaviourFrameTrace& trace = BehaviourFrameTrace::current();
  ++trace.anim_rebuild_global_calls;
  const auto local_t0 = std::chrono::steady_clock::now();
  const Mat4 local =
      boneTransformToMatrix(use_pose ? bone.pose_local : bone.rest_local);
  trace.anim_rebuild_local_ms += elapsedMs(local_t0);
  if (bone.parent_index >= 0) {
    const Mat4 parent = computeGlobalMatrix(
        static_cast<size_t>(bone.parent_index), use_pose);
    const auto mul_t0 = std::chrono::steady_clock::now();
    const Mat4 out = parent * local;
    trace.anim_rebuild_parent_ms += elapsedMs(mul_t0);
    return out;
  }
  return local;
}

}  // namespace Blunder
