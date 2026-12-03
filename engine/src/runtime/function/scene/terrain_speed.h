#pragma once

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace Blunder {

/// Godot TerrainDetector groups: Ice is checked before Snow.
enum class TerrainKind : uint8_t {
  None = 0,
  Snow = 1,
  Ice = 2,
};

/// Godot `player.gd` Chocomel / Pinda numbers. Do not invent another curve.
inline constexpr float kChocomelSpeed = 5.5f;
inline constexpr float kChocomelAccel = 4.8f;
inline constexpr float kChocomelAccelIce = 1.0f;
inline constexpr float kPindaWalkGround = 3.0f;
inline constexpr float kPindaWalkSnow = 2.0f;
inline constexpr float kPindaWalkIce = 0.0f;
inline constexpr float kPindaPullCapGround = 4.0f;
inline constexpr float kPindaPullCapSnow = 1.5f;
inline constexpr float kPindaPullCapIce = 10.0f;
/// Godot terrain_detector.tscn: origin +3 up, target -5, areas only.
inline constexpr float kTerrainRayLift = 3.0f;
inline constexpr float kTerrainRayLength = 5.0f;
inline constexpr const char* kTerrainIceGroup = "TerrainIce";
inline constexpr const char* kTerrainSnowGroup = "TerrainSnow";

inline TerrainKind terrainKindFromGroupName(const char* name) {
  if (name == nullptr) {
    return TerrainKind::None;
  }
  if (std::strcmp(name, kTerrainIceGroup) == 0) {
    return TerrainKind::Ice;
  }
  if (std::strcmp(name, kTerrainSnowGroup) == 0) {
    return TerrainKind::Snow;
  }
  return TerrainKind::None;
}

inline TerrainKind terrainKindFromGroups(const eastl::vector<eastl::string>& groups) {
  bool snow = false;
  for (const eastl::string& group : groups) {
    if (group == kTerrainIceGroup) {
      return TerrainKind::Ice;
    }
    if (group == kTerrainSnowGroup) {
      snow = true;
    }
  }
  return snow ? TerrainKind::Snow : TerrainKind::None;
}

inline float pindaWalkSpeed(TerrainKind terrain) {
  switch (terrain) {
    case TerrainKind::Snow:
      return kPindaWalkSnow;
    case TerrainKind::Ice:
      return kPindaWalkIce;
    case TerrainKind::None:
    default:
      return kPindaWalkGround;
  }
}

inline float pindaPullCap(TerrainKind terrain) {
  switch (terrain) {
    case TerrainKind::Snow:
      return kPindaPullCapSnow;
    case TerrainKind::Ice:
      return kPindaPullCapIce;
    case TerrainKind::None:
    default:
      return kPindaPullCapGround;
  }
}

/// Godot chocomel.gd movement_logic: ice lerps velocity; otherwise lerp speed.
inline Vec2 integrateChocomelHorizontal(Vec2 current, Vec2 target, TerrainKind terrain,
                                        float dt) {
  if (dt <= 0.0f) {
    return current;
  }
  if (terrain == TerrainKind::Ice) {
    const float alpha = std::min(kChocomelAccelIce * dt, 1.0f);
    return current + (target - current) * alpha;
  }
  const float prev_len = glm::length(current);
  const float target_len = glm::length(target);
  const float alpha = std::min(kChocomelAccel * dt, 1.0f);
  const float new_len = prev_len + (target_len - prev_len) * alpha;
  if (target_len > 1e-5f) {
    return (target / target_len) * new_len;
  }
  if (prev_len > 1e-5f) {
    return (current / prev_len) * new_len;
  }
  return Vec2(0.0f);
}

}  // namespace Blunder
