#include "runtime/function/render/volumetric_fog_math.h"

#include "EASTL/sort.h"
#include "EASTL/vector.h"

#include "runtime/core/math/geometry.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/gltf_unit_scale.h"
#include "runtime/function/scene/light_eval.h"
#include "runtime/function/scene/scene_instance.h"

namespace Blunder {

namespace {

/// Fog inject is a windowed range falloff with no `1/r^2`, so only the metre
/// authored `range` needs converting — intensity stays as authored. Never nudge
/// `world_position`: it already comes from `getWorldMatrix` in world units, and
/// promoting it by mesh scale teleports any light parked near the world origin.
void scaleFogLightRangeToWorld(EvaluatedLight& light, bool centimetre_world) {
  light.range = gltfMetreQuantityInWorld(light.range, centimetre_world);
}

}  // namespace

ActiveFog pickActiveFog(const SceneInstance& scene) {
  struct Candidate {
    EntityId id{k_invalid_entity_id};
    FogComponent fog{};
    float world_height_z{0.0f};
  };
  eastl::vector<Candidate> candidates;
  scene.forEachFog([&](EntityId id, const FogComponent& fog) {
    if (!scene.isActiveInHierarchy(id)) {
      return;
    }
    if (!fog.enabled || !fog.volumetric_enabled || fog.view_distance <= 0.0f) {
      return;
    }
    Candidate c;
    c.id = id;
    c.fog = fog;
    const Mat4 world = scene.getWorldMatrix(id);
    c.world_height_z = world[3][2];
    candidates.push_back(c);
  });
  eastl::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.id < b.id; });
  if (candidates.empty()) {
    return {};
  }
  ActiveFog out;
  out.entity_id = candidates[0].id;
  out.fog = candidates[0].fog;
  out.world_height_z = candidates[0].world_height_z;
  return out;
}

EntityId pickIlluminatingDirectional(const SceneInstance& scene) {
  struct Candidate {
    EntityId id{k_invalid_entity_id};
  };
  eastl::vector<Candidate> candidates;
  scene.forEachLight([&](EntityId id, const LightComponent& light) {
    if (!scene.isActiveInHierarchy(id)) {
      return;
    }
    if (!light.enabled || light.type != LightType::directional) {
      return;
    }
    if (!lightContributionIncludesIlluminate(light.contribution)) {
      return;
    }
    candidates.push_back(Candidate{id});
  });
  eastl::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.id < b.id; });
  if (candidates.empty()) {
    return k_invalid_entity_id;
  }
  return candidates[0].id;
}

size_t gatherFogDirectionalLights(const SceneInstance& scene,
                                  EvaluatedLight* out_lights,
                                  size_t out_capacity) {
  if (out_lights == nullptr || out_capacity == 0) {
    return 0;
  }
  struct Candidate {
    EntityId id{k_invalid_entity_id};
    const LightComponent* light{nullptr};
  };
  eastl::vector<Candidate> candidates;
  scene.forEachLight([&](EntityId id, const LightComponent& light) {
    if (!scene.isActiveInHierarchy(id)) {
      return;
    }
    if (!light.enabled || light.type != LightType::directional) {
      return;
    }
    if (!lightContributionIncludesIlluminate(light.contribution)) {
      return;
    }
    if (light.volumetric_fog_energy <= 1e-4f) {
      return;
    }
    candidates.push_back(Candidate{id, &light});
  });
  eastl::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.id < b.id; });
  const size_t count =
      candidates.size() < out_capacity ? candidates.size() : out_capacity;
  for (size_t i = 0; i < count; ++i) {
    fillEvaluatedLight(candidates[i].id, *candidates[i].light,
                       scene.getWorldMatrix(candidates[i].id), out_lights[i]);
  }
  return count;
}

