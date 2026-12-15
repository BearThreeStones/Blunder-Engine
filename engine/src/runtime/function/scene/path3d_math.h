#pragma once

#include <cmath>

#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"

#include <glm/gtc/quaternion.hpp>

namespace Blunder {

inline Vec3 sampleBakedPath(const eastl::vector<Vec3>& samples, float length,
                            float progress, Vec3* out_tangent) {
  if (samples.empty()) {
    if (out_tangent != nullptr) {
      *out_tangent = Vec3(1.0f, 0.0f, 0.0f);
    }
    return Vec3(0.0f);
  }
  if (samples.size() == 1 || length <= 1e-5f) {
    if (out_tangent != nullptr) {
      *out_tangent = Vec3(1.0f, 0.0f, 0.0f);
    }
    return samples[0];
  }
  float d = std::fmod(progress, length);
  if (d < 0.0f) {
    d += length;
  }
  float acc = 0.0f;
  for (size_t i = 0; i < samples.size(); ++i) {
    const Vec3& a = samples[i];
    const Vec3& b = samples[(i + 1) % samples.size()];
    const float seg = glm::length(b - a);
    if (acc + seg >= d || i + 1 == samples.size()) {
      const float t = seg > 1e-5f ? (d - acc) / seg : 0.0f;
      if (out_tangent != nullptr) {
        *out_tangent = seg > 1e-5f ? (b - a) / seg : Vec3(1.0f, 0.0f, 0.0f);
      }
      return a + (b - a) * glm::clamp(t, 0.0f, 1.0f);
    }
    acc += seg;
  }
  if (out_tangent != nullptr) {
    *out_tangent = Vec3(1.0f, 0.0f, 0.0f);
  }
  return samples.back();
}

inline Quat lookAlongXY(const Vec3& tangent) {
  Vec3 dir = tangent;
  dir.z = 0.0f;
  const float len = glm::length(dir);
  if (len <= 1e-5f) {
    return glm::identity<Quat>();
  }
  dir /= len;
  const float yaw = std::atan2(dir.y, dir.x);
  return glm::angleAxis(yaw, Vec3(0.0f, 0.0f, 1.0f));
}

}  // namespace Blunder
