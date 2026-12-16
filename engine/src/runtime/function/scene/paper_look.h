#pragma once

#include "runtime/core/math/math_types.h"

namespace Blunder {

/// Godot shader globals `chocomel_position` / `pinda_position`.
struct PaperLookGlobals {
  Vec3 chocomel_position{0.0f};
  Vec3 pinda_position{0.0f};
};

inline float paperProximityWear(const Vec3& world_position,
                                const PaperLookGlobals& globals) {
  const Vec3 choc = world_position - globals.chocomel_position;
  const Vec3 pinda = world_position - globals.pinda_position;
  const float d0 = glm::length(Vec3(choc.x, choc.y, 0.0f));
  const float d1 = glm::length(Vec3(pinda.x, pinda.y, 0.0f));
  const float d = d0 < d1 ? d0 : d1;
  return glm::clamp(1.0f - d / 2.0f, 0.0f, 1.0f);
}

}  // namespace Blunder
