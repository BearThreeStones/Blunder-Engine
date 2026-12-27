#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"

namespace Blunder {

enum class AudioBus : uint8_t {
  Master = 0,
  Music = 1,
  Ambience = 2,
  SFX = 3,
  UI = 4,
  Count = 5,
};

using AudioClipId = uint32_t;
using AudioSourceId = uint32_t;
inline constexpr AudioClipId k_invalid_audio_clip = 0;
inline constexpr AudioSourceId k_invalid_audio_source = 0;

struct AudioBusVolumes {
  float master{1.0f};
  float music{1.0f};
  float ambience{1.0f};
  float sfx{1.0f};
  float ui{1.0f};
};

struct AudioSourceDesc {
  const char* name{""};
  AudioBus bus{AudioBus::SFX};
  bool spatial{true};
  Vec3 position{0.0f};
  float volume_db{0.0f};
  float pitch{1.0f};
  float unit_size{10.0f};
  float max_db{3.0f};
  float max_distance{0.0f};
  float panning_strength{1.0f};
  bool looping{false};
  bool autoplay{false};
  float random_pitch{1.0f};
};

class BLUNDER_CORE_API AudioSystem final {
 public:
  static AudioSystem& instance();

  void initialize(bool open_device);
  void shutdown();
  bool isInitialized() const { return m_initialized; }
  bool deviceOpen() const { return m_device_open; }

  void addSearchRoot(const char* path);
  void clearSearchRoots();

  void applyBusVolumes(const AudioBusVolumes& volumes);
  float shellVolume(AudioBus bus) const;
  float effectiveBusGain(AudioBus bus) const;

  AudioClipId loadClip(const char* key);
  AudioClipId makeTone(const char* key, float hz, float seconds);
  const char* clipKey(AudioClipId id) const;
  uint32_t clipCount() const;

  AudioSourceId createSource(const AudioSourceDesc& desc);
  void addSourceClip(AudioSourceId id, AudioClipId clip);
  void destroySource(AudioSourceId id);
  void clearSources();
  void play(AudioSourceId id, bool restart = true);
  void stop(AudioSourceId id);
  void setSourcePosition(AudioSourceId id, const Vec3& position);
  void setSourceVolumeDb(AudioSourceId id, float volume_db);
  void setSourcePlaying(AudioSourceId id, bool playing);
  void setSourceLooping(AudioSourceId id, bool looping);
  bool isPlaying(AudioSourceId id) const;
  AudioBus sourceBus(AudioSourceId id) const;
  const char* sourceName(AudioSourceId id) const;
  uint32_t sourceCount() const;
  uint32_t sourceClipCount(AudioSourceId id) const;
  uint32_t playingCount() const;
  AudioSourceId findSource(const char* name) const;
  AudioClipId sourceActiveClip(AudioSourceId id) const;

  void setListener(const Vec3& position, const Vec3& forward, const Vec3& up);
  void setRandomSeed(uint32_t seed);

  void mixFrames(float* interleaved_stereo, int frames);
  float lastMixPeak() const { return m_last_peak; }
  int sampleRate() const { return k_sample_rate; }

  static constexpr int k_sample_rate = 48000;
  void onDeviceStream(void* stream, int additional_amount);

 private:
  struct Clip {
    eastl::string key;
    eastl::vector<float> samples;
    int channels{2};
  };
  struct Voice {
    uint32_t id{0};
    eastl::string name;
    AudioBus bus{AudioBus::SFX};
    bool spatial{true};
    Vec3 position{0.0f};
    float volume_db{0.0f};
    float pitch{1.0f};
    float unit_size{10.0f};
    float max_db{3.0f};
    float max_distance{0.0f};
    float panning_strength{1.0f};
    bool looping{false};
    bool playing{false};
    float random_pitch{1.0f};
    float cursor{0.0f};
    float play_pitch{1.0f};
    eastl::vector<AudioClipId> clips;
    AudioClipId active_clip{k_invalid_audio_clip};
  };

  AudioSystem() = default;
  Voice* findVoice(AudioSourceId id);
  const Voice* findVoice(AudioSourceId id) const;
  AudioClipId internTone(const eastl::string& key, float hz, float seconds);
  bool decodeFile(const eastl::string& path, Clip& out);
  eastl::string resolveClipPath(const char* key) const;
  void chooseClip(Voice& voice);
  bool clipHasAudioUnlocked(AudioClipId id) const;
  uint32_t nextRand();
  float rand01();
  bool m_initialized{false};
  bool m_device_open{false};
  void* m_stream{nullptr};
  eastl::vector<eastl::string> m_roots;
  eastl::vector<eastl::string> m_missing_keys;
  eastl::vector<Clip> m_clips;
  eastl::vector<Voice> m_voices;
  uint32_t m_next_clip{1};
  uint32_t m_next_source{1};
  float m_shell[(int)AudioBus::Count]{1, 1, 1, 1, 1};
  float m_bus_default[(int)AudioBus::Count]{};
  Vec3 m_listener_pos{0.0f};
  Vec3 m_listener_fwd{0.0f, 1.0f, 0.0f};
  Vec3 m_listener_up{0.0f, 0.0f, 1.0f};
  uint32_t m_rng{0xC0FFEEu};
  float m_last_peak{0.0f};
  eastl::vector<float> m_mix_scratch;
};

}  // namespace Blunder
