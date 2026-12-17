#include "runtime/function/audio/dogwalk_audio.h"

#include <cmath>
#include <cstdlib>

#include <SDL3/SDL.h>

#include "EASTL/vector.h"

#include "runtime/function/audio/audio_system.h"
#include "runtime/function/audio/dogwalk_audio_data.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/platform/file_system/file_system.h"

namespace Blunder {
namespace {

constexpr int k_layer_count = 14;
constexpr float k_null_layer_db = -60.0f;
constexpr float k_live_layer_db = 0.0f;
constexpr float k_attack = 0.975f;
constexpr float k_release = 0.135f;

struct Placed {
  AudioSourceId id{k_invalid_audio_source};
  DogWalkAudioFollow follow{DogWalkAudioFollow::World};
  const char* follow_name{""};
  Vec3 local{0.0f};
  EntityId follow_id{k_invalid_entity_id};
  bool follow_scanned{false};
  bool footstep{false};
};

struct State {
  bool placed{false};
  const SceneInstance* last_scene{nullptr};
  eastl::vector<Placed> sources;
  AudioSourceId intro{k_invalid_audio_source};
  AudioSourceId outro{k_invalid_audio_source};
  AudioSourceId layers[k_layer_count]{};
  int zone{1};
  int move{0};
  float layer_db[k_layer_count]{};
  Vec3 last_choc{0.0f};
  bool have_choc{false};
  Vec3 last_pinda{0.0f};
  bool have_pinda{false};
  bool gameplay_music{false};
};

State& state() {
  static State* s = new State();
  return *s;
}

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

bool resolveCachedFollow(const SceneInstance& scene, Placed& placed,
                         const char* name, Vec3& out_pos) {
  if (name == nullptr || name[0] == '\0') {
    return false;
  }
  if (isValid(placed.follow_id)) {
    if (scene.getEntity(placed.follow_id) != nullptr &&
        scene.isActiveInHierarchy(placed.follow_id)) {
      out_pos = Vec3(scene.getWorldMatrix(placed.follow_id)[3]);
      return true;
    }
    placed.follow_id = k_invalid_entity_id;
  }
  const EntityId by_name = scene.findEntityByName(name);
  if (isValid(by_name) && scene.isActiveInHierarchy(by_name)) {
    placed.follow_id = by_name;
    out_pos = Vec3(scene.getWorldMatrix(by_name)[3]);
    return true;
  }
  if (placed.follow_scanned) {
    return false;
  }
  placed.follow_scanned = true;
  EntityId id = k_invalid_entity_id;
  if (!findNamedOrGroup(scene, name, id, out_pos)) {
    return false;
  }
  placed.follow_id = id;
  return true;
}

void addDefaultRoots(AudioSystem& audio) {
  if (g_runtime_global_context.m_file_system) {
    const auto root = g_runtime_global_context.m_file_system->getProjectRoot();
    if (!root.empty()) {
      audio.addSearchRoot((root / "Resources").string().c_str());
      audio.addSearchRoot((root / "Resources" / "Audio").string().c_str());
      audio.addSearchRoot((root / "Resources" / "assets").string().c_str());
      audio.addSearchRoot((root / "Audio").string().c_str());
      audio.addSearchRoot((root / "assets").string().c_str());
      audio.addSearchRoot((root / "assets" / "Audio").string().c_str());
    }
  }
  if (const char* env = std::getenv("BLUNDER_AUDIO_ROOT");
      env != nullptr && env[0] != '\0') {
    audio.addSearchRoot(env);
  }
  audio.addSearchRoot(R"(E:\Godot Projects\dogwalk-repo\pro\game\assets)");
}

uint16_t mergeBits(uint16_t current, uint16_t bits, uint16_t written) {
  return static_cast<uint16_t>((current & ~written) | (bits & written));
}

int pickZone(const Vec3& pos) {
  int best = state().zone;
  float best_d = 1.0e9f;
  for (uint32_t i = 0; i < k_dogwalk_music_zone_count; ++i) {
    const DogWalkMusicZone& zone = k_dogwalk_music_zones[i];
    const Vec3 d = pos - zone.position;
    const float dist = std::sqrt(d.x * d.x + d.y * d.y);
    if (dist <= zone.radius && dist < best_d) {
      best_d = dist;
      best = static_cast<int>(zone.layer);
      if (zone.custom_written != 0) {
        // custom overlay is applied in tick via zone index match
        best = static_cast<int>(zone.layer);
      }
    }
  }
  return best;
}

uint16_t zoneCustomBits(const Vec3& pos, uint16_t& written) {
  written = 0;
  uint16_t bits = 0;
  float best_d = 1.0e9f;
  for (uint32_t i = 0; i < k_dogwalk_music_zone_count; ++i) {
    const DogWalkMusicZone& zone = k_dogwalk_music_zones[i];
    const Vec3 d = pos - zone.position;
    const float dist = std::sqrt(d.x * d.x + d.y * d.y);
    if (dist <= zone.radius && dist < best_d && zone.custom_written != 0) {
      best_d = dist;
      bits = zone.custom_bits;
      written = zone.custom_written;
    }
  }
  return bits;
}

}  // namespace

void resetDogWalkAudio() {
  AudioSystem::instance().clearSources();
  state() = State{};
  for (int i = 0; i < k_layer_count; ++i) {
    state().layer_db[i] = k_null_layer_db;
  }
}

void ensureDogWalkAudio(SceneInstance* scene, bool player_host) {
  (void)scene;
  AudioSystem& audio = AudioSystem::instance();
  if (!audio.isInitialized()) {
    audio.initialize(player_host);
  }
  addDefaultRoots(audio);
  if (state().placed) {
    return;
  }
  state().placed = true;
  for (int i = 0; i < k_layer_count; ++i) {
    state().layer_db[i] = k_null_layer_db;
  }

  state().sources.reserve(k_dogwalk_audio_source_count);
  for (uint32_t i = 0; i < k_dogwalk_audio_source_count; ++i) {
    const DogWalkAudioSource& src = k_dogwalk_audio_sources[i];
    AudioSourceDesc desc{};
    desc.name = src.name;
    desc.bus = static_cast<AudioBus>(src.bus);
    desc.spatial = true;
    desc.position = src.position;
    desc.volume_db = src.volume_db;
    desc.pitch = src.pitch;
    desc.unit_size = src.unit_size;
    desc.max_db = src.max_db;
    desc.max_distance = src.max_distance;
    desc.panning_strength = src.panning_strength;
    desc.looping = src.looping != 0;
    desc.autoplay = player_host && src.autoplay != 0;
    desc.random_pitch = src.random_pitch;
    const AudioSourceId id = audio.createSource(desc);
    for (uint16_t c = 0; c < src.clip_count; ++c) {
      audio.addSourceClip(id, audio.loadClip(k_dogwalk_audio_clips[src.clip_offset + c]));
    }
    if (desc.autoplay && audio.sourceClipCount(id) > 0) {
      audio.play(id, true);
    }
    Placed placed;
    placed.id = id;
    placed.follow = src.follow;
    placed.follow_name = src.follow_name;
    placed.local = src.position;
    placed.footstep = src.footstep != 0;
    state().sources.push_back(placed);
  }

  {
    AudioSourceDesc intro{};
    intro.name = "BGM_Intro";
    intro.bus = AudioBus::Music;
    intro.spatial = false;
    intro.looping = true;
    intro.autoplay = false;
    intro.volume_db = 4.5f;
    state().intro = audio.createSource(intro);
    audio.addSourceClip(state().intro, audio.loadClip(k_dogwalk_intro_clip));
    audio.setSourceLooping(state().intro, true);

    AudioSourceDesc outro{};
    outro.name = "BGM_Outro";
    outro.bus = AudioBus::Music;
    outro.spatial = false;
    outro.looping = true;
    outro.volume_db = 4.5f;
    state().outro = audio.createSource(outro);
    audio.addSourceClip(state().outro, audio.loadClip(k_dogwalk_outro_clip));
  }

  for (uint32_t i = 0; i < k_dogwalk_music_layer_count && i < k_layer_count; ++i) {
    AudioSourceDesc layer{};
    layer.name = k_dogwalk_music_layers[i];
    layer.bus = AudioBus::Music;
    layer.spatial = false;
    layer.looping = true;
    layer.volume_db = k_null_layer_db;
    state().layers[i] = audio.createSource(layer);
    audio.addSourceClip(state().layers[i], audio.loadClip(k_dogwalk_music_layers[i]));
    audio.setSourceLooping(state().layers[i], true);
  }

  if (player_host) {
    if (SDL_WasInit(SDL_INIT_VIDEO)) {
      audio.initialize(true);
    }
    if (audio.sourceClipCount(state().intro) > 0) {
      audio.play(state().intro, true);
    }
  }
}

void tickDogWalkAudio(SceneInstance* scene, float delta_time, bool paused,
                      bool player_host) {
  if (!player_host) {
    return;
  }
  ensureDogWalkAudio(scene, player_host);
  AudioSystem& audio = AudioSystem::instance();
  const GameShell& shell = GameShell::instance();
  AudioBusVolumes volumes;
  volumes.master = shell.settings().master_volume;
  volumes.music = shell.settings().music_volume;
  volumes.ambience = shell.settings().ambience_volume;
  volumes.sfx = shell.settings().sfx_volume;
  volumes.ui = shell.settings().ui_volume;
  audio.applyBusVolumes(volumes);

  if (state().last_scene != scene) {
    state().last_scene = scene;
    state().have_choc = false;
    state().have_pinda = false;
    for (Placed& placed : state().sources) {
      placed.follow_id = k_invalid_entity_id;
      placed.follow_scanned = false;
    }
  }

  EntityId choc_id = k_invalid_entity_id;
  EntityId pinda_id = k_invalid_entity_id;
  Vec3 choc{0.0f};
  Vec3 pinda{0.0f};
  Vec3 listener{0.0f};
  Vec3 forward(0.0f, 1.0f, 0.0f);
  Vec3 up(0.0f, 0.0f, 1.0f);
  bool have_choc = false;
  bool have_pinda = false;
  if (scene != nullptr) {
    have_choc = findNamedOrGroup(*scene, "Chocomel", choc_id, choc);
    have_pinda = findPindaKid(*scene, pinda_id, pinda);
    EntityId cam_id = k_invalid_entity_id;
    scene->forEachCamera([&](EntityId id, const CameraComponent& cam) {
      if (!scene->isActiveInHierarchy(id)) {
        return;
      }
      if (cam.is_main || !isValid(cam_id)) {
        cam_id = id;
      }
    });
    if (isValid(cam_id)) {
      const Mat4 w = scene->getWorldMatrix(cam_id);
      listener = Vec3(w[3]);
      Vec3 z(w[2]);
      if (glm::length(z) > 1.0e-4f) {
        forward = -glm::normalize(z);
      }
      Vec3 y(w[1]);
      if (glm::length(y) > 1.0e-4f) {
        up = glm::normalize(y);
      }
    } else if (have_choc) {
      listener = choc;
    }
  }
  audio.setListener(listener, forward, up);

  for (Placed& placed : state().sources) {
    Vec3 pos = placed.local;
    if (placed.follow == DogWalkAudioFollow::Chocomel && have_choc) {
      pos = choc + placed.local;
    } else if (placed.follow == DogWalkAudioFollow::Pinda && have_pinda) {
      pos = pinda + placed.local;
    } else if (placed.follow == DogWalkAudioFollow::Leash) {
      Vec3 leash{0.0f};
      if (scene != nullptr && resolveCachedFollow(*scene, placed, "Leash", leash)) {
        pos = leash;
      } else if (have_choc) {
        pos = choc;
      }
    } else if (placed.follow == DogWalkAudioFollow::Named && scene != nullptr &&
               placed.follow_name != nullptr && placed.follow_name[0] != '\0') {
      Vec3 named_pos{0.0f};
      if (resolveCachedFollow(*scene, placed, placed.follow_name, named_pos)) {
        pos = named_pos;
      }
    }
    audio.setSourcePosition(placed.id, pos);
  }

  float choc_speed = 0.0f;
  if (have_choc) {
    if (state().have_choc && delta_time > 1.0e-4f) {
      choc_speed = glm::length(choc - state().last_choc) / delta_time;
    }
    state().last_choc = choc;
    state().have_choc = true;
  }
  float pinda_speed = 0.0f;
  if (have_pinda) {
    if (state().have_pinda && delta_time > 1.0e-4f) {
      pinda_speed = glm::length(pinda - state().last_pinda) / delta_time;
    }
    state().last_pinda = pinda;
    state().have_pinda = true;
  }
  const bool choc_moving = !paused && choc_speed > 0.45f;
  const bool pinda_moving = !paused && pinda_speed > 0.45f;
  for (const Placed& placed : state().sources) {
    if (!placed.footstep) {
      continue;
    }
    if (audio.sourceClipCount(placed.id) == 0) {
      if (audio.isPlaying(placed.id)) {
        audio.stop(placed.id);
      }
      continue;
    }
    const bool owner_moving =
        placed.follow == DogWalkAudioFollow::Pinda ? pinda_moving : choc_moving;
    if (owner_moving) {
      if (!audio.isPlaying(placed.id)) {
        audio.play(placed.id, false);
      }
    } else if (audio.isPlaying(placed.id)) {
      audio.stop(placed.id);
    }
  }

  const bool gameplay = player_host && shell.screen() == GameShellScreen::gameplay &&
                        !shell.gameplayPaused();
  const bool ending = player_host && shell.endingActive();
  const bool menu = player_host && shell.screen() == GameShellScreen::start;
  if (ending) {
    if (audio.isPlaying(state().intro)) {
      audio.stop(state().intro);
    }
    for (int i = 0; i < k_layer_count; ++i) {
      audio.stop(state().layers[i]);
    }
    if (audio.sourceClipCount(state().outro) > 0 &&
        !audio.isPlaying(state().outro)) {
      audio.play(state().outro, false);
    }
    state().gameplay_music = false;
  } else if (menu || !player_host) {
    if (player_host && audio.sourceClipCount(state().intro) > 0 &&
        !audio.isPlaying(state().intro)) {
      audio.play(state().intro, false);
    }
    if (!player_host) {
      audio.stop(state().intro);
    }
    for (int i = 0; i < k_layer_count; ++i) {
      audio.stop(state().layers[i]);
    }
    audio.stop(state().outro);
    state().gameplay_music = false;
  } else if (gameplay) {
    if (audio.isPlaying(state().intro)) {
      audio.stop(state().intro);
    }
    audio.stop(state().outro);
    if (!state().gameplay_music) {
      for (int i = 0; i < k_layer_count; ++i) {
        if (audio.sourceClipCount(state().layers[i]) > 0) {
          audio.play(state().layers[i], false);
        }
      }
      state().gameplay_music = true;
    }
  }

  Vec3 zone_pos = have_choc ? choc : listener;
  state().zone = pickZone(zone_pos);
  if (choc_speed >= 2.0f) {
    state().move = 2;
    if (choc_speed >= 4.5f) {
      state().move = 3;
    }
  } else if (choc_speed > 0.5f) {
    state().move = 1;
  } else {
    state().move = 0;
  }

  const bool ignore_move = state().zone == 3 || state().zone == 5 ||
                           state().zone == 6 || state().zone == 7;
  uint16_t bits = 0;
  if (!ignore_move) {
    bits = mergeBits(bits, k_dogwalk_music_move_bits[state().move],
                     k_dogwalk_music_move_written[state().move]);
  }
  const int zone_index = std::max(0, std::min(7, state().zone));
  bits = mergeBits(bits, k_dogwalk_music_zone_bits[zone_index],
                   k_dogwalk_music_zone_written[zone_index]);
  uint16_t custom_written = 0;
  const uint16_t custom = zoneCustomBits(zone_pos, custom_written);
  if (custom_written != 0) {
    bits = mergeBits(bits, custom, custom_written);
  }

  const float dt = std::max(delta_time, 0.0f);
  for (int i = 0; i < k_layer_count; ++i) {
    const bool on = (bits & (1u << i)) != 0 && state().gameplay_music && !paused;
    const float target = on ? k_live_layer_db : k_null_layer_db;
    const float speed = on ? k_attack : k_release;
    state().layer_db[i] += (target - state().layer_db[i]) * std::min(1.0f, speed * dt);
    audio.setSourceVolumeDb(state().layers[i], state().layer_db[i]);
  }
}

int dogWalkPlacedSourceCount() {
  return static_cast<int>(state().sources.size());
}

int dogWalkMusicLayerCount() {
  return k_layer_count;
}

int dogWalkMusicZoneCount() {
  return static_cast<int>(k_dogwalk_music_zone_count);
}

int dogWalkActiveMusicZone() { return state().zone; }

int dogWalkFootstepPlayingCount() {
  int n = 0;
  AudioSystem& audio = AudioSystem::instance();
  for (const Placed& placed : state().sources) {
    if (placed.footstep && audio.isPlaying(placed.id)) {
      ++n;
    }
  }
  return n;
}

}  // namespace Blunder
