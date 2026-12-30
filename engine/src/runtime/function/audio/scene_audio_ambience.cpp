#include "runtime/function/audio/scene_audio_ambience.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>

#include <SDL3/SDL.h>
#include <yaml-cpp/yaml.h>

#include "runtime/function/audio/audio_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/platform/file_system/file_system.h"

namespace Blunder {
namespace {

constexpr float k_null_layer_db = -60.0f;
constexpr float k_live_layer_db = 0.0f;
constexpr float k_attack = 0.975f;
constexpr float k_release = 0.135f;
constexpr const char* k_default_preset_rel = "Assets/Audio/world_audio.yaml";

struct Placed {
  AudioSourceId id{k_invalid_audio_source};
  SceneAudioFollow follow{SceneAudioFollow::World};
  eastl::string follow_name;
  Vec3 local{0.0f};
  EntityId follow_id{k_invalid_entity_id};
  bool follow_scanned{false};
  bool footstep{false};
};

struct State {
  bool placed{false};
  bool has_preset{false};
  bool auto_discover_attempted{false};
  SceneAudioPreset preset{};
  const SceneInstance* last_scene{nullptr};
  eastl::vector<Placed> sources;
  AudioSourceId intro{k_invalid_audio_source};
  AudioSourceId outro{k_invalid_audio_source};
  eastl::vector<AudioSourceId> layers;
  eastl::vector<float> layer_db;
  int zone{1};
  int move{0};
  Vec3 last_primary{0.0f};
  bool have_primary{false};
  Vec3 last_secondary{0.0f};
  bool have_secondary{false};
  bool gameplay_music{false};
};

State& state() {
  static State* s = new State();
  return *s;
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

void readU8(const YAML::Node& node, const char* key, uint8_t& out) {
  if (const YAML::Node v = node[key]; v && v.IsScalar()) {
    out = static_cast<uint8_t>(v.as<int>());
  }
}

void readU16(const YAML::Node& node, const char* key, uint16_t& out) {
  if (const YAML::Node v = node[key]; v && v.IsScalar()) {
    out = static_cast<uint16_t>(v.as<int>());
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

void readU16Table(const YAML::Node& node, const char* key, uint16_t out[8]) {
  const YAML::Node v = node[key];
  if (!v || !v.IsSequence()) {
    return;
  }
  for (size_t i = 0; i < v.size() && i < 8u; ++i) {
    out[i] = static_cast<uint16_t>(v[i].as<int>());
  }
}

SceneAudioFollow parseFollowMode(const YAML::Node& node) {
  if (!node || !node.IsScalar()) {
    return SceneAudioFollow::World;
  }
  const std::string s = node.as<std::string>();
  if (s == "primary" || s == "1") {
    return SceneAudioFollow::PrimaryActor;
  }
  if (s == "secondary" || s == "2") {
    return SceneAudioFollow::SecondaryActor;
  }
  if (s == "anchor" || s == "3") {
    return SceneAudioFollow::Anchor;
  }
  if (s == "named" || s == "4") {
    return SceneAudioFollow::Named;
  }
  return SceneAudioFollow::World;
}

bool parsePresetNode(const YAML::Node& root, SceneAudioPreset& out_preset) {
  if (!root || !root.IsMap()) {
    return false;
  }
  SceneAudioPreset parsed{};

  if (const YAML::Node actors = root["actors"]; actors && actors.IsMap()) {
    readString(actors, "primary_actor", parsed.primary_actor);
    readString(actors, "secondary_actor", parsed.secondary_actor);
    readString(actors, "secondary_actor_group", parsed.secondary_actor_group);
    readString(actors, "anchor_entity", parsed.anchor_entity);
  }
  readString(root, "intro_clip", parsed.intro_clip);
  readString(root, "outro_clip", parsed.outro_clip);
  readU16Table(root, "music_move_bits", parsed.music_move_bits);
  readU16Table(root, "music_move_written", parsed.music_move_written);
  readU16Table(root, "music_zone_bits", parsed.music_zone_bits);
  readU16Table(root, "music_zone_written", parsed.music_zone_written);

  if (const YAML::Node ignore = root["ignore_move_zones"];
      ignore && ignore.IsSequence()) {
    for (const YAML::Node& item : ignore) {
      if (item.IsScalar()) {
        parsed.ignore_move_zones.push_back(item.as<int>());
      }
    }
  }

  if (const YAML::Node layers = root["music_layers"];
      layers && layers.IsSequence()) {
    for (const YAML::Node& item : layers) {
      if (item.IsScalar()) {
        const std::string s = item.as<std::string>();
        parsed.music_layers.emplace_back(s.data(), s.size());
      }
    }
  }

  if (const YAML::Node clips = root["clips"]; clips && clips.IsSequence()) {
    for (const YAML::Node& item : clips) {
      if (item.IsScalar()) {
        const std::string s = item.as<std::string>();
        parsed.clips.emplace_back(s.data(), s.size());
      }
    }
  }

  if (const YAML::Node zones = root["music_zones"];
      zones && zones.IsSequence()) {
    for (const YAML::Node& item : zones) {
      if (!item.IsMap()) {
        continue;
      }
      SceneAudioMusicZoneDef z{};
      readString(item, "name", z.name);
      readU8(item, "layer", z.layer);
      readVec3(item, "position", z.position);
      readFloat(item, "radius", z.radius);
      readU16(item, "custom_bits", z.custom_bits);
      readU16(item, "custom_written", z.custom_written);
      parsed.music_zones.push_back(eastl::move(z));
    }
  }

  if (const YAML::Node sources = root["sources"];
      sources && sources.IsSequence()) {
    for (const YAML::Node& item : sources) {
      if (!item.IsMap()) {
        continue;
      }
      SceneAudioSourceDef src{};
      readString(item, "name", src.name);
      src.follow = parseFollowMode(item["follow"]);
      readString(item, "follow_name", src.follow_name);
      readVec3(item, "position", src.position);
      readFloat(item, "volume_db", src.volume_db);
      readFloat(item, "pitch", src.pitch);
      readFloat(item, "unit_size", src.unit_size);
      readFloat(item, "max_db", src.max_db);
      readFloat(item, "max_distance", src.max_distance);
      readFloat(item, "panning_strength", src.panning_strength);
      readU8(item, "bus", src.bus);
      readBool(item, "autoplay", src.autoplay);
      readBool(item, "looping", src.looping);
      readBool(item, "footstep", src.footstep);
      readFloat(item, "random_pitch", src.random_pitch);
      readU16(item, "clip_offset", src.clip_offset);
      readU16(item, "clip_count", src.clip_count);
      parsed.sources.push_back(eastl::move(src));
    }
  }

  out_preset = eastl::move(parsed);
  return true;
}

bool findNamedOrGroup(const SceneInstance& scene, const char* name,
                      const char* group, EntityId& out_id, Vec3& out_pos) {
  if (name != nullptr && name[0] != '\0') {
    const EntityId by_name = scene.findEntityByName(name);
    if (isValid(by_name) && scene.isActiveInHierarchy(by_name)) {
      out_id = by_name;
      out_pos = Vec3(scene.getWorldMatrix(by_name)[3]);
      return true;
    }
  }
  const char* group_key = (group != nullptr && group[0] != '\0') ? group : name;
  if (group_key == nullptr || group_key[0] == '\0') {
    return false;
  }
  bool found = false;
  scene.forEachEntity([&](EntityId id, const Entity&) {
    if (found || !scene.isActiveInHierarchy(id) ||
        !scene.isInGroup(id, group_key)) {
      return;
    }
    out_id = id;
    out_pos = Vec3(scene.getWorldMatrix(id)[3]);
    found = true;
  });
  return found;
}

void resolveActors(const SceneInstance& scene, const SceneAudioPreset& preset,
                   bool& out_have_primary, EntityId& out_primary_id,
                   Vec3& out_primary, bool& out_have_secondary,
                   EntityId& out_secondary_id, Vec3& out_secondary) {
  out_have_primary = findNamedOrGroup(scene, preset.primary_actor.c_str(),
                                      preset.primary_actor.c_str(),
                                      out_primary_id, out_primary);
  out_have_secondary = findNamedOrGroup(
      scene, preset.secondary_actor.c_str(),
      preset.secondary_actor_group.c_str(), out_secondary_id, out_secondary);

  if (!out_have_primary || !out_have_secondary) {
    eastl::vector<EntityId> controllers;
    scene.forEachCharacterController(
        [&](EntityId id, const CharacterControllerComponent&) {
          if (scene.isActiveInHierarchy(id)) {
            controllers.push_back(id);
          }
        });
    if (!out_have_primary && !controllers.empty()) {
      out_primary_id = controllers[0];
      out_primary = Vec3(scene.getWorldMatrix(out_primary_id)[3]);
      out_have_primary = true;
    }
    if (!out_have_secondary && controllers.size() > 1u) {
      out_secondary_id = controllers[1];
      out_secondary = Vec3(scene.getWorldMatrix(out_secondary_id)[3]);
      out_have_secondary = true;
    }
  }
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
  if (!findNamedOrGroup(scene, name, name, id, out_pos)) {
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
      audio.addSearchRoot((root / "Assets").string().c_str());
      audio.addSearchRoot((root / "Assets" / "Audio").string().c_str());
      audio.addSearchRoot((root / "assets").string().c_str());
      audio.addSearchRoot((root / "assets" / "Audio").string().c_str());
    }
  }
  if (const char* env = std::getenv("BLUNDER_AUDIO_ROOT");
      env != nullptr && env[0] != '\0') {
    audio.addSearchRoot(env);
  }
}

void autoDiscoverProjectPreset() {
  State& s = state();
  if (s.has_preset || s.auto_discover_attempted) {
    return;
  }
  if (!g_runtime_global_context.m_file_system) {
    return;
  }
  const auto root = g_runtime_global_context.m_file_system->getProjectRoot();
  if (root.empty()) {
    return;
  }
  s.auto_discover_attempted = true;
  const std::filesystem::path candidate = root / k_default_preset_rel;
  if (!std::filesystem::is_regular_file(candidate)) {
    return;
  }
  SceneAudioPreset loaded{};
  if (loadSceneAudioPresetFile(candidate.string().c_str(), loaded)) {
    s.preset = eastl::move(loaded);
    s.has_preset = true;
  }
}

uint16_t mergeBits(uint16_t current, uint16_t bits, uint16_t written) {
  return static_cast<uint16_t>((current & ~written) | (bits & written));
}

int pickZone(const SceneAudioPreset& preset, const Vec3& pos) {
  int best = state().zone;
  float best_d = 1.0e9f;
  for (const SceneAudioMusicZoneDef& zone : preset.music_zones) {
    const Vec3 d = pos - zone.position;
    const float dist = std::sqrt(d.x * d.x + d.y * d.y);
    if (dist <= zone.radius && dist < best_d) {
      best_d = dist;
      best = static_cast<int>(zone.layer);
    }
  }
  return best;
}

uint16_t zoneCustomBits(const SceneAudioPreset& preset, const Vec3& pos,
                        uint16_t& written) {
  written = 0;
  uint16_t bits = 0;
  float best_d = 1.0e9f;
  for (const SceneAudioMusicZoneDef& zone : preset.music_zones) {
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

bool shouldIgnoreMoveInZone(const SceneAudioPreset& preset, int zone) {
  for (int ignored : preset.ignore_move_zones) {
    if (ignored == zone) {
      return true;
    }
  }
  return false;
}

}  // namespace

bool loadSceneAudioPresetFile(const char* file_path,
                              SceneAudioPreset& out_preset) {
  if (file_path == nullptr || file_path[0] == '\0') {
    return false;
  }
  try {
    const YAML::Node root = YAML::LoadFile(file_path);
    return parsePresetNode(root, out_preset);
  } catch (const YAML::Exception&) {
    return false;
  }
}

bool loadSceneAudioPresetFromText(const char* yaml_text,
                                  SceneAudioPreset& out_preset) {
  if (yaml_text == nullptr || yaml_text[0] == '\0') {
    return false;
  }
  try {
    const YAML::Node root = YAML::Load(yaml_text);
    return parsePresetNode(root, out_preset);
  } catch (const YAML::Exception&) {
    return false;
  }
}

void setSceneAudioPreset(const SceneAudioPreset& preset) {
  State& s = state();
  s.preset = preset;
  s.has_preset = true;
  s.auto_discover_attempted = true;
}

void clearSceneAudioPreset() {
  State& s = state();
  s.preset = SceneAudioPreset{};
  s.has_preset = false;
  s.auto_discover_attempted = false;
}

void resetSceneAudioAmbience() {
  AudioSystem::instance().clearSources();
  State& s = state();
  const bool keep_preset = s.has_preset;
  SceneAudioPreset preserved = keep_preset ? eastl::move(s.preset) : SceneAudioPreset{};
  s = State{};
  s.has_preset = keep_preset;
  s.preset = eastl::move(preserved);
  s.auto_discover_attempted = keep_preset;
}

void ensureSceneAudioAmbience(SceneInstance* scene, bool player_host) {
  (void)scene;
  AudioSystem& audio = AudioSystem::instance();
  if (!audio.isInitialized()) {
    audio.initialize(player_host);
  }
  addDefaultRoots(audio);
  autoDiscoverProjectPreset();

  State& s = state();
  if (s.placed || !s.has_preset) {
    return;
  }
  s.placed = true;
  const SceneAudioPreset& preset = s.preset;
  const size_t layer_count = preset.music_layers.size();
  s.layers.assign(layer_count, k_invalid_audio_source);
  s.layer_db.assign(layer_count, k_null_layer_db);

  s.sources.reserve(preset.sources.size());
  for (const SceneAudioSourceDef& src : preset.sources) {
    AudioSourceDesc desc{};
    desc.name = src.name.c_str();
    desc.bus = static_cast<AudioBus>(src.bus);
    desc.spatial = true;
    desc.position = src.position;
    desc.volume_db = src.volume_db;
    desc.pitch = src.pitch;
    desc.unit_size = src.unit_size;
    desc.max_db = src.max_db;
    desc.max_distance = src.max_distance;
    desc.panning_strength = src.panning_strength;
    desc.looping = src.looping;
    desc.autoplay = player_host && src.autoplay;
    desc.random_pitch = src.random_pitch;
    const AudioSourceId id = audio.createSource(desc);
    for (uint16_t c = 0; c < src.clip_count; ++c) {
      const size_t idx = static_cast<size_t>(src.clip_offset) + c;
      if (idx < preset.clips.size()) {
        audio.addSourceClip(id, audio.loadClip(preset.clips[idx].c_str()));
      }
    }
    if (desc.autoplay && audio.sourceClipCount(id) > 0) {
      audio.play(id, true);
    }
    Placed placed{};
    placed.id = id;
    placed.follow = src.follow;
    placed.follow_name = src.follow_name;
    placed.local = src.position;
    placed.footstep = src.footstep;
    s.sources.push_back(eastl::move(placed));
  }

  if (!preset.intro_clip.empty()) {
    AudioSourceDesc intro{};
    intro.name = "BGM_Intro";
    intro.bus = AudioBus::Music;
    intro.spatial = false;
    intro.looping = true;
    intro.autoplay = false;
    intro.volume_db = 4.5f;
    s.intro = audio.createSource(intro);
    audio.addSourceClip(s.intro, audio.loadClip(preset.intro_clip.c_str()));
    audio.setSourceLooping(s.intro, true);
  }

  if (!preset.outro_clip.empty()) {
    AudioSourceDesc outro{};
    outro.name = "BGM_Outro";
    outro.bus = AudioBus::Music;
    outro.spatial = false;
    outro.looping = true;
    outro.volume_db = 4.5f;
    s.outro = audio.createSource(outro);
    audio.addSourceClip(s.outro, audio.loadClip(preset.outro_clip.c_str()));
  }

  for (size_t i = 0; i < layer_count; ++i) {
    AudioSourceDesc layer{};
    layer.name = preset.music_layers[i].c_str();
    layer.bus = AudioBus::Music;
    layer.spatial = false;
    layer.looping = true;
    layer.volume_db = k_null_layer_db;
    s.layers[i] = audio.createSource(layer);
    audio.addSourceClip(s.layers[i],
                        audio.loadClip(preset.music_layers[i].c_str()));
    audio.setSourceLooping(s.layers[i], true);
  }

  if (player_host) {
    if (SDL_WasInit(SDL_INIT_VIDEO)) {
      audio.initialize(true);
    }
    if (s.intro != k_invalid_audio_source && audio.sourceClipCount(s.intro) > 0) {
      audio.play(s.intro, true);
    }
  }
}

void tickSceneAudioAmbience(SceneInstance* scene, float delta_time, bool paused,
                            bool player_host) {
  if (!player_host) {
    return;
  }
  ensureSceneAudioAmbience(scene, player_host);
  State& s = state();
  AudioSystem& audio = AudioSystem::instance();
  const GameShell& shell = GameShell::instance();
  AudioBusVolumes volumes;
  volumes.master = shell.settings().master_volume;
  volumes.music = shell.settings().music_volume;
  volumes.ambience = shell.settings().ambience_volume;
  volumes.sfx = shell.settings().sfx_volume;
  volumes.ui = shell.settings().ui_volume;
  audio.applyBusVolumes(volumes);

  Vec3 listener{0.0f};
  Vec3 forward(0.0f, 1.0f, 0.0f);
  Vec3 up(0.0f, 0.0f, 1.0f);
  EntityId cam_id = k_invalid_entity_id;
  if (scene != nullptr) {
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
      const Vec3 z(w[2]);
      if (glm::length(z) > 1.0e-4f) {
        forward = -glm::normalize(z);
      }
      const Vec3 y(w[1]);
      if (glm::length(y) > 1.0e-4f) {
        up = glm::normalize(y);
      }
    }
  }
  if (!s.has_preset) {
    audio.setListener(listener, forward, up);
    return;
  }
  const SceneAudioPreset& preset = s.preset;

  if (s.last_scene != scene) {
    s.last_scene = scene;
    s.have_primary = false;
    s.have_secondary = false;
    for (Placed& placed : s.sources) {
      placed.follow_id = k_invalid_entity_id;
      placed.follow_scanned = false;
    }
  }

  EntityId primary_id = k_invalid_entity_id;
  EntityId secondary_id = k_invalid_entity_id;
  Vec3 primary{0.0f};
  Vec3 secondary{0.0f};
  bool have_primary = false;
  bool have_secondary = false;
  if (scene != nullptr) {
    resolveActors(*scene, preset, have_primary, primary_id, primary,
                  have_secondary, secondary_id, secondary);
    if (!isValid(cam_id) && have_primary) {
      listener = primary;
    }
  }
  audio.setListener(listener, forward, up);

  for (Placed& placed : s.sources) {
    Vec3 pos = placed.local;
    if (placed.follow == SceneAudioFollow::PrimaryActor && have_primary) {
      pos = primary + placed.local;
    } else if (placed.follow == SceneAudioFollow::SecondaryActor &&
               have_secondary) {
      pos = secondary + placed.local;
    } else if (placed.follow == SceneAudioFollow::Anchor) {
      Vec3 anchor{0.0f};
      if (scene != nullptr &&
          resolveCachedFollow(*scene, placed, preset.anchor_entity.c_str(),
                              anchor)) {
        pos = anchor;
      } else if (have_primary) {
        pos = primary;
      }
    } else if (placed.follow == SceneAudioFollow::Named && scene != nullptr &&
               !placed.follow_name.empty()) {
      Vec3 named_pos{0.0f};
      if (resolveCachedFollow(*scene, placed, placed.follow_name.c_str(),
                              named_pos)) {
        pos = named_pos;
      }
    }
    audio.setSourcePosition(placed.id, pos);
  }

  float primary_speed = 0.0f;
  if (have_primary) {
    if (s.have_primary && delta_time > 1.0e-4f) {
      primary_speed = glm::length(primary - s.last_primary) / delta_time;
    }
    s.last_primary = primary;
    s.have_primary = true;
  }
  float secondary_speed = 0.0f;
  if (have_secondary) {
    if (s.have_secondary && delta_time > 1.0e-4f) {
      secondary_speed = glm::length(secondary - s.last_secondary) / delta_time;
    }
    s.last_secondary = secondary;
    s.have_secondary = true;
  }
  const bool primary_moving = !paused && primary_speed > 0.45f;
  const bool secondary_moving = !paused && secondary_speed > 0.45f;
  for (const Placed& placed : s.sources) {
    if (!placed.footstep) {
      continue;
    }
    if (audio.sourceClipCount(placed.id) == 0) {
      if (audio.isPlaying(placed.id)) {
        audio.stop(placed.id);
      }
      continue;
    }
    const bool owner_moving = placed.follow == SceneAudioFollow::SecondaryActor
                                  ? secondary_moving
                                  : primary_moving;
    if (owner_moving) {
      if (!audio.isPlaying(placed.id)) {
        audio.play(placed.id, false);
      }
    } else if (audio.isPlaying(placed.id)) {
      audio.stop(placed.id);
    }
  }

  const bool gameplay = player_host &&
                        shell.screen() == GameShellScreen::gameplay &&
                        !shell.gameplayPaused();
  const bool ending = player_host && shell.endingActive();
  const bool menu = player_host && shell.screen() == GameShellScreen::start;
  if (ending) {
    if (s.intro != k_invalid_audio_source && audio.isPlaying(s.intro)) {
      audio.stop(s.intro);
    }
    for (AudioSourceId layer_id : s.layers) {
      audio.stop(layer_id);
    }
    if (s.outro != k_invalid_audio_source &&
        audio.sourceClipCount(s.outro) > 0 && !audio.isPlaying(s.outro)) {
      audio.play(s.outro, false);
    }
    s.gameplay_music = false;
  } else if (menu || !player_host) {
    if (player_host && s.intro != k_invalid_audio_source &&
        audio.sourceClipCount(s.intro) > 0 && !audio.isPlaying(s.intro)) {
      audio.play(s.intro, false);
    }
    if (!player_host && s.intro != k_invalid_audio_source) {
      audio.stop(s.intro);
    }
    for (AudioSourceId layer_id : s.layers) {
      audio.stop(layer_id);
    }
    if (s.outro != k_invalid_audio_source) {
      audio.stop(s.outro);
    }
    s.gameplay_music = false;
  } else if (gameplay) {
    if (s.intro != k_invalid_audio_source && audio.isPlaying(s.intro)) {
      audio.stop(s.intro);
    }
    if (s.outro != k_invalid_audio_source) {
      audio.stop(s.outro);
    }
    if (!s.gameplay_music) {
      for (AudioSourceId layer_id : s.layers) {
        if (audio.sourceClipCount(layer_id) > 0) {
          audio.play(layer_id, false);
        }
      }
      s.gameplay_music = true;
    }
  }

  const Vec3 zone_pos = have_primary ? primary : listener;
  s.zone = pickZone(preset, zone_pos);
  if (primary_speed >= 2.0f) {
    s.move = primary_speed >= 4.5f ? 3 : 2;
  } else if (primary_speed > 0.5f) {
    s.move = 1;
  } else {
    s.move = 0;
  }

  uint16_t bits = 0;
  if (!shouldIgnoreMoveInZone(preset, s.zone)) {
    bits = mergeBits(bits, preset.music_move_bits[s.move],
                     preset.music_move_written[s.move]);
  }
  const int zone_index = std::max(0, std::min(7, s.zone));
  bits = mergeBits(bits, preset.music_zone_bits[zone_index],
                   preset.music_zone_written[zone_index]);
  uint16_t custom_written = 0;
  const uint16_t custom = zoneCustomBits(preset, zone_pos, custom_written);
  if (custom_written != 0) {
    bits = mergeBits(bits, custom, custom_written);
  }

  const float dt = std::max(delta_time, 0.0f);
  for (size_t i = 0; i < s.layers.size(); ++i) {
    const bool on =
        (bits & (1u << i)) != 0 && s.gameplay_music && !paused;
    const float target = on ? k_live_layer_db : k_null_layer_db;
    const float speed = on ? k_attack : k_release;
    s.layer_db[i] += (target - s.layer_db[i]) * std::min(1.0f, speed * dt);
    audio.setSourceVolumeDb(s.layers[i], s.layer_db[i]);
  }
}

int sceneAudioPlacedSourceCount() {
  return static_cast<int>(state().sources.size());
}

int sceneAudioMusicLayerCount() {
  return static_cast<int>(state().preset.music_layers.size());
}

int sceneAudioMusicZoneCount() {
  return static_cast<int>(state().preset.music_zones.size());
}

int sceneAudioActiveMusicZone() { return state().zone; }

int sceneAudioFootstepPlayingCount() {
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
