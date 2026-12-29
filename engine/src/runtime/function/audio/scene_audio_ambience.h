#pragma once

#include <cstdint>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/base/core_export.h"
#include "runtime/core/math/math_types.h"

namespace Blunder {

class SceneInstance;

enum class SceneAudioFollow : uint8_t {
  World = 0,
  PrimaryActor = 1,
  SecondaryActor = 2,
  Anchor = 3,
  Named = 4,
};

struct SceneAudioSourceDef final {
  eastl::string name;
  SceneAudioFollow follow{SceneAudioFollow::World};
  eastl::string follow_name;
  Vec3 position{0.0f};
  float volume_db{0.0f};
  float pitch{1.0f};
  float unit_size{1.0f};
  float max_db{0.0f};
  float max_distance{0.0f};
  float panning_strength{1.0f};
  uint8_t bus{0};
  bool autoplay{false};
  bool looping{false};
  bool footstep{false};
  float random_pitch{1.0f};
  uint16_t clip_offset{0};
  uint16_t clip_count{0};
};

struct SceneAudioMusicZoneDef final {
  eastl::string name;
  uint8_t layer{0};
  Vec3 position{0.0f};
  float radius{1.0f};
  uint16_t custom_bits{0};
  uint16_t custom_written{0};
};

struct SceneAudioPreset final {
  eastl::string primary_actor;
  eastl::string secondary_actor;
  eastl::string secondary_actor_group;
  eastl::string anchor_entity;
  eastl::string intro_clip;
  eastl::string outro_clip;
  eastl::vector<eastl::string> music_layers;
  uint16_t music_move_bits[8]{};
  uint16_t music_move_written[8]{};
  uint16_t music_zone_bits[8]{};
  uint16_t music_zone_written[8]{};
  eastl::vector<int> ignore_move_zones;
  eastl::vector<eastl::string> clips;
  eastl::vector<SceneAudioSourceDef> sources;
  eastl::vector<SceneAudioMusicZoneDef> music_zones;
};

BLUNDER_CORE_API bool loadSceneAudioPresetFile(const char* file_path,
                                               SceneAudioPreset& out_preset);
BLUNDER_CORE_API bool loadSceneAudioPresetFromText(const char* yaml_text,
                                                   SceneAudioPreset& out_preset);
BLUNDER_CORE_API void setSceneAudioPreset(const SceneAudioPreset& preset);
BLUNDER_CORE_API void clearSceneAudioPreset();

BLUNDER_CORE_API void ensureSceneAudioAmbience(SceneInstance* scene,
                                               bool player_host);
BLUNDER_CORE_API void tickSceneAudioAmbience(SceneInstance* scene,
                                             float delta_time, bool paused,
                                             bool player_host);
BLUNDER_CORE_API void resetSceneAudioAmbience();

BLUNDER_CORE_API int sceneAudioPlacedSourceCount();
BLUNDER_CORE_API int sceneAudioMusicLayerCount();
BLUNDER_CORE_API int sceneAudioMusicZoneCount();
BLUNDER_CORE_API int sceneAudioActiveMusicZone();
BLUNDER_CORE_API int sceneAudioFootstepPlayingCount();

}  // namespace Blunder
