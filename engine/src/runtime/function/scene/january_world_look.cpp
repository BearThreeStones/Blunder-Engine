#include "runtime/function/scene/january_world_look.h"

#include "runtime/core/base/macro.h"

#include <cmath>
#include <cstdint>
#include <cstring>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "EASTL/string.h"
#include "EASTL/unordered_map.h"
#include "EASTL/vector.h"

#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/scene/dogwalk_world_look_data.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/fog_component.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/particle_draw.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/terrain_query.h"

namespace Blunder {
namespace {

PaperLookGlobals g_paper_globals;
uint32_t g_particle_rng = 1u;

struct FootprintTracker {
  EntityId id{k_invalid_entity_id};
  Vec3 pos{0.0f};
  bool init{false};
};

struct MotionTracker {
  EntityId id{k_invalid_entity_id};
  Vec3 pos{0.0f};
  bool init{false};
};

const SceneInstance* g_look_scene = nullptr;
MotionTracker g_choc_snow;
MotionTracker g_pinda_snow;
FootprintTracker g_choc_feet;
FootprintTracker g_pinda_feet;

bool findNamedOrGroup(const SceneInstance& scene, const char* name,
                      EntityId& out_id, Vec3& out_pos) {
  const EntityId by_name = scene.findEntityByName(name);
  if (isValid(by_name) && scene.isActiveInHierarchy(by_name)) {
    out_id = by_name;
    out_pos = Vec3(scene.getWorldMatrix(by_name)[3]);
    return true;
  }
  bool found = false;
  scene.forEachEntity([&](EntityId id, const Entity&) {
    if (found || !scene.isActiveInHierarchy(id) || !scene.isInGroup(id, name)) {
      return;
    }
    out_id = id;
    out_pos = Vec3(scene.getWorldMatrix(id)[3]);
    found = true;
  });
  return found;
}

bool findPindaKid(const SceneInstance& scene, EntityId& out_id, Vec3& out_pos) {
  // Never findEntityByName("Pinda") — in se-world that hits the dog skeleton empty.
  const EntityId by_name = scene.findEntityByName("PindaKid");
  if (isValid(by_name) && scene.isActiveInHierarchy(by_name)) {
    out_id = by_name;
    out_pos = Vec3(scene.getWorldMatrix(by_name)[3]);
    return true;
  }
  bool found = false;
  scene.forEachEntity([&](EntityId id, const Entity&) {
    if (found || !scene.isActiveInHierarchy(id) || !scene.isInGroup(id, "Pinda")) {
      return;
    }
    out_id = id;
    out_pos = Vec3(scene.getWorldMatrix(id)[3]);
    found = true;
  });
  return found;
}

bool footprintOverlapsRecent(const MultiMeshComponent& mesh, const Vec3& pos,
                             float min_dist) {
  const int n = static_cast<int>(mesh.instances.size());
  if (n <= 0) {
    return false;
  }
  const int check = n < 20 ? n : 20;
  for (int i = 0; i < check; ++i) {
    const int idx = (mesh.next - i - 1 + n) % n;
    const MultiMeshInstance& inst = mesh.instances[static_cast<size_t>(idx)];
    if (inst.lifetime <= 1e-4f || inst.age >= inst.lifetime) {
      continue;
    }
    const float d =
        glm::length(Vec2(inst.position.x - pos.x, inst.position.y - pos.y));
    if (d < min_dist) {
      return true;
    }
  }
  return false;
}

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
    // Directionals keep their shadow caster slot even when dimmed. Toggling
    // enabled here made the VSM / directional pass appear to flash each frame.
    if (light->type != LightType::directional) {
      light->enabled = light->intensity > 1e-4f;
    }
  }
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

PaperLookGlobals januaryPaperGlobals() { return g_paper_globals; }

void ensureJanuaryWorldLook(SceneInstance& scene) {
  if (isValid(scene.findEntityByName("JanuaryWorldLook"))) {
    return;
  }
  // If the scene already authors a generic EnvironmentComponent (e.g. via
  // Blunder Editor / .scene.asset), respect the authored world look rather
  // than injecting hardcoded DogWalk lights, fog, and environment.
  if (pickEnvironment(scene) != nullptr) {
    return;
  }
  EntityId choc_id = k_invalid_entity_id;
  Vec3 choc_pos{0.0f};
  if (!findNamedOrGroup(scene, "Chocomel", choc_id, choc_pos)) {
    return;
  }

  disableExistingDirectionals(scene);

  const EntityId marker = scene.createEntity(
      "JanuaryWorldLook", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  scene.setEnvironment(marker, dogWalkWorldEnvironment());

  FogComponent fog{};
  fog.enabled = true;
  fog.volumetric_enabled = true;
  fog.density = 0.01f;
  fog.height_falloff = 0.2f;
  // world.tscn volumetric_fog_length / volumetric_fog_albedo. A longer, paler
  // fog milks the snow past Godot's 21.24 m warm haze.
  fog.view_distance = 21.24f;
  fog.albedo = Vec3(0.909804f, 0.639216f, 0.541176f);
  fog.scattering_g = 0.2f;
  scene.setFog(marker, fog);

  eastl::unordered_map<eastl::string, EntityId> area_ids;
  for (uint32_t i = 0; i < k_dogwalk_light_area_count; ++i) {
    const DogWalkAuthoredLightArea& authored = k_dogwalk_light_areas[i];
    const EntityId id = scene.createEntity(authored.name, Vec3(0.0f),
                                           glm::identity<Quat>(), Vec3(1.0f));
    LightAreaComponent area{};
    area.invert = authored.invert != 0;
    area.fade_time = authored.fade_time;
    area.dimming_target_factor = authored.dimming_target_factor;
    area.area_name = authored.name;
    scene.setLightArea(id, eastl::move(area));
    area_ids[eastl::string(authored.name)] = id;
  }
  for (uint32_t i = 0; i < k_dogwalk_area_volume_count; ++i) {
    const DogWalkAuthoredAreaVolume& volume = k_dogwalk_area_volumes[i];
    const auto it = area_ids.find(eastl::string(volume.area_name));
    if (it == area_ids.end()) {
      continue;
    }
    LightAreaComponent* area = scene.getLightArea(it->second);
    if (area == nullptr) {
      continue;
    }
    LightAreaVolume v{};
    v.center = volume.center;
    v.radius = volume.radius;
    v.half_height = volume.half_height;
    area->volumes.push_back(v);
  }

  auto attach_to_area = [&](const char* parent, EntityId light_id,
                            float energy) {
    if (parent == nullptr || parent[0] == '\0') {
      return;
    }
    const auto it = area_ids.find(eastl::string(parent));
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

  for (uint32_t i = 0; i < k_dogwalk_directional_count; ++i) {
    const DogWalkAuthoredDirectional& authored = k_dogwalk_directionals[i];
    const EntityId id = scene.createEntity(
        authored.name, authored.position, rotationFromEmit(authored.emit),
        Vec3(1.0f));
    LightComponent light{};
    light.type = LightType::directional;
    light.color = authored.color;
    light.intensity = authored.energy;
    light.enabled = true;
    light.contribution = authored.illuminate_and_shadows != 0
                             ? LightContribution::illuminateAndShadows
                             : LightContribution::illuminateOnly;
    if (authored.shadows == 0 && authored.illuminate_and_shadows == 0) {
      light.contribution = LightContribution::illuminateOnly;
    }
    scene.setLight(id, eastl::move(light));
    attach_to_area(authored.parent_area, id, authored.energy);
  }
  for (uint32_t i = 0; i < k_dogwalk_spot_count; ++i) {
    const DogWalkAuthoredSpot& authored = k_dogwalk_spots[i];
    const EntityId id = scene.createEntity(
        authored.name, authored.position, rotationFromEmit(authored.emit),
        Vec3(1.0f));
    LightComponent light{};
    light.type = LightType::spot;
    light.color = authored.color;
    light.intensity = authored.energy;
    light.enabled = true;
    light.range = authored.range;
    light.outer_cone_degrees = authored.outer_cone_degrees;
    light.inner_cone_degrees = authored.outer_cone_degrees * 0.6f;
    light.negative = authored.negative != 0;
    light.contribution = LightContribution::illuminateOnly;
    scene.setLight(id, eastl::move(light));
    attach_to_area(authored.parent_area, id, authored.energy);
  }
  LOG_INFO(
      "[JanuaryWorldLook] scene file keeps one directional (disabled here); "
      "authored load adds {} directionals and {} spots",
      k_dogwalk_directional_count, k_dogwalk_spot_count);

  const EntityId snow_id = scene.createEntity(
      "JanuarySnow", choc_pos, glm::identity<Quat>(), Vec3(1.0f));
  GpuParticleComponent snow{};
  snow.amount = 60;
  snow.lifetime = 0.32f;
  snow.collision_base_size = 0.1f;
  snow.emitting = true;
  snow.amount_ratio = 0.7087f;
  snow.gravity = Vec3(0.0f, 0.0f, -9.8f);
  snow.min_speed = 1.0f;
  snow.max_speed = 5.0f;
  ensureGpuParticleCapacity(snow);
  scene.setGpuParticle(snow_id, eastl::move(snow));

  const EntityId box_id = scene.createEntity(
      "JanuarySnowCollision", Vec3(0.0f, 0.0f, -0.9f), glm::identity<Quat>(),
      Vec3(1.0f), snow_id);
  GpuParticleCollisionBoxComponent box{};
  box.half_extents = Vec3(50.0f, 50.0f, 1.0f);
  scene.setGpuParticleCollisionBox(box_id, box);

  EntityId pinda_id = k_invalid_entity_id;
  Vec3 pinda_pos = choc_pos;
  if (findPindaKid(scene, pinda_id, pinda_pos)) {
    const EntityId pinda_snow_id = scene.createEntity(
        "JanuarySnowPinda", pinda_pos, glm::identity<Quat>(), Vec3(1.0f));
    GpuParticleComponent pinda_snow{};
    pinda_snow.amount = 40;
    pinda_snow.lifetime = 0.32f;
    pinda_snow.collision_base_size = 0.1f;
    pinda_snow.emitting = true;
    pinda_snow.amount_ratio = 0.55f;
    pinda_snow.gravity = Vec3(0.0f, 0.0f, -9.8f);
    pinda_snow.min_speed = 0.8f;
    pinda_snow.max_speed = 3.5f;
    ensureGpuParticleCapacity(pinda_snow);
    scene.setGpuParticle(pinda_snow_id, eastl::move(pinda_snow));
  }

  const EntityId feet_id = scene.createEntity(
      "JanuaryFootprints", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  MultiMeshComponent feet{};
  feet.capacity = 1000;
  feet.life_duration = 12.0f;
  feet.y_offset = 0.05f;
  scene.setMultiMesh(feet_id, eastl::move(feet));

  const bool has_pinda_init = findPindaKid(scene, pinda_id, pinda_pos);
  scene.ensureWorldMatrices();
  scene.forEachLightArea([&](EntityId, LightAreaComponent& area) {
    const bool occupied =
        pointInLightArea(area, choc_pos) ||
        (has_pinda_init && pointInLightArea(area, pinda_pos));
    bool active = occupied;
    if (area.invert) {
      active = !occupied;
    }
    area.factor = active ? 1.0f : 0.0f;
    applyAreaEnergies(scene, area);
  });
}

void resetJanuaryWorldLook() {
  g_look_scene = nullptr;
  g_choc_snow = MotionTracker{};
  g_pinda_snow = MotionTracker{};
  g_choc_feet = FootprintTracker{};
  g_pinda_feet = FootprintTracker{};
  ParticleDraw::reset();
}

void queryJanuaryParticleStats(SceneInstance& scene, int& out_snow_alive,
                               int& out_footprints_active,
                               int& out_collision_boxes) {
  out_snow_alive = 0;
  out_footprints_active = 0;
  out_collision_boxes = 0;
  scene.forEachGpuParticle([&](EntityId, const GpuParticleComponent& snow) {
    for (const GpuParticle& particle : snow.particles) {
      if (particle.alive) {
        ++out_snow_alive;
      }
    }
  });
  scene.forEachMultiMesh([&](EntityId, const MultiMeshComponent& mesh) {
    for (const MultiMeshInstance& inst : mesh.instances) {
      if (inst.lifetime > 1e-4f && inst.age < inst.lifetime) {
        ++out_footprints_active;
      }
    }
  });
  scene.forEachGpuParticleCollisionBox(
      [&](EntityId, const GpuParticleCollisionBoxComponent&) {
        ++out_collision_boxes;
      });
}

void flushParticleOverlay(SceneInstance& scene) {
  ParticleDraw::reset();
  scene.forEachGpuParticle([&](EntityId, GpuParticleComponent& snow) {
    for (const GpuParticle& particle : snow.particles) {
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

void tickGenericGpuParticles(SceneInstance& scene, float delta_time,
                             EntityId skip_a = k_invalid_entity_id,
                             EntityId skip_b = k_invalid_entity_id) {
  scene.ensureWorldMatrices();
  scene.forEachGpuParticle([&](EntityId emitter_id,
                               GpuParticleComponent& system) {
    if ((isValid(skip_a) && emitter_id == skip_a) ||
        (isValid(skip_b) && emitter_id == skip_b)) {
      return;
    }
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

void tickSceneParticles(SceneInstance& scene, float delta_time, bool paused) {
  if (!paused) {
    tickGenericGpuParticles(scene, delta_time);
    scene.forEachMultiMesh([&](EntityId, MultiMeshComponent& mesh) {
      tickMultiMeshAges(mesh, delta_time);
    });
  }
  flushParticleOverlay(scene);
}

void tickJanuaryWorldLook(SceneInstance& scene, float delta_time, bool paused) {
  ensureJanuaryWorldLook(scene);
  if (!isValid(scene.findEntityByName("JanuaryWorldLook"))) {
    tickSceneParticles(scene, delta_time, paused);
    return;
  }

  if (g_look_scene != &scene) {
    g_look_scene = &scene;
    g_choc_snow = MotionTracker{};
    g_pinda_snow = MotionTracker{};
    g_choc_feet = FootprintTracker{};
    g_pinda_feet = FootprintTracker{};
  }

  EntityId choc_id = k_invalid_entity_id;
  EntityId pinda_id = k_invalid_entity_id;
  Vec3 choc{0.0f};
  Vec3 pinda{0.0f};
  const bool has_choc = findNamedOrGroup(scene, "Chocomel", choc_id, choc);
  const bool has_pinda = findPindaKid(scene, pinda_id, pinda);
  if (has_choc) {
    g_paper_globals.chocomel_position = choc;
  }
  if (has_pinda) {
    g_paper_globals.pinda_position = pinda;
  } else if (has_choc) {
    g_paper_globals.pinda_position = choc;
  }

  if (!paused) {
    scene.forEachLightArea([&](EntityId, LightAreaComponent& area) {
      const bool occupied =
          (has_choc && pointInLightArea(area, choc)) ||
          (has_pinda && pointInLightArea(area, pinda));
      tickLightAreaFactor(area, occupied, delta_time);
      applyAreaEnergies(scene, area);
    });

    EntityId built_in_snow[2]{k_invalid_entity_id, k_invalid_entity_id};
    size_t built_in_snow_count = 0;
    auto tick_snow_emitter = [&](const char* emitter_name,
                                 MotionTracker& tracker, EntityId actor_id,
                                 const Vec3& actor_pos, bool has_actor) {
      const EntityId snow_id = scene.findEntityByName(emitter_name);
      if (built_in_snow_count < 2) {
        built_in_snow[built_in_snow_count++] = snow_id;
      }
      if (!isValid(snow_id) || !has_actor) {
        return;
      }
      Vec3 pos;
      Quat rot;
      Vec3 scale;
      if (scene.getTransform(snow_id, pos, rot, scale)) {
        scene.setTransform(snow_id, actor_pos, rot, scale);
      }
      scene.ensureWorldMatrices();
      GpuParticleComponent* snow = scene.getGpuParticle(snow_id);
      if (snow == nullptr) {
        return;
      }
      float step = 0.0f;
      if (tracker.init && tracker.id == actor_id) {
        step = glm::length(
            Vec2(actor_pos.x - tracker.pos.x, actor_pos.y - tracker.pos.y));
      }
      tracker.id = actor_id;
      tracker.pos = actor_pos;
      tracker.init = true;

      const TerrainKind terrain = probeTerrain(scene, actor_pos);
      const bool on_ice = terrain == TerrainKind::Ice;
      snow->amount_ratio = terrain == TerrainKind::Snow ? 0.85f : 0.55f;
      const bool emit = !on_ice && step > 0.02f;
      tickGpuParticles(*snow, delta_time, actor_pos, emit, g_particle_rng);
      scene.forEachGpuParticleCollisionBox(
          [&](EntityId box_id, const GpuParticleCollisionBoxComponent& box) {
            const Vec3 center = Vec3(scene.getWorldMatrix(box_id)[3]) + box.offset;
            for (GpuParticle& particle : snow->particles) {
              resolveParticleBoxCollision(particle, center, box.half_extents);
            }
          });
    };

    tick_snow_emitter("JanuarySnow", g_choc_snow, choc_id, choc, has_choc);
    tick_snow_emitter("JanuarySnowPinda", g_pinda_snow, pinda_id, pinda,
                      has_pinda);
    tickGenericGpuParticles(scene, delta_time, built_in_snow[0],
                            built_in_snow[1]);

    scene.forEachMultiMesh([&](EntityId, MultiMeshComponent& mesh) {
      tickMultiMeshAges(mesh, delta_time);
      auto maybe_stamp = [&](FootprintTracker& tracker, EntityId id,
                             const Vec3& pos, float size) {
        if (!isValid(id)) {
          return;
        }
        // Footprints stamp on snow and ground paths, not on pond ice.
        if (probeTerrain(scene, pos) == TerrainKind::Ice) {
          tracker.id = id;
          tracker.pos = pos;
          tracker.init = true;
          return;
        }
        if (tracker.init && tracker.id == id) {
          const float d =
              glm::length(Vec2(pos.x - tracker.pos.x, pos.y - tracker.pos.y));
          if (d >= 0.35f) {
            if (!footprintOverlapsRecent(mesh, pos, size * 0.5f)) {
              stampMultiMesh(mesh, pos, size);
            }
            tracker.pos = pos;
          }
        } else {
          tracker.pos = pos;
        }
        tracker.id = id;
        tracker.init = true;
      };
      if (has_choc) {
        maybe_stamp(g_choc_feet, choc_id, choc, 0.35f);
      }
      if (has_pinda) {
        maybe_stamp(g_pinda_feet, pinda_id, pinda, 0.28f);
      }
    });
  }

  flushParticleOverlay(scene);
}

}  // namespace Blunder
