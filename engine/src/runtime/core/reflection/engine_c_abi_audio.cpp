#include "runtime/core/reflection/engine_c_abi.h"

#include <algorithm>
#include <cstring>

#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/function/audio/audio_system.h"
#include "runtime/function/audio/scene_audio_ambience.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/gpu_particle_component.h"
#include "runtime/function/scene/scene_environment_particles.h"
#include "runtime/function/scene/localization.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"

using namespace Blunder;

namespace {

float clampVolume(float v) { return std::max(0.0f, std::min(1.0f, v)); }

bool resolveSceneEntity(BlunderObjectId id, SceneInstance*& out_scene,
                        EntityId& out_entity) {
  out_scene = nullptr;
  out_entity = k_invalid_entity_id;
  if (!g_runtime_global_context.m_scene_system) {
    return false;
  }
  SceneInstance* scene =
      g_runtime_global_context.m_scene_system->getActiveInstance();
  if (scene == nullptr) {
    return false;
  }
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr || !object->hasEntity()) {
    return false;
  }
  const EntityId entity = object->getEntityId();
  if (scene->getEntity(entity) == nullptr) {
    return false;
  }
  out_scene = scene;
  out_entity = entity;
  return true;
}

bool multimeshOverlapsRecent(const MultiMeshComponent& mesh, const Vec3& pos,
                             float min_spacing) {
  if (min_spacing <= 0.0f) {
    return false;
  }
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
    if (d < min_spacing) {
      return true;
    }
  }
  return false;
}

}  // namespace

