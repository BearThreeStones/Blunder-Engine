#include "runtime/core/reflection/engine_c_abi.h"

#include <algorithm>

#include "runtime/function/audio/audio_system.h"
#include "runtime/function/audio/dogwalk_audio.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/january_world_look.h"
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

}  // extern "C"