glm::vec3 computeProceduralSkyFogAmbientRadiance(const EnvironmentComponent& env) {
  auto srgb_to_linear = [](float c) -> float {
    c = std::clamp(c, 0.0f, 1.0f);
    return (c <= 0.04045f) ? (c / 12.92f)
                           : std::pow((c + 0.055f) / 1.055f, 2.4f);
  };
  const glm::vec3 sky_top_lin(srgb_to_linear(env.sky_top.x),
                              srgb_to_linear(env.sky_top.y),
                              srgb_to_linear(env.sky_top.z));
  const glm::vec3 sky_horizon_lin(srgb_to_linear(env.sky_horizon.x),
                                  srgb_to_linear(env.sky_horizon.y),
                                  srgb_to_linear(env.sky_horizon.z));
  const float curve = std::max(env.sky_curve, 0.01f);
  const float energy = std::max(env.sky_energy, 0.0f);
  const float half_pi = 1.57079632679f;
  // Average upper hemisphere matching Godot's high-mip radiance cubemap sample
  // (Godot 4.4 `render_forward_clustered.cpp` multiplies radiance by bg_energy_multiplier).
  const float sample_z[5] = {1.0f, 0.70710678f, 0.45f, 0.25f, 0.08f};
  const float weights[5] = {0.20f, 0.25f, 0.25f, 0.20f, 0.10f};
  glm::vec3 sky_avg(0.0f);
  for (int i = 0; i < 5; ++i) {
    const float v_angle = std::acos(std::clamp(sample_z[i], -1.0f, 1.0f));
    const float c = std::clamp(1.0f - v_angle / half_pi, 0.0f, 1.0f);
    const float t =
        std::clamp(1.0f - std::pow(std::clamp(1.0f - c, 0.0f, 1.0f), 1.0f / curve),
                   0.0f, 1.0f);
    sky_avg += glm::mix(sky_horizon_lin, sky_top_lin, t) * weights[i];
  }
  const float sky_cover = std::clamp(env.sky_cover_opacity, 0.0f, 1.0f);
  // Match Godot 4.4 `sky_material.cpp` (`source_color` sRGB-to-linear decode).
  sky_avg += glm::vec3(srgb_to_linear(sky_cover));
  const float bg_energy = std::max(env.background_energy, 0.01f);
  const float sky_scale = std::clamp(env.ambient_sky_contribution, 0.0f, 1.0f) *
                          std::max(env.ambient_energy, 0.0f) * bg_energy;
  // Godot cubemap_filter.glsl normalizes by total weight (color /= color.w),
  // without an extra 1/PI factor.
  return sky_avg * energy * sky_scale;
}

size_t gatherFogLocalLights(const SceneInstance& scene, EvaluatedLight* out_lights,
                            size_t out_capacity) {
  if (out_lights == nullptr || out_capacity == 0) {
    return 0;
  }

  struct Candidate {
    EntityId id{k_invalid_entity_id};
    const LightComponent* light{nullptr};
  };
  eastl::vector<Candidate> candidates;
  scene.forEachLight([&](EntityId id, const LightComponent& light) {
    if (!scene.isActiveInHierarchy(id)) {
      return;
    }
    if (!light.enabled || light.negative ||
        !lightContributionIncludesIlluminate(light.contribution)) {
      return;
    }
    if (light.type != LightType::point && light.type != LightType::spot) {
      return;
    }
    candidates.push_back(Candidate{id, &light});
  });
  eastl::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.id < b.id; });

  const size_t count =
      candidates.size() < out_capacity ? candidates.size() : out_capacity;
  for (size_t i = 0; i < count; ++i) {
    fillEvaluatedLight(candidates[i].id, *candidates[i].light,
                       scene.getWorldMatrix(candidates[i].id), out_lights[i]);
  }
  const bool centimetre_world = sceneIsCentimetreWorld(scene);
  for (size_t i = 0; i < count; ++i) {
    scaleFogLightRangeToWorld(out_lights[i], centimetre_world);
  }
  return count;
}

}  // namespace Blunder
