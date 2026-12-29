#pragma once

#include <algorithm>

#include "EASTL/string.h"
#include "runtime/core/math/math_types.h"

namespace Blunder {

/// Scene-authored WorldEnvironment component controlling procedural sky, glow,
/// SSR, SDFGI, SSAO, tonemapping, and project-relative color grading LUT.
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
  float sky_cover_opacity{0.0f};
  float background_energy{0.5f};
  Vec3 background_color{0.28f, 0.484f, 1.0f};
  float sun_angle_max{5.91f};
  float sun_curve{0.344609f};
  float ambient_sky_contribution{1.0f};
  float ambient_energy{1.0f};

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

  /// 0 = Reinhard, 1 = AgX, 2 = ACES, 3 = Linear.
  int tonemap_mode{1};
  /// Project-relative path to a 3D LUT strip.
  eastl::string color_lut_path;
};

inline void sanitizeEnvironmentComponent(EnvironmentComponent& env) {
  env.sky_curve = std::max(env.sky_curve, 1e-4f);
  env.sky_energy = std::max(env.sky_energy, 0.0f);
  env.sky_cover_opacity = std::clamp(env.sky_cover_opacity, 0.0f, 1.0f);
  env.background_energy = std::max(env.background_energy, 0.0f);
  env.sun_angle_max = std::max(env.sun_angle_max, 0.0f);
  env.sun_curve = std::max(env.sun_curve, 1e-4f);
  env.ambient_sky_contribution =
      std::clamp(env.ambient_sky_contribution, 0.0f, 1.0f);
  env.ambient_energy = std::max(env.ambient_energy, 0.0f);
  env.glow_strength = std::max(env.glow_strength, 0.0f);
  env.glow_bloom = std::max(env.glow_bloom, 0.0f);
  env.glow_level3 = std::max(env.glow_level3, 0.0f);
  env.ssr_max_steps = std::clamp(env.ssr_max_steps, 1, 256);
  env.ssr_fade_in = std::max(env.ssr_fade_in, 0.0f);
  env.ssr_fade_out = std::max(env.ssr_fade_out, 0.0f);
  env.ssr_depth_tolerance = std::max(env.ssr_depth_tolerance, 1e-4f);
  env.sdfgi_bounce_feedback = std::max(env.sdfgi_bounce_feedback, 0.0f);
  env.sdfgi_min_cell_size = std::max(env.sdfgi_min_cell_size, 0.01f);
  env.ssao_radius = std::max(env.ssao_radius, 0.01f);
  env.ssao_intensity = std::max(env.ssao_intensity, 0.0f);
  env.ssao_power = std::max(env.ssao_power, 0.01f);
  env.ssao_strength = std::clamp(env.ssao_strength, 0.0f, 1.0f);
  env.tonemap_mode = std::clamp(env.tonemap_mode, 0, 3);
}

inline bool environmentComponentsEqual(const EnvironmentComponent& a,
                                       const EnvironmentComponent& b) {
  return a.enabled == b.enabled && a.sky_enabled == b.sky_enabled &&
         a.glow_enabled == b.glow_enabled && a.ssr_enabled == b.ssr_enabled &&
         a.sdfgi_enabled == b.sdfgi_enabled && a.lut_enabled == b.lut_enabled &&
         a.ssao_enabled == b.ssao_enabled && a.sky_top == b.sky_top &&
         a.sky_horizon == b.sky_horizon && a.sky_curve == b.sky_curve &&
         a.sky_energy == b.sky_energy &&
         a.sky_cover_opacity == b.sky_cover_opacity &&
         a.background_energy == b.background_energy &&
         a.background_color == b.background_color &&
         a.sun_angle_max == b.sun_angle_max && a.sun_curve == b.sun_curve &&
         a.ambient_sky_contribution == b.ambient_sky_contribution &&
         a.ambient_energy == b.ambient_energy &&
         a.glow_strength == b.glow_strength && a.glow_bloom == b.glow_bloom &&
         a.glow_level3 == b.glow_level3 && a.ssr_max_steps == b.ssr_max_steps &&
         a.ssr_fade_in == b.ssr_fade_in && a.ssr_fade_out == b.ssr_fade_out &&
         a.ssr_depth_tolerance == b.ssr_depth_tolerance &&
         a.sdfgi_use_occlusion == b.sdfgi_use_occlusion &&
         a.sdfgi_bounce_feedback == b.sdfgi_bounce_feedback &&
         a.sdfgi_min_cell_size == b.sdfgi_min_cell_size &&
         a.ssao_radius == b.ssao_radius &&
         a.ssao_intensity == b.ssao_intensity &&
         a.ssao_power == b.ssao_power && a.ssao_strength == b.ssao_strength &&
         a.tonemap_mode == b.tonemap_mode &&
         a.color_lut_path == b.color_lut_path;
}

inline EnvironmentComponent defaultWorldEnvironment(
    const char* color_lut_path = "") {
  EnvironmentComponent env;
  if (color_lut_path != nullptr && color_lut_path[0] != '\0') {
    env.color_lut_path = color_lut_path;
  }
  return env;
}

}  // namespace Blunder
