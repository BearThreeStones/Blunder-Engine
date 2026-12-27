#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"

namespace Blunder {

/// CPU stamps for GPUParticles snow (billboard) and MultiMesh footprints
/// (ground quads). Overlay consumes this list each frame.
struct ParticleStamp {
  Vec3 position{0.0f};
  Vec3 color{1.0f};
  float size{0.2f};
  float alpha{1.0f};
  /// 0 = camera billboard (snow), 1 = XY ground quad (footprint).
  int kind{0};
};

class BLUNDER_CORE_API ParticleDraw final {
 public:
  static void reset();
  static void stamp(const ParticleStamp& stamp);
  static const eastl::vector<ParticleStamp>& stamps();
  static uint32_t count();
};

}  // namespace Blunder
