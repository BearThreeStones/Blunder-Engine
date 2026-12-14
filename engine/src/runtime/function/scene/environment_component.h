#pragma once

#include "runtime/core/math/math_types.h"

namespace Blunder {

/// DogWalk WorldEnvironment Unique. SSAO / volumetric fog already have GPU
/// passes; this Unique turns them on for this world and carries sky / glow /
/// SSR / SDFGI / LUT parameters from world.tscn.
struct EnvironmentComponent final {
  bool enabled{true};
  bool sky_enabled{true};
  bool glow_enabled{true};
  bool ssr_enabled{true};
  bool sdfgi_enabled{true};
  bool lut_enabled{true};
  bool ssao_enabled{true};

  Vec3 sky_top{0.4042f, 0.502957f, 0.86f};
  Vec3 sky_horizon{0.605372f, 0.847798f, 1.0f};
  float sky_curve{0.166435f};
  float sky_energy{5.0f};
  float background_energy{0.5f};
  Vec3 background_color{0.28f, 0.484f, 1.0f};
  float sun_angle_max{5.91f};
  float sun_curve{0.344609f};

  float glow_strength{0.71f};
  float glow_bloom{0.09f};
  float glow_level3{1.43f};

  int ssr_max_steps{128};
  float ssr_fade_in{0.166435f};
  float ssr_fade_out{1.51572f};
  float ssr_depth_tolerance{0.21f};

  bool sdfgi_use_occlusion{true};
  float sdfgi_bounce_feedback{1.0f};
  float sdfgi_min_cell_size{0.14648438f};

  float ssao_radius{1.78f};
  float ssao_intensity{2.09f};
  float ssao_power{3.32871f};
  float ssao_strength{0.77f};
};

inline EnvironmentComponent dogWalkWorldEnvironment() {
  EnvironmentComponent env;
  return env;
}

}  // namespace Blunder
