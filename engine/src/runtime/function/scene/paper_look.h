#pragma once

#include <cmath>

#include "runtime/core/math/math_types.h"

namespace Blunder {

/// World-space focal points that drive subtle proximity paper-fiber wear in
/// `engine/shaders/deferred_lighting.slang`.
struct PaperLookGlobals {
  static constexpr int k_max_wear_foci = 2;
  Vec3 wear_foci[k_max_wear_foci]{Vec3(0.0f), Vec3(0.0f)};
};

inline Vec3 paperFiberColor() { return Vec3(0.95f, 0.93f, 0.87f); }

inline float paperProximityWear(const Vec3& world_position,
                                const PaperLookGlobals& globals) {
  const Vec3 delta0 = world_position - globals.wear_foci[0];
  const Vec3 delta1 = world_position - globals.wear_foci[1];
  const float d0 = glm::length(Vec3(delta0.x, delta0.y, 0.0f));
  const float d1 = glm::length(Vec3(delta1.x, delta1.y, 0.0f));
  const float d = d0 < d1 ? d0 : d1;
  return glm::clamp(1.0f - d / 2.0f, 0.0f, 1.0f);
}

/// Deterministic world-space paper fiber grain in [0, 1] matching `paperFiberNoise`
/// in `deferred_lighting.slang` (value noise across two octaves).
inline float paperFiberNoise(const Vec3& world_position) {
  auto hash31 = [](Vec3 p) -> float {
    p = glm::fract(p * 0.1031f);
    p += glm::dot(p, Vec3(p.y + 33.33f, p.z + 33.33f, p.x + 33.33f));
    return glm::fract((p.x + p.y) * p.z);
  };
  auto noise3 = [&](const Vec3& p) -> float {
    const Vec3 i = glm::floor(p);
    const Vec3 f = glm::fract(p);
    const Vec3 u = f * f * (Vec3(3.0f) - 2.0f * f);
    const float n000 = hash31(i + Vec3(0.0f, 0.0f, 0.0f));
    const float n100 = hash31(i + Vec3(1.0f, 0.0f, 0.0f));
    const float n010 = hash31(i + Vec3(0.0f, 1.0f, 0.0f));
    const float n110 = hash31(i + Vec3(1.0f, 1.0f, 0.0f));
    const float n001 = hash31(i + Vec3(0.0f, 0.0f, 1.0f));
    const float n101 = hash31(i + Vec3(1.0f, 0.0f, 1.0f));
    const float n011 = hash31(i + Vec3(0.0f, 1.0f, 1.0f));
    const float n111 = hash31(i + Vec3(1.0f, 1.0f, 1.0f));
    const float nx00 = glm::mix(n000, n100, u.x);
    const float nx10 = glm::mix(n010, n110, u.x);
    const float nx01 = glm::mix(n001, n101, u.x);
    const float nx11 = glm::mix(n011, n111, u.x);
    const float nxy0 = glm::mix(nx00, nx10, u.y);
    const float nxy1 = glm::mix(nx01, nx11, u.y);
    return glm::mix(nxy0, nxy1, u.z);
  };
  const float coarse = noise3(world_position * 4.5f);
  const float fine = noise3(world_position * 19.0f);
  return glm::clamp(coarse * 0.65f + fine * 0.35f, 0.0f, 1.0f);
}

inline float paperRoughnessWithWear(float base_roughness, float wear,
                                    float grain) {
  return glm::clamp(base_roughness + wear * 0.25f + grain * 0.08f, 0.04f, 1.0f);
}

inline void applyPaperSurfaceLook(const Vec3& albedo, float roughness,
                                  const Vec3& world_position,
                                  const PaperLookGlobals& globals,
                                  Vec3& out_albedo, float& out_roughness) {
  const float wear = paperProximityWear(world_position, globals);
  const float grain = paperFiberNoise(world_position);
  const float wear_mask = glm::clamp(wear * (0.75f + 0.5f * grain), 0.0f, 1.0f);
  const float grain_tint = (grain - 0.5f) * 0.08f;
  Vec3 paper_albedo = glm::clamp(albedo + Vec3(grain_tint), Vec3(0.0f), Vec3(1.0f));
  out_albedo = glm::mix(paper_albedo, paperFiberColor(), wear_mask * 0.28f);
  out_roughness = paperRoughnessWithWear(roughness, wear_mask, grain);
}

}  // namespace Blunder
