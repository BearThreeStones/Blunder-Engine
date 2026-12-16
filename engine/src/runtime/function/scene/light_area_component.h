#pragma once

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/entity_id.h"

namespace Blunder {

/// Godot `light_area.gd`. Cylinder volumes are engine Z-up (Godot Y-up
/// converted). Child lights lerp between authored * dimming_target and
/// authored using `factor` (0 = dim, 1 = full).
struct LightAreaVolume final {
  Vec3 center{0.0f};
  float radius{1.0f};
  float half_height{1.0f};
};

struct LightAreaComponent final {
  bool invert{false};
  float fade_time{5.0f};
  float dimming_target_factor{0.0f};
  float factor{0.0f};
  eastl::string area_name;
  eastl::vector<LightAreaVolume> volumes;
  eastl::vector<EntityId> lights;
  eastl::vector<float> authored_energy;
};

inline bool pointInLightAreaVolume(const LightAreaVolume& volume,
                                   const Vec3& point) {
  const float dx = point.x - volume.center.x;
  const float dy = point.y - volume.center.y;
  const float radial = dx * dx + dy * dy;
  const float r = volume.radius;
  if (radial > r * r) {
    return false;
  }
  return glm::abs(point.z - volume.center.z) <= volume.half_height;
}

inline bool pointInLightArea(const LightAreaComponent& area, const Vec3& point) {
  for (const LightAreaVolume& volume : area.volumes) {
    if (pointInLightAreaVolume(volume, point)) {
      return true;
    }
  }
  return false;
}

inline float dimmedLightEnergy(float authored, float dimming_target,
                               float factor) {
  const float t = glm::clamp(factor, 0.0f, 1.0f);
  return glm::mix(authored * dimming_target, authored, t);
}

inline void tickLightAreaFactor(LightAreaComponent& area, bool occupied,
                                float delta_time) {
  bool active = occupied;
  if (area.invert) {
    active = !occupied;
  }
  const float fade = area.fade_time > 1e-4f ? (1.0f / area.fade_time) : 1e6f;
  const float dir = active ? 1.0f : -1.0f;
  area.factor = glm::clamp(area.factor + fade * delta_time * dir, 0.0f, 1.0f);
}

}  // namespace Blunder
