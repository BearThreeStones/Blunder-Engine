#pragma once

#include <cmath>

#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/dogwalk_world_content_data.h"

namespace Blunder {

inline Vec3 cubicBezier(const Vec3& p0, const Vec3& p1, const Vec3& p2,
                        const Vec3& p3, float t) {
  const float u = 1.0f - t;
  return (u * u * u) * p0 + (3.0f * u * u * t) * p1 + (3.0f * u * t * t) * p2 +
         (t * t * t) * p3;
}

inline void bakeClosedBezierPath(const DogWalkAuthoredCurvePoint* points,
                                 uint32_t count, uint32_t samples_per_seg,
                                 eastl::vector<Vec3>& out_samples,
                                 float& out_length) {
  out_samples.clear();
  out_length = 0.0f;
  if (points == nullptr || count < 2 || samples_per_seg < 2) {
    return;
  }
  out_samples.reserve(count * samples_per_seg);
  for (uint32_t i = 0; i < count; ++i) {
    const DogWalkAuthoredCurvePoint& a = points[i];
    const DogWalkAuthoredCurvePoint& b = points[(i + 1) % count];
    const Vec3 p0 = a.position;
    const Vec3 p1 = a.position + a.out_handle;
    const Vec3 p2 = b.position + b.in_handle;
    const Vec3 p3 = b.position;
    for (uint32_t s = 0; s < samples_per_seg; ++s) {
      if (i > 0 && s == 0) {
        continue;
      }
      const float t = static_cast<float>(s) /
                      static_cast<float>(samples_per_seg);
      const Vec3 p = cubicBezier(p0, p1, p2, p3, t);
      if (!out_samples.empty()) {
        out_length += glm::length(p - out_samples.back());
      }
      out_samples.push_back(p);
    }
  }
  if (out_samples.size() >= 2) {
    out_length += glm::length(out_samples.front() - out_samples.back());
  }
}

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
