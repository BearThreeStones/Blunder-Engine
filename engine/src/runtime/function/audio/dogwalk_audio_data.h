#pragma once

#include <cstdint>

#include "runtime/core/base/core_export.h"
#include "runtime/core/math/math_types.h"

namespace Blunder {

enum class DogWalkAudioFollow : uint8_t {
  World = 0,
  Chocomel = 1,
  Pinda = 2,
  Leash = 3,
  Named = 4,
};

struct DogWalkAudioSource {
  const char* name;
  DogWalkAudioFollow follow;
  const char* follow_name;
  Vec3 position;
  float volume_db;
  float pitch;
  float unit_size;
  float max_db;
  float max_distance;
  float panning_strength;
  uint8_t bus;
  uint8_t autoplay;
  uint8_t looping;
  uint8_t footstep;
  float random_pitch;
  uint16_t clip_offset;
  uint16_t clip_count;
};

struct DogWalkMusicZone {
  const char* name;
  uint8_t layer;
  Vec3 position;
  float radius;
  uint16_t custom_bits;
  uint16_t custom_written;
};

BLUNDER_CORE_API
extern const char* const k_dogwalk_audio_clips[];
BLUNDER_CORE_API
extern const uint32_t k_dogwalk_audio_clip_count;
BLUNDER_CORE_API
extern const DogWalkAudioSource k_dogwalk_audio_sources[];
BLUNDER_CORE_API
extern const uint32_t k_dogwalk_audio_source_count;
BLUNDER_CORE_API
extern const DogWalkMusicZone k_dogwalk_music_zones[];
BLUNDER_CORE_API
extern const uint32_t k_dogwalk_music_zone_count;
BLUNDER_CORE_API
extern const char* const k_dogwalk_music_layers[];
BLUNDER_CORE_API
extern const uint32_t k_dogwalk_music_layer_count;
BLUNDER_CORE_API
extern const char* k_dogwalk_intro_clip;
BLUNDER_CORE_API
extern const char* k_dogwalk_outro_clip;
BLUNDER_CORE_API
extern const uint16_t k_dogwalk_music_move_bits[8];
BLUNDER_CORE_API
extern const uint16_t k_dogwalk_music_move_written[8];
BLUNDER_CORE_API
extern const uint16_t k_dogwalk_music_zone_bits[8];
BLUNDER_CORE_API
extern const uint16_t k_dogwalk_music_zone_written[8];

}  // namespace Blunder
