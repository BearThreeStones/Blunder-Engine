#pragma once

#include <cstdint>

#include "runtime/core/base/core_export.h"
#include "runtime/core/math/math_types.h"

namespace Blunder {

struct DogWalkAuthoredDirectional {
  const char* name;
  const char* parent_area;
  Vec3 position;
  Vec3 emit;
  Vec3 color;
  float energy;
  int shadows;
  int illuminate_and_shadows;
};

struct DogWalkAuthoredSpot {
  const char* name;
  const char* parent_area;
  Vec3 position;
  Vec3 emit;
  Vec3 color;
  float energy;
  float range;
  float outer_cone_degrees;
  int negative;
};

struct DogWalkAuthoredLightArea {
  const char* name;
  int invert;
  float fade_time;
  float dimming_target_factor;
};

struct DogWalkAuthoredAreaVolume {
  const char* area_name;
  Vec3 center;
  float radius;
  float half_height;
};

BLUNDER_CORE_API
extern const DogWalkAuthoredDirectional k_dogwalk_directionals[];
BLUNDER_CORE_API
extern const uint32_t k_dogwalk_directional_count;
BLUNDER_CORE_API
extern const DogWalkAuthoredSpot k_dogwalk_spots[];
BLUNDER_CORE_API
extern const uint32_t k_dogwalk_spot_count;
BLUNDER_CORE_API
extern const DogWalkAuthoredLightArea k_dogwalk_light_areas[];
BLUNDER_CORE_API
extern const uint32_t k_dogwalk_light_area_count;
BLUNDER_CORE_API
extern const DogWalkAuthoredAreaVolume k_dogwalk_area_volumes[];
BLUNDER_CORE_API
extern const uint32_t k_dogwalk_area_volume_count;

}  // namespace Blunder
