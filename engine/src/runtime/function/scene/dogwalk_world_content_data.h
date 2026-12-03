#pragma once

#include <cstdint>

#include "runtime/core/math/math_types.h"

namespace Blunder {

struct DogWalkAuthoredXform {
  Vec3 position;
  Quat rotation;
  Vec3 scale;
};

struct DogWalkAuthoredBird {
  const char* name;
  int type;
  int custom_rotation;
  DogWalkAuthoredXform xform;
};

struct DogWalkAuthoredCarp {
  const char* name;
  DogWalkAuthoredXform xform;
};

struct DogWalkAuthoredCollectible {
  const char* name;
  int item_id;
  DogWalkAuthoredXform xform;
};

struct DogWalkAuthoredCameraShot {
  const char* name;
  int ending;
  float fov_degrees;
  float far_clip;
  DogWalkAuthoredXform xform;
};

struct DogWalkAuthoredCurvePoint {
  Vec3 position;
  Vec3 in_handle;
  Vec3 out_handle;
};

extern const DogWalkAuthoredBird k_dogwalk_birds[];
extern const uint32_t k_dogwalk_bird_count;
extern const DogWalkAuthoredCarp k_dogwalk_carps[];
extern const uint32_t k_dogwalk_carp_count;
extern const DogWalkAuthoredCollectible k_dogwalk_collectibles[];
extern const uint32_t k_dogwalk_collectible_count;
extern const DogWalkAuthoredCameraShot k_dogwalk_camera_shots[];
extern const uint32_t k_dogwalk_camera_shot_count;
extern const DogWalkAuthoredCurvePoint k_dogwalk_carp_curve[];
extern const uint32_t k_dogwalk_carp_curve_count;
extern const DogWalkAuthoredXform k_dogwalk_snowman_xform;
extern const DogWalkAuthoredXform k_dogwalk_gate_xform;

}  // namespace Blunder
