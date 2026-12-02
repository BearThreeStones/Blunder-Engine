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
#include "runtime/function/scene/leash_apply.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/particle_draw.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/terrain_speed.h"

namespace Blunder {
namespace {

PaperLookGlobals g_paper_globals;
uint32_t g_particle_rng = 1u;

struct FootprintTracker {
  EntityId id{k_invalid_entity_id};
  Vec3 pos{0.0f};
  bool init{false};
};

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
  fog.view_distance = 80.0f;
  fog.albedo = Vec3(0.86f, 0.9f, 1.0f);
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

  const EntityId feet_id = scene.createEntity(
      "JanuaryFootprints", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  MultiMeshComponent feet{};
  feet.capacity = 1000;
  feet.life_duration = 12.0f;
  feet.y_offset = 0.05f;
  scene.setMultiMesh(feet_id, eastl::move(feet));

  scene.ensureWorldMatrices();
  scene.forEachLightArea([&](EntityId, LightAreaComponent& area) {
    const bool occupied = pointInLightArea(area, choc_pos);
    bool active = occupied;
    if (area.invert) {
      active = !occupied;
    }
    area.factor = active ? 1.0f : 0.0f;
    applyAreaEnergies(scene, area);
  });
}

void tickJanuaryWorldLook(SceneInstance& scene, float delta_time, bool paused) {
  ensureJanuaryWorldLook(scene);
  if (!isValid(scene.findEntityByName("JanuaryWorldLook"))) {
    return;
  }

  EntityId choc_id = k_invalid_entity_id;
  EntityId pinda_id = k_invalid_entity_id;
  Vec3 choc{0.0f};
  Vec3 pinda{0.0f};
  const bool has_choc = findNamedOrGroup(scene, "Chocomel", choc_id, choc);
  const bool has_pinda = findNamedOrGroup(scene, "Pinda", pinda_id, pinda);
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

    const EntityId snow_id = scene.findEntityByName("JanuarySnow");
    if (isValid(snow_id) && has_choc) {
      Vec3 pos;
      Quat rot;
      Vec3 scale;
      if (scene.getTransform(snow_id, pos, rot, scale)) {
        scene.setTransform(snow_id, choc, rot, scale);
      }
      scene.ensureWorldMatrices();
      GpuParticleComponent* snow = scene.getGpuParticle(snow_id);
      if (snow != nullptr) {
        static Vec3 last_choc = choc;
        const float step = glm::length(Vec2(choc.x - last_choc.x, choc.y - last_choc.y));
        const bool emit = step > 0.02f;
        last_choc = choc;
        tickGpuParticles(*snow, delta_time, choc, emit, g_particle_rng);
        scene.forEachGpuParticleCollisionBox(
            [&](EntityId box_id, const GpuParticleCollisionBoxComponent& box) {
              const Vec3 center = Vec3(scene.getWorldMatrix(box_id)[3]);
              for (GpuParticle& particle : snow->particles) {
                resolveParticleBoxCollision(particle, center, box.half_extents);
              }
            });
      }
    }

    scene.forEachMultiMesh([&](EntityId, MultiMeshComponent& mesh) {
      tickMultiMeshAges(mesh, delta_time);
      auto maybe_stamp = [&](FootprintTracker& tracker, EntityId id,
                             const Vec3& pos, float size) {
        if (!isValid(id)) {
          return;
        }
        if (probeTerrain(scene, pos) != TerrainKind::Snow) {
          tracker.id = id;
          tracker.pos = pos;
          tracker.init = true;
          return;
        }
        if (tracker.init && tracker.id == id) {
          const float d =
              glm::length(Vec2(pos.x - tracker.pos.x, pos.y - tracker.pos.y));
          if (d >= 0.35f) {
            stampMultiMesh(mesh, pos, size);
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
  stampParticlesToOverlay();
}

}  // namespace Blunder
