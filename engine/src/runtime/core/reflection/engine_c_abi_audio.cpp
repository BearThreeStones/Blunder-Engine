#include "runtime/core/reflection/engine_c_abi.h"

#include <algorithm>
#include <cstring>

#include "runtime/function/audio/audio_system.h"
#include "runtime/function/audio/dogwalk_audio.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/february_world_content.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/january_world_look.h"
#include "runtime/function/scene/localization.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"

using namespace Blunder;

namespace {

float clampVolume(float v) { return std::max(0.0f, std::min(1.0f, v)); }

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

  // Sync GameShell settings too so tickDogWalkAudio does not overwrite C#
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
    *out_placed_sources = dogWalkPlacedSourceCount();
  }
  if (out_music_layers != nullptr) {
    *out_music_layers = dogWalkMusicLayerCount();
  }
  if (out_music_zones != nullptr) {
    *out_music_zones = dogWalkMusicZoneCount();
  }
  if (out_active_zone != nullptr) {
    *out_active_zone = dogWalkActiveMusicZone();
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
      queryJanuaryParticleStats(*scene, snow, feet, boxes);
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

int blunder_world_content_get_item_state(int item_id, int* out_state) {
  if (out_state == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  int state = -1;
  if (g_runtime_global_context.m_scene_system) {
    if (SceneInstance* scene =
            g_runtime_global_context.m_scene_system->getActiveInstance()) {
      state = getFebruaryCollectibleState(*scene, item_id);
    }
  }
  *out_state = state;
  return BLUNDER_ENGINE_OK;
}

int blunder_world_content_set_item_state(int item_id, int state) {
  if (g_runtime_global_context.m_scene_system) {
    if (SceneInstance* scene =
            g_runtime_global_context.m_scene_system->getActiveInstance()) {
      return setFebruaryCollectibleState(*scene, item_id, state)
                 ? BLUNDER_ENGINE_OK
                 : BLUNDER_ENGINE_ERROR;
    }
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_world_content_get_gate_opened(int* out_opened) {
  if (out_opened == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  bool opened = false;
  if (g_runtime_global_context.m_scene_system) {
    if (SceneInstance* scene =
            g_runtime_global_context.m_scene_system->getActiveInstance()) {
      opened = getFebruaryGateOpened(*scene);
    }
  }
  *out_opened = opened ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_world_content_set_gate_opened(int opened) {
  if (g_runtime_global_context.m_scene_system) {
    if (SceneInstance* scene =
            g_runtime_global_context.m_scene_system->getActiveInstance()) {
      return setFebruaryGateOpened(*scene, opened != 0) ? BLUNDER_ENGINE_OK
                                                        : BLUNDER_ENGINE_ERROR;
    }
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_world_content_show_label(const char* entity_name, const char* text,
                                     float duration_s) {
  if (entity_name == nullptr || text == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  if (g_runtime_global_context.m_scene_system) {
    if (SceneInstance* scene =
            g_runtime_global_context.m_scene_system->getActiveInstance()) {
      return showFebruaryLabel3D(*scene, entity_name, text, duration_s)
                 ? BLUNDER_ENGINE_OK
                 : BLUNDER_ENGINE_ERROR;
    }
  }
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
