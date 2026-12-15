#pragma once

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"

#include <cstdint>
#include <cstring>

namespace Blunder {

class SceneInstance;

/// Area groups. Ice is checked before Snow.
enum class TerrainKind : uint8_t {
  None = 0,
  Snow = 1,
  Ice = 2,
};

inline constexpr float kTerrainRayLift = 3.0f;
inline constexpr float kTerrainRayLength = 5.0f;
/// Godot Layer 5. Solid cover on other layers must not hide terrain areas.
inline constexpr uint32_t kTerrainAreaLayerMask = 16u;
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

/// Downward area ray. Layer 5 first, then any area. Ice wins over snow.
TerrainKind probeTerrain(SceneInstance& scene, const Vec3& position);

}  // namespace Blunder