extern "C" {

int blunder_audio_set_bus_volumes(float master, float music, float ambience,
                                  float sfx, float ui) {
  AudioBusVolumes volumes{};
  volumes.master = clampVolume(master);
  volumes.music = clampVolume(music);
  volumes.ambience = clampVolume(ambience);
  volumes.sfx = clampVolume(sfx);
  volumes.ui = clampVolume(ui);

  // Sync GameShell settings too so tickSceneAudioAmbience does not overwrite C#
  // GameSettings volumes on the following frame.
  GameShellSettings& shell = GameShell::instance().settings();
  shell.master_volume = volumes.master;
  shell.music_volume = volumes.music;
  shell.ambience_volume = volumes.ambience;
  shell.sfx_volume = volumes.sfx;
  shell.ui_volume = volumes.ui;

  AudioSystem& audio = AudioSystem::instance();
  if (!audio.isInitialized()) {
    audio.initialize(false);
  }
  audio.applyBusVolumes(volumes);
  return BLUNDER_ENGINE_OK;
}

int blunder_audio_get_bus_volumes(float* out_master, float* out_music,
                                  float* out_ambience, float* out_sfx,
                                  float* out_ui) {
  AudioSystem& audio = AudioSystem::instance();
  if (out_master != nullptr) {
    *out_master = audio.shellVolume(AudioBus::Master);
  }
  if (out_music != nullptr) {
    *out_music = audio.shellVolume(AudioBus::Music);
  }
  if (out_ambience != nullptr) {
    *out_ambience = audio.shellVolume(AudioBus::Ambience);
  }
  if (out_sfx != nullptr) {
    *out_sfx = audio.shellVolume(AudioBus::SFX);
  }
  if (out_ui != nullptr) {
    *out_ui = audio.shellVolume(AudioBus::UI);
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_audio_get_dogwalk_stats(int* out_placed_sources,
                                    int* out_music_layers, int* out_music_zones,
                                    int* out_active_zone,
                                    int* out_playing_count) {
  if (out_placed_sources != nullptr) {
    *out_placed_sources = sceneAudioPlacedSourceCount();
  }
  if (out_music_layers != nullptr) {
    *out_music_layers = sceneAudioMusicLayerCount();
  }
  if (out_music_zones != nullptr) {
    *out_music_zones = sceneAudioMusicZoneCount();
  }
  if (out_active_zone != nullptr) {
    *out_active_zone = sceneAudioActiveMusicZone();
  }
  if (out_playing_count != nullptr) {
    *out_playing_count =
        static_cast<int>(AudioSystem::instance().playingCount());
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_particles_get_stats(int* out_snow_alive, int* out_footprints_active,
                                int* out_collision_boxes) {
  int snow = 0;
  int feet = 0;
  int boxes = 0;
  if (g_runtime_global_context.m_scene_system) {
    if (SceneInstance* scene =
            g_runtime_global_context.m_scene_system->getActiveInstance()) {
      querySceneParticleStats(*scene, snow, feet, boxes);
    }
  }
  if (out_snow_alive != nullptr) {
    *out_snow_alive = snow;
  }
  if (out_footprints_active != nullptr) {
    *out_footprints_active = feet;
  }
  if (out_collision_boxes != nullptr) {
    *out_collision_boxes = boxes;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_gpu_particle_configure(BlunderObjectId id, int amount,
                                   float lifetime, float base_size,
                                   float min_speed, float max_speed,
                                   float gravity_z) {
  SceneInstance* scene = nullptr;
  EntityId entity = k_invalid_entity_id;
  if (!resolveSceneEntity(id, scene, entity) || amount <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  GpuParticleComponent comp{};
  if (GpuParticleComponent* existing = scene->getGpuParticle(entity)) {
    comp = *existing;
  }
  comp.amount = amount;
  comp.lifetime = lifetime > 0.01f ? lifetime : 0.32f;
  comp.collision_base_size = base_size > 0.0f ? base_size : 0.1f;
  comp.min_speed = min_speed;
  comp.max_speed = max_speed >= min_speed ? max_speed : min_speed;
  comp.gravity = Vec3(0.0f, 0.0f, gravity_z);
  comp.particles.clear();
  ensureGpuParticleCapacity(comp);
  scene->setGpuParticle(entity, eastl::move(comp));
  return BLUNDER_ENGINE_OK;
}

int blunder_gpu_particle_set_emitting(BlunderObjectId id, int emitting,
                                      float amount_ratio) {
  SceneInstance* scene = nullptr;
  EntityId entity = k_invalid_entity_id;
  if (!resolveSceneEntity(id, scene, entity)) {
    return BLUNDER_ENGINE_ERROR;
  }
  GpuParticleComponent* comp = scene->getGpuParticle(entity);
  if (comp == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  comp->emitting = emitting != 0;
  comp->amount_ratio = std::max(0.0f, std::min(1.0f, amount_ratio));
  return BLUNDER_ENGINE_OK;
}

int blunder_gpu_particle_set_collision_box(BlunderObjectId id, float hx,
                                           float hy, float hz, float ox,
                                           float oy, float oz) {
  SceneInstance* scene = nullptr;
  EntityId entity = k_invalid_entity_id;
  if (!resolveSceneEntity(id, scene, entity)) {
    return BLUNDER_ENGINE_ERROR;
  }
  GpuParticleCollisionBoxComponent box{};
  box.half_extents = Vec3(hx, hy, hz);
  box.offset = Vec3(ox, oy, oz);
  scene->setGpuParticleCollisionBox(entity, box);
  return BLUNDER_ENGINE_OK;
}

int blunder_multimesh_configure(BlunderObjectId id, int capacity,
                                float life_duration, float y_offset) {
  SceneInstance* scene = nullptr;
  EntityId entity = k_invalid_entity_id;
  if (!resolveSceneEntity(id, scene, entity) || capacity <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  MultiMeshComponent mesh{};
  mesh.capacity = capacity;
  mesh.life_duration = life_duration > 0.01f ? life_duration : 12.0f;
  mesh.y_offset = y_offset;
  mesh.next = 0;
  scene->setMultiMesh(entity, eastl::move(mesh));
  return BLUNDER_ENGINE_OK;
}

int blunder_multimesh_stamp(BlunderObjectId id, float x, float y, float z,
                            float size, float min_spacing) {
  SceneInstance* scene = nullptr;
  EntityId entity = k_invalid_entity_id;
  if (!resolveSceneEntity(id, scene, entity)) {
    return BLUNDER_ENGINE_ERROR;
  }
  MultiMeshComponent* mesh = scene->getMultiMesh(entity);
  if (mesh == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const Vec3 pos(x, y, z);
  if (multimeshOverlapsRecent(*mesh, pos, min_spacing)) {
    return BLUNDER_ENGINE_OK;
  }
  stampMultiMesh(*mesh, pos, size > 0.0f ? size : 0.35f);
  return BLUNDER_ENGINE_OK;
}

int blunder_world_content_get_item_state(int item_id, int* out_state) {
  (void)item_id;
  if (out_state == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  // Item and gate state live in managed GameStatus / WorldParade.
  *out_state = -1;
  return BLUNDER_ENGINE_OK;
}

int blunder_world_content_set_item_state(int item_id, int state) {
  (void)item_id;
  (void)state;
  return BLUNDER_ENGINE_OK;
}

int blunder_world_content_get_gate_opened(int* out_opened) {
  if (out_opened == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_opened = 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_world_content_set_gate_opened(int opened) {
  (void)opened;
  return BLUNDER_ENGINE_OK;
}

int blunder_world_content_show_label(const char* entity_name, const char* text,
                                     float duration_s) {
  if (entity_name == nullptr || text == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  if (!g_runtime_global_context.m_scene_system) {
    return BLUNDER_ENGINE_OK;
  }
  SceneInstance* scene =
      g_runtime_global_context.m_scene_system->getActiveInstance();
  if (scene == nullptr) {
    return BLUNDER_ENGINE_OK;
  }
  EntityId target = scene->findEntityByName(entity_name);
  const size_t name_len = std::strlen(entity_name);
  if (!isValid(target) && name_len > 3 &&
      std::strcmp(entity_name + name_len - 3, "Kid") == 0) {
    const eastl::string base_name(
        entity_name, static_cast<eastl::string::size_type>(name_len - 3));
    target = scene->findEntityByName(base_name.c_str());
  }
  if (!isValid(target)) {
    return BLUNDER_ENGINE_ERROR;
  }
  Label3DComponent label{};
  if (Label3DComponent* existing = scene->getLabel3D(target)) {
    label = *existing;
  }
  label.text = text;
  label.visible = !label.text.empty();
  label.age = 0.0f;
  label.duration = duration_s > 0.0f ? duration_s : 2.0f;
  scene->setLabel3D(target, eastl::move(label));
  return BLUNDER_ENGINE_OK;
}

int blunder_game_shell_show_subtitle(const char* text_or_key,
                                     float duration_s) {
  if (text_or_key == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const char* resolved = Localization::instance().tr(text_or_key);
  GameShell::instance().showSubtitle(resolved,
                                     duration_s > 0.0f ? duration_s : 2.5f);
  return BLUNDER_ENGINE_OK;
}

int blunder_localization_tr(const char* key, char* out_buf, int capacity) {
  if (key == nullptr || out_buf == nullptr || capacity <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  const char* resolved = Localization::instance().tr(key);
  const size_t len = std::strlen(resolved);
  const size_t copy =
      len < static_cast<size_t>(capacity - 1) ? len : static_cast<size_t>(capacity - 1);
  if (copy > 0) {
    std::memcpy(out_buf, resolved, copy);
  }
  out_buf[copy] = '\0';
  return BLUNDER_ENGINE_OK;
}

}  // extern "C"
