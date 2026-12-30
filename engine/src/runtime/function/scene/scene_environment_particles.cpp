#include "runtime/function/scene/scene_environment_particles.h"

#include "runtime/core/base/macro.h"

#include <cmath>
#include <cstdint>
#include <string>

#include <glm/gtc/quaternion.hpp>
#include <yaml-cpp/yaml.h>

#include "EASTL/unordered_map.h"

#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/gpu_particle_component.h"
#include "runtime/function/scene/light_area_component.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/particle_draw.h"
#include "runtime/function/scene/scene_instance.h"

namespace Blunder {
namespace {

PaperLookGlobals g_paper_globals;
uint32_t g_manual_wear_focus_mask = 0u;
uint32_t g_particle_rng = 1u;

Quat rotationFromEmit(const Vec3& emit_in) {
  const float len = glm::length(emit_in);
  const Vec3 emit = len > 1e-6f ? emit_in / len : Vec3(0.0f, 0.0f, -1.0f);
  const Vec3 z = -emit;
  Vec3 up = std::fabs(z.z) > 0.95f ? Vec3(0.0f, 1.0f, 0.0f)
                                   : Vec3(0.0f, 0.0f, 1.0f);
  Vec3 x = glm::cross(up, z);
  const float xlen = glm::length(x);
  if (xlen <= 1e-6f) {
    x = Vec3(1.0f, 0.0f, 0.0f);
  } else {
    x /= xlen;
  }
  const Vec3 y = glm::cross(z, x);
  return glm::quat_cast(Mat3(x, y, z));
}

void disableExistingDirectionals(SceneInstance& scene) {
  eastl::vector<EntityId> ids;
  scene.forEachLight([&](EntityId id, const LightComponent& light) {
    if (light.type == LightType::directional) {
      ids.push_back(id);
    }
  });
  for (EntityId id : ids) {
    LightComponent* light = scene.getLight(id);
    if (light == nullptr) {
      continue;
    }
    light->enabled = false;
  }
}

void applyAreaEnergies(SceneInstance& scene, LightAreaComponent& area) {
  const size_t n = area.lights.size() < area.authored_energy.size()
                       ? area.lights.size()
                       : area.authored_energy.size();
  for (size_t i = 0; i < n; ++i) {
    LightComponent* light = scene.getLight(area.lights[i]);
    if (light == nullptr) {
      continue;
    }
    light->intensity =
        dimmedLightEnergy(area.authored_energy[i], area.dimming_target_factor,
                          area.factor);
    // Directionals keep their shadow caster slot even when dimmed to avoid
    // shadow-pass flicker from toggling enabled each frame.
    if (light->type != LightType::directional) {
      light->enabled = light->intensity > 1e-4f;
    }
  }
}

void collectControllerFocusPoints(const SceneInstance& scene,
                                  eastl::vector<Vec3>& out_points) {
  out_points.clear();
  scene.forEachCharacterController(
      [&](EntityId id, const CharacterControllerComponent&) {
        if (!scene.isActiveInHierarchy(id)) {
          return;
        }
        out_points.push_back(Vec3(scene.getWorldMatrix(id)[3]));
      });
}

bool isOccupiedByAny(const LightAreaComponent& area, const Vec3* focus_points,
                     size_t focus_count) {
  if (focus_points == nullptr) {
    return false;
  }
  for (size_t i = 0; i < focus_count; ++i) {
    if (pointInLightArea(area, focus_points[i])) {
      return true;
    }
  }
  return false;
}

void stampParticlesToOverlay() {
  DebugDraw::markGameplayOverlay();
  for (const ParticleStamp& stamp : ParticleDraw::stamps()) {
    const Vec4 color(stamp.color, stamp.alpha);
    if (stamp.kind == 1) {
      DebugDraw::wireBox(stamp.position,
                         Vec3(stamp.size, stamp.size, 0.02f), color);
    } else {
      DebugDraw::cross(stamp.position, stamp.size * 0.5f, color);
    }
  }
}

void flushParticleOverlay(SceneInstance& scene) {
  ParticleDraw::reset();
  scene.forEachGpuParticle([&](EntityId, GpuParticleComponent& system) {
    for (const GpuParticle& particle : system.particles) {
      if (!particle.alive) {
        continue;
      }
      const float life = particle.lifetime > 1e-4f
                             ? (1.0f - particle.age / particle.lifetime)
                             : 1.0f;
      ParticleStamp stamp{};
      stamp.position = particle.position;
      stamp.color = Vec3(0.95f, 0.97f, 1.0f);
      stamp.size = particle.size;
      stamp.alpha = glm::clamp(life, 0.0f, 1.0f);
      stamp.kind = 0;
      ParticleDraw::stamp(stamp);
    }
  });
  scene.forEachMultiMesh([&](EntityId, MultiMeshComponent& mesh) {
    for (const MultiMeshInstance& inst : mesh.instances) {
      if (inst.lifetime <= 1e-4f || inst.age >= inst.lifetime) {
        continue;
      }
      const float life = 1.0f - inst.age / inst.lifetime;
      ParticleStamp stamp{};
      stamp.position = inst.position;
      stamp.color = inst.color;
      stamp.size = inst.size * glm::clamp(life, 0.15f, 1.0f);
      stamp.alpha = glm::clamp(life, 0.0f, 1.0f);
      stamp.kind = 1;
      ParticleDraw::stamp(stamp);
    }
  });
  if (ParticleDraw::count() > 0) {
    stampParticlesToOverlay();
  }
}

void tickGenericGpuParticles(SceneInstance& scene, float delta_time) {
  scene.ensureWorldMatrices();
  scene.forEachGpuParticle([&](EntityId emitter_id,
                               GpuParticleComponent& system) {
    const Vec3 origin = Vec3(scene.getWorldMatrix(emitter_id)[3]);
    tickGpuParticles(system, delta_time, origin, system.emitting,
                     g_particle_rng);
    scene.forEachGpuParticleCollisionBox(
        [&](EntityId box_id, const GpuParticleCollisionBoxComponent& box) {
          const Vec3 center = Vec3(scene.getWorldMatrix(box_id)[3]) + box.offset;
          for (GpuParticle& particle : system.particles) {
            resolveParticleBoxCollision(particle, center, box.half_extents);
          }
        });
  });
}

void readBool(const YAML::Node& node, const char* key, bool& out) {
  if (const YAML::Node v = node[key]; v && v.IsScalar()) {
    out = v.as<bool>();
  }
}

void readInt(const YAML::Node& node, const char* key, int& out) {
  if (const YAML::Node v = node[key]; v && v.IsScalar()) {
    out = v.as<int>();
  }
}

void readFloat(const YAML::Node& node, const char* key, float& out) {
  if (const YAML::Node v = node[key]; v && v.IsScalar()) {
    out = v.as<float>();
  }
}

void readString(const YAML::Node& node, const char* key, eastl::string& out) {
  if (const YAML::Node v = node[key]; v && v.IsScalar()) {
    const std::string s = v.as<std::string>();
    out.assign(s.data(), s.size());
  }
}

void readVec3(const YAML::Node& node, const char* key, Vec3& out) {
  const YAML::Node v = node[key];
  if (!v || !v.IsSequence() || v.size() < 3) {
    return;
  }
  out.x = v[0].as<float>();
  out.y = v[1].as<float>();
  out.z = v[2].as<float>();
}

bool parseWorldLookYamlNode(const YAML::Node& root,
                            WorldLookPreset& out_preset) {
  if (!root || !root.IsMap()) {
    return false;
  }
  WorldLookPreset parsed{};

  if (const YAML::Node env_node = root["environment"];
      env_node && env_node.IsMap()) {
    parsed.has_environment = true;
    EnvironmentComponent& env = parsed.environment;
    readBool(env_node, "enabled", env.enabled);
    readBool(env_node, "sky_enabled", env.sky_enabled);
    readBool(env_node, "glow_enabled", env.glow_enabled);
    readBool(env_node, "ssr_enabled", env.ssr_enabled);
    readBool(env_node, "sdfgi_enabled", env.sdfgi_enabled);
    readBool(env_node, "lut_enabled", env.lut_enabled);
    readBool(env_node, "ssao_enabled", env.ssao_enabled);
    readVec3(env_node, "sky_top", env.sky_top);
    readVec3(env_node, "sky_horizon", env.sky_horizon);
    readFloat(env_node, "sky_curve", env.sky_curve);
    readFloat(env_node, "sky_energy", env.sky_energy);
    readFloat(env_node, "sky_cover_opacity", env.sky_cover_opacity);
    readFloat(env_node, "background_energy", env.background_energy);
    readVec3(env_node, "background_color", env.background_color);
    readFloat(env_node, "sun_angle_max", env.sun_angle_max);
    readFloat(env_node, "sun_curve", env.sun_curve);
    readFloat(env_node, "ambient_sky_contribution",
              env.ambient_sky_contribution);
    readFloat(env_node, "ambient_energy", env.ambient_energy);
    readFloat(env_node, "glow_strength", env.glow_strength);
    readFloat(env_node, "glow_bloom", env.glow_bloom);
    readFloat(env_node, "glow_level3", env.glow_level3);
    readInt(env_node, "ssr_max_steps", env.ssr_max_steps);
    readFloat(env_node, "ssr_fade_in", env.ssr_fade_in);
    readFloat(env_node, "ssr_fade_out", env.ssr_fade_out);
    readFloat(env_node, "ssr_depth_tolerance", env.ssr_depth_tolerance);
    readBool(env_node, "sdfgi_use_occlusion", env.sdfgi_use_occlusion);
    readFloat(env_node, "sdfgi_bounce_feedback", env.sdfgi_bounce_feedback);
    readFloat(env_node, "sdfgi_min_cell_size", env.sdfgi_min_cell_size);
    readFloat(env_node, "ssao_radius", env.ssao_radius);
    readFloat(env_node, "ssao_intensity", env.ssao_intensity);
    readFloat(env_node, "ssao_power", env.ssao_power);
    readFloat(env_node, "ssao_strength", env.ssao_strength);
    readInt(env_node, "tonemap_mode", env.tonemap_mode);
    readString(env_node, "color_lut_path", env.color_lut_path);
    sanitizeEnvironmentComponent(env);
  }

  if (const YAML::Node fog_node = root["fog"]; fog_node && fog_node.IsMap()) {
    parsed.has_fog = true;
    FogComponent& fog = parsed.fog;
    readBool(fog_node, "enabled", fog.enabled);
    readBool(fog_node, "volumetric_enabled", fog.volumetric_enabled);
    readFloat(fog_node, "density", fog.density);
    readFloat(fog_node, "height_falloff", fog.height_falloff);
    readFloat(fog_node, "view_distance", fog.view_distance);
    readVec3(fog_node, "albedo", fog.albedo);
    readFloat(fog_node, "scattering_g", fog.scattering_g);
    readVec3(fog_node, "emission", fog.emission);
    readFloat(fog_node, "emission_energy", fog.emission_energy);
    readFloat(fog_node, "ambient_inject", fog.ambient_inject);
    sanitizeFogComponent(fog);
  }

  if (const YAML::Node areas = root["light_areas"]; areas && areas.IsSequence()) {
    for (const YAML::Node& item : areas) {
      if (!item.IsMap()) {
        continue;
      }
      WorldLookLightAreaDef def{};
      readString(item, "name", def.name);
      readBool(item, "invert", def.invert);
      readFloat(item, "fade_time", def.fade_time);
      readFloat(item, "dimming_target_factor", def.dimming_target_factor);
      if (!def.name.empty()) {
        parsed.light_areas.push_back(eastl::move(def));
      }
    }
  }

  if (const YAML::Node vols = root["area_volumes"]; vols && vols.IsSequence()) {
    for (const YAML::Node& item : vols) {
      if (!item.IsMap()) {
        continue;
      }
      WorldLookAreaVolumeDef def{};
      readString(item, "area_name", def.area_name);
      readVec3(item, "center", def.center);
      readFloat(item, "radius", def.radius);
      readFloat(item, "half_height", def.half_height);
      if (!def.area_name.empty()) {
        parsed.area_volumes.push_back(eastl::move(def));
      }
    }
  }

  if (const YAML::Node dirs = root["directionals"]; dirs && dirs.IsSequence()) {
    for (const YAML::Node& item : dirs) {
      if (!item.IsMap()) {
        continue;
      }
      WorldLookDirectionalDef def{};
      readString(item, "name", def.name);
      readString(item, "parent_area", def.parent_area);
      readVec3(item, "position", def.position);
      readVec3(item, "emit", def.emit);
      readVec3(item, "color", def.color);
      readFloat(item, "energy", def.energy);
      readBool(item, "shadows", def.shadows);
      readBool(item, "illuminate_and_shadows", def.illuminate_and_shadows);
      if (!def.name.empty()) {
        parsed.directionals.push_back(eastl::move(def));
      }
    }
  }

  if (const YAML::Node spots = root["spots"]; spots && spots.IsSequence()) {
    for (const YAML::Node& item : spots) {
      if (!item.IsMap()) {
        continue;
      }
      WorldLookSpotDef def{};
      readString(item, "name", def.name);
      readString(item, "parent_area", def.parent_area);
      readVec3(item, "position", def.position);
      readVec3(item, "emit", def.emit);
      readVec3(item, "color", def.color);
      readFloat(item, "energy", def.energy);
      readFloat(item, "range", def.range);
      readFloat(item, "outer_cone_degrees", def.outer_cone_degrees);
      readBool(item, "negative", def.negative);
      if (!def.name.empty()) {
        parsed.spots.push_back(eastl::move(def));
      }
    }
  }

  out_preset = eastl::move(parsed);
  return true;
}

}  // namespace

const EnvironmentComponent* pickEnvironment(const SceneInstance& scene) {
  const EnvironmentComponent* found = nullptr;
  scene.forEachEnvironment([&](EntityId, const EnvironmentComponent& env) {
    if (found == nullptr && env.enabled) {
      found = &env;
    }
  });
  return found;
}

PaperLookGlobals scenePaperLookGlobals() { return g_paper_globals; }

void setScenePaperLookGlobals(const PaperLookGlobals& globals) {
  g_paper_globals = globals;
  g_manual_wear_focus_mask =
      (1u << PaperLookGlobals::k_max_wear_foci) - 1u;
}

void setScenePaperWearFocus(int index, const Vec3& world_pos) {
  if (index < 0 || index >= PaperLookGlobals::k_max_wear_foci) {
    return;
  }
  g_paper_globals.wear_foci[index] = world_pos;
  g_manual_wear_focus_mask |= (1u << static_cast<uint32_t>(index));
}

void resetScenePaperLookGlobals() {
  g_paper_globals = PaperLookGlobals{};
  g_manual_wear_focus_mask = 0u;
}

bool loadWorldLookPresetFile(const char* file_path,
                             WorldLookPreset& out_preset) {
  if (file_path == nullptr || file_path[0] == '\0') {
    return false;
  }
  try {
    const YAML::Node root = YAML::LoadFile(file_path);
    return parseWorldLookYamlNode(root, out_preset);
  } catch (const YAML::Exception&) {
    return false;
  }
}

bool loadWorldLookPresetFromText(const char* yaml_text,
                                 WorldLookPreset& out_preset) {
  if (yaml_text == nullptr || yaml_text[0] == '\0') {
    return false;
  }
  try {
    const YAML::Node root = YAML::Load(yaml_text);
    return parseWorldLookYamlNode(root, out_preset);
  } catch (const YAML::Exception&) {
    return false;
  }
}

void applyWorldLookPreset(SceneInstance& scene, const WorldLookPreset& preset,
                          const Vec3* initial_focus_points,
                          size_t initial_focus_count,
                          bool disable_existing_directionals) {
  if (disable_existing_directionals) {
    disableExistingDirectionals(scene);
  }

  if (preset.has_environment || preset.has_fog) {
    const EntityId marker = scene.createEntity(
        "WorldLookPreset", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    if (preset.has_environment) {
      scene.setEnvironment(marker, preset.environment);
    }
    if (preset.has_fog) {
      scene.setFog(marker, preset.fog);
    }
  }

  eastl::unordered_map<eastl::string, EntityId> area_ids;
  for (const WorldLookLightAreaDef& def : preset.light_areas) {
    const EntityId id = scene.createEntity(def.name.c_str(), Vec3(0.0f),
                                           glm::identity<Quat>(), Vec3(1.0f));
    LightAreaComponent area{};
    area.invert = def.invert;
    area.fade_time = def.fade_time;
    area.dimming_target_factor = def.dimming_target_factor;
    area.area_name = def.name;
    scene.setLightArea(id, eastl::move(area));
    area_ids[def.name] = id;
  }

  for (const WorldLookAreaVolumeDef& def : preset.area_volumes) {
    const auto it = area_ids.find(def.area_name);
    if (it == area_ids.end()) {
      continue;
    }
    LightAreaComponent* area = scene.getLightArea(it->second);
    if (area == nullptr) {
      continue;
    }
    LightAreaVolume v{};
    v.center = def.center;
    v.radius = def.radius;
    v.half_height = def.half_height;
    area->volumes.push_back(v);
  }

  auto attach_to_area = [&](const eastl::string& parent, EntityId light_id,
                            float energy) {
    if (parent.empty()) {
      return;
    }
    const auto it = area_ids.find(parent);
    if (it == area_ids.end()) {
      return;
    }
    LightAreaComponent* area = scene.getLightArea(it->second);
    if (area == nullptr) {
      return;
    }
    area->lights.push_back(light_id);
    area->authored_energy.push_back(energy);
  };

  for (const WorldLookDirectionalDef& def : preset.directionals) {
    const EntityId id = scene.createEntity(
        def.name.c_str(), def.position, rotationFromEmit(def.emit), Vec3(1.0f));
    LightComponent light{};
    light.type = LightType::directional;
    light.color = def.color;
    light.intensity = def.energy;
    light.enabled = true;
    light.contribution = def.illuminate_and_shadows
                             ? LightContribution::illuminateAndShadows
                             : LightContribution::illuminateOnly;
    if (!def.shadows && !def.illuminate_and_shadows) {
      light.contribution = LightContribution::illuminateOnly;
    }
    scene.setLight(id, eastl::move(light));
    attach_to_area(def.parent_area, id, def.energy);
  }

  for (const WorldLookSpotDef& def : preset.spots) {
    const EntityId id = scene.createEntity(
        def.name.c_str(), def.position, rotationFromEmit(def.emit), Vec3(1.0f));
    LightComponent light{};
    light.type = LightType::spot;
    light.color = def.color;
    light.intensity = def.energy;
    light.enabled = true;
    light.range = def.range;
    light.outer_cone_degrees = def.outer_cone_degrees;
    light.inner_cone_degrees = def.outer_cone_degrees * 0.6f;
    light.negative = def.negative;
    light.contribution = LightContribution::illuminateOnly;
    scene.setLight(id, eastl::move(light));
    attach_to_area(def.parent_area, id, def.energy);
  }

  scene.ensureWorldMatrices();
  eastl::vector<Vec3> collected;
  const Vec3* focus_ptr = initial_focus_points;
  size_t focus_count = initial_focus_count;
  if (focus_ptr == nullptr || focus_count == 0) {
    collectControllerFocusPoints(scene, collected);
    focus_ptr = collected.data();
    focus_count = collected.size();
  }
  scene.forEachLightArea([&](EntityId, LightAreaComponent& area) {
    const bool occupied = isOccupiedByAny(area, focus_ptr, focus_count);
    bool active = occupied;
    if (area.invert) {
      active = !occupied;
    }
    area.factor = active ? 1.0f : 0.0f;
    applyAreaEnergies(scene, area);
  });
}

void tickSceneLightAreas(SceneInstance& scene, const Vec3* focus_points,
                         size_t focus_count, float delta_time) {
  scene.forEachLightArea([&](EntityId, LightAreaComponent& area) {
    const bool occupied = isOccupiedByAny(area, focus_points, focus_count);
    tickLightAreaFactor(area, occupied, delta_time);
    applyAreaEnergies(scene, area);
  });
}

void tickSceneParticles(SceneInstance& scene, float delta_time, bool paused) {
  if (!paused) {
    tickGenericGpuParticles(scene, delta_time);
    scene.forEachMultiMesh([&](EntityId, MultiMeshComponent& mesh) {
      tickMultiMeshAges(mesh, delta_time);
    });
  }
  flushParticleOverlay(scene);
}

void tickSceneEnvironmentAndParticles(SceneInstance& scene, float delta_time,
                                      bool paused) {
  scene.ensureWorldMatrices();
  eastl::vector<Vec3> focus_points;
  collectControllerFocusPoints(scene, focus_points);
  if (!focus_points.empty()) {
    if ((g_manual_wear_focus_mask & 1u) == 0u) {
      g_paper_globals.wear_foci[0] = focus_points[0];
    }
    if ((g_manual_wear_focus_mask & 2u) == 0u) {
      g_paper_globals.wear_foci[1] =
          focus_points.size() > 1 ? focus_points[1] : focus_points[0];
    }
  }
  if (!paused) {
    tickSceneLightAreas(scene, focus_points.data(), focus_points.size(),
                        delta_time);
  }
  tickSceneParticles(scene, delta_time, paused);
}

void resetSceneEnvironmentAndParticles() {
  resetScenePaperLookGlobals();
  g_particle_rng = 1u;
  ParticleDraw::reset();
}

void querySceneParticleStats(SceneInstance& scene, int& out_particles_alive,
                             int& out_multimesh_active,
                             int& out_collision_boxes) {
  out_particles_alive = 0;
  out_multimesh_active = 0;
  out_collision_boxes = 0;
  scene.forEachGpuParticle([&](EntityId, const GpuParticleComponent& system) {
    for (const GpuParticle& particle : system.particles) {
      if (particle.alive) {
        ++out_particles_alive;
      }
    }
  });
  scene.forEachMultiMesh([&](EntityId, const MultiMeshComponent& mesh) {
    for (const MultiMeshInstance& inst : mesh.instances) {
      if (inst.lifetime > 1e-4f && inst.age < inst.lifetime) {
        ++out_multimesh_active;
      }
    }
  });
  scene.forEachGpuParticleCollisionBox(
      [&](EntityId, const GpuParticleCollisionBoxComponent&) {
        ++out_collision_boxes;
      });
}

}  // namespace Blunder
