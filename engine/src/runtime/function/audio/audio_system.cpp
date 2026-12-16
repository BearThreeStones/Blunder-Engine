#include "runtime/function/audio/audio_system.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>

#include <SDL3/SDL.h>

#include "runtime/core/base/macro.h"
#include "runtime/core/log/log_system.h"

extern "C" {
int stb_vorbis_decode_filename(const char* filename, int* channels,
                               int* sample_rate, short** output);
}

namespace Blunder {
namespace {

std::mutex g_audio_mutex;

float dbToLin(float db) {
  if (db <= -80.0f) {
    return 0.0f;
  }
  return std::pow(10.0f, db / 20.0f);
}

float clampf(float v, float lo, float hi) {
  return std::max(lo, std::min(hi, v));
}

void SDLCALL audioStreamCallback(void* userdata, SDL_AudioStream* stream,
                                 int additional_amount, int total_amount) {
  (void)total_amount;
  auto* self = static_cast<AudioSystem*>(userdata);
  if (self != nullptr) {
    self->onDeviceStream(stream, additional_amount);
  }
}

}  // namespace

AudioSystem& AudioSystem::instance() {
  static AudioSystem* sys = new AudioSystem();
  return *sys;
}

void AudioSystem::initialize(bool open_device) {
  bool need_device = false;
  {
    std::lock_guard<std::mutex> lock(g_audio_mutex);
    if (!m_initialized) {
      m_bus_default[(int)AudioBus::Master] = dbToLin(-0.030508f);
      m_bus_default[(int)AudioBus::Music] = dbToLin(-3.01601f);
      m_bus_default[(int)AudioBus::Ambience] = dbToLin(0.0672607f);
      m_bus_default[(int)AudioBus::SFX] = dbToLin(0.962727f);
      m_bus_default[(int)AudioBus::UI] = dbToLin(0.002822876f);
      m_mix_scratch.resize(static_cast<size_t>(k_sample_rate / 2 * 2));
      m_initialized = true;
    }
    need_device = open_device && !m_device_open;
  }
  if (!need_device) {
    return;
  }
  if (!SDL_WasInit(SDL_INIT_AUDIO)) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
      LOG_WARN("[Audio] SDL_INIT_AUDIO failed: {}", SDL_GetError());
      return;
    }
  }
  SDL_AudioSpec spec{};
  spec.freq = k_sample_rate;
  spec.format = SDL_AUDIO_F32;
  spec.channels = 2;
  SDL_AudioStream* stream = SDL_OpenAudioDeviceStream(
      SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audioStreamCallback, this);
  if (stream == nullptr) {
    LOG_WARN("[Audio] OpenAudioDeviceStream failed: {}", SDL_GetError());
    return;
  }
  {
    std::lock_guard<std::mutex> lock(g_audio_mutex);
    m_stream = stream;
    m_device_open = true;
  }
  SDL_ResumeAudioStreamDevice(stream);
  LOG_INFO("[Audio] playback device open ({} Hz stereo F32)", k_sample_rate);
}

void AudioSystem::shutdown() {
  void* stream = nullptr;
  {
    std::lock_guard<std::mutex> lock(g_audio_mutex);
    stream = m_stream;
    m_stream = nullptr;
    m_device_open = false;
  }
  if (stream != nullptr) {
    SDL_DestroyAudioStream(static_cast<SDL_AudioStream*>(stream));
  }
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  m_voices.clear();
  m_clips.clear();
  m_missing_keys.clear();
  m_initialized = false;
}

void AudioSystem::addSearchRoot(const char* path) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  if (path == nullptr || path[0] == '\0') {
    return;
  }
  eastl::string root(path);
  for (const eastl::string& existing : m_roots) {
    if (existing == root) {
      return;
    }
  }
  m_roots.push_back(root);
  m_missing_keys.clear();
}

void AudioSystem::clearSearchRoots() {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  m_roots.clear();
  m_missing_keys.clear();
}

void AudioSystem::applyBusVolumes(const AudioBusVolumes& volumes) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  m_shell[(int)AudioBus::Master] = clampf(volumes.master, 0.0f, 1.0f);
  m_shell[(int)AudioBus::Music] = clampf(volumes.music, 0.0f, 1.0f);
  m_shell[(int)AudioBus::Ambience] = clampf(volumes.ambience, 0.0f, 1.0f);
  m_shell[(int)AudioBus::SFX] = clampf(volumes.sfx, 0.0f, 1.0f);
  m_shell[(int)AudioBus::UI] = clampf(volumes.ui, 0.0f, 1.0f);
}

float AudioSystem::shellVolume(AudioBus bus) const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  return m_shell[(int)bus];
}

float AudioSystem::effectiveBusGain(AudioBus bus) const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  const float master = m_shell[(int)AudioBus::Master] *
                       m_bus_default[(int)AudioBus::Master];
  if (bus == AudioBus::Master) {
    return master;
  }
  return master * m_shell[(int)bus] * m_bus_default[(int)bus];
}

eastl::string AudioSystem::resolveClipPath(const char* key) const {
  if (key == nullptr || key[0] == '\0') {
    return {};
  }
  auto try_path = [](const eastl::string& p) -> eastl::string {
    std::error_code ec;
    if (std::filesystem::exists(std::filesystem::u8path(p.c_str()), ec)) {
      return p;
    }
    return {};
  };
  eastl::string direct = try_path(key);
  if (!direct.empty()) {
    return direct;
  }
  const eastl::string k(key);
  for (const eastl::string& root : m_roots) {
    eastl::string hit = try_path(root + "/" + k);
    if (!hit.empty()) {
      return hit;
    }
    if (k.find("assets/") == eastl::string::npos) {
      hit = try_path(root + "/assets/" + k);
      if (!hit.empty()) {
        return hit;
      }
    }
  }
  return {};
}

bool AudioSystem::decodeFile(const eastl::string& path, Clip& out) {
  SDL_AudioSpec src{};
  Uint8* wav_buf = nullptr;
  Uint32 wav_len = 0;
  eastl::vector<float> converted;
  const bool is_wav =
      path.size() >= 4 &&
      (path.substr(path.size() - 4) == ".wav" ||
       path.substr(path.size() - 4) == ".WAV");
  if (is_wav) {
    if (!SDL_LoadWAV(path.c_str(), &src, &wav_buf, &wav_len)) {
      return false;
    }
  } else {
    int channels = 0;
    int rate = 0;
    short* pcm = nullptr;
    const int frames =
        stb_vorbis_decode_filename(path.c_str(), &channels, &rate, &pcm);
    if (frames <= 0 || pcm == nullptr || channels <= 0) {
      if (pcm != nullptr) {
        free(pcm);
      }
      return false;
    }
    src.freq = rate;
    src.format = SDL_AUDIO_S16;
    src.channels = static_cast<Uint8>(channels);
    wav_len = static_cast<Uint32>(frames * channels * static_cast<int>(sizeof(short)));
    wav_buf = reinterpret_cast<Uint8*>(pcm);
  }

  SDL_AudioSpec dst{};
  dst.freq = k_sample_rate;
  dst.format = SDL_AUDIO_F32;
  dst.channels = 2;
  Uint8* dst_buf = nullptr;
  int dst_len = 0;
  const bool ok = SDL_ConvertAudioSamples(&src, wav_buf, static_cast<int>(wav_len),
                                          &dst, &dst_buf, &dst_len);
  if (is_wav) {
    SDL_free(wav_buf);
  } else {
    free(wav_buf);
  }
  if (!ok || dst_buf == nullptr || dst_len <= 0) {
    if (dst_buf != nullptr) {
      SDL_free(dst_buf);
    }
    return false;
  }
  const int floats = dst_len / static_cast<int>(sizeof(float));
  out.samples.assign(reinterpret_cast<float*>(dst_buf),
                     reinterpret_cast<float*>(dst_buf) + floats);
  out.channels = 2;
  SDL_free(dst_buf);
  return !out.samples.empty();
}

AudioClipId AudioSystem::internTone(const eastl::string& key, float hz,
                                    float seconds) {
  for (uint32_t i = 0; i < m_clips.size(); ++i) {
    if (m_clips[i].key == key) {
      return i + 1;
    }
  }
  Clip clip;
  clip.key = key;
  clip.channels = 2;
  const int frames =
      std::max(1, static_cast<int>(seconds * static_cast<float>(k_sample_rate)));
  clip.samples.resize(static_cast<size_t>(frames * 2));
  const float step = hz * 6.28318530718f / static_cast<float>(k_sample_rate);
  float phase = 0.0f;
  for (int i = 0; i < frames; ++i) {
    const float s = std::sin(phase) * 0.2f;
    clip.samples[static_cast<size_t>(i * 2)] = s;
    clip.samples[static_cast<size_t>(i * 2 + 1)] = s;
    phase += step;
  }
  m_clips.push_back(eastl::move(clip));
  return static_cast<AudioClipId>(m_clips.size());
}

AudioClipId AudioSystem::loadClip(const char* key) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  if (key == nullptr || key[0] == '\0') {
    return k_invalid_audio_clip;
  }
  eastl::string name(key);
  for (uint32_t i = 0; i < m_clips.size(); ++i) {
    if (m_clips[i].key == name) {
      return i + 1;
    }
  }
  for (const eastl::string& missing : m_missing_keys) {
    if (missing == name) {
      return k_invalid_audio_clip;
    }
  }
  const eastl::string path = resolveClipPath(key);
  Clip clip;
  clip.key = name;
  if (!path.empty() && decodeFile(path, clip)) {
    m_clips.push_back(eastl::move(clip));
    return static_cast<AudioClipId>(m_clips.size());
  }
  m_missing_keys.push_back(name);
  LOG_WARN("[Audio] missing clip '{}'; leaving source silent", key);
  return k_invalid_audio_clip;
}

AudioClipId AudioSystem::makeTone(const char* key, float hz, float seconds) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  return internTone(key ? key : "tone", hz, seconds);
}

const char* AudioSystem::clipKey(AudioClipId id) const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  if (id == 0 || id > m_clips.size()) {
    return "";
  }
  return m_clips[id - 1].key.c_str();
}

uint32_t AudioSystem::clipCount() const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  return static_cast<uint32_t>(m_clips.size());
}

AudioSystem::Voice* AudioSystem::findVoice(AudioSourceId id) {
  for (Voice& v : m_voices) {
    if (v.id == id) {
      return &v;
    }
  }
  return nullptr;
}

const AudioSystem::Voice* AudioSystem::findVoice(AudioSourceId id) const {
  for (const Voice& v : m_voices) {
    if (v.id == id) {
      return &v;
    }
  }
  return nullptr;
}

AudioSourceId AudioSystem::createSource(const AudioSourceDesc& desc) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  Voice voice;
  voice.id = m_next_source++;
  voice.name = desc.name ? desc.name : "";
  voice.bus = desc.bus;
  voice.spatial = desc.spatial;
  voice.position = desc.position;
  voice.volume_db = desc.volume_db;
  voice.pitch = desc.pitch > 0.0f ? desc.pitch : 1.0f;
  voice.unit_size = desc.unit_size > 0.0f ? desc.unit_size : 10.0f;
  voice.max_db = desc.max_db;
  voice.max_distance = desc.max_distance;
  voice.panning_strength = desc.panning_strength;
  voice.looping = desc.looping;
  voice.random_pitch = desc.random_pitch < 1.0f ? 1.0f : desc.random_pitch;
  voice.play_pitch = voice.pitch;
  m_voices.push_back(eastl::move(voice));
  return m_voices.back().id;
}

void AudioSystem::addSourceClip(AudioSourceId id, AudioClipId clip) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  Voice* voice = findVoice(id);
  if (voice == nullptr || clip == k_invalid_audio_clip) {
    return;
  }
  voice->clips.push_back(clip);
  if (voice->active_clip == k_invalid_audio_clip) {
    voice->active_clip = clip;
  }
}

void AudioSystem::destroySource(AudioSourceId id) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  for (size_t i = 0; i < m_voices.size(); ++i) {
    if (m_voices[i].id == id) {
      m_voices.erase(m_voices.begin() + static_cast<ptrdiff_t>(i));
      return;
    }
  }
}

void AudioSystem::clearSources() {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  m_voices.clear();
}

uint32_t AudioSystem::nextRand() {
  m_rng = m_rng * 1664525u + 1013904223u;
  return m_rng;
}

float AudioSystem::rand01() {
  return static_cast<float>((nextRand() >> 8) & 0x00FFFFFFu) / 16777216.0f;
}

void AudioSystem::chooseClip(Voice& voice) {
  if (voice.clips.empty()) {
    voice.active_clip = k_invalid_audio_clip;
    return;
  }
  const uint32_t n = static_cast<uint32_t>(voice.clips.size());
  const uint32_t pick = n <= 1 ? 0 : ((nextRand() >> 16) % n);
  voice.active_clip = voice.clips[pick];
  const float span = voice.random_pitch - 1.0f;
  voice.play_pitch = voice.pitch * (1.0f + (rand01() * 2.0f - 1.0f) * span);
  if (voice.play_pitch < 0.1f) {
    voice.play_pitch = 0.1f;
  }
  voice.cursor = 0.0f;
}

bool AudioSystem::clipHasAudioUnlocked(AudioClipId id) const {
  if (id == 0 || id > m_clips.size()) {
    return false;
  }
  return m_clips[id - 1].samples.size() >= 2;
}

void AudioSystem::play(AudioSourceId id, bool restart) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  Voice* voice = findVoice(id);
  if (voice == nullptr) {
    return;
  }
  if (voice->clips.empty()) {
    voice->playing = false;
    voice->active_clip = k_invalid_audio_clip;
    return;
  }
  if (restart || !voice->playing || !clipHasAudioUnlocked(voice->active_clip)) {
    chooseClip(*voice);
  }
  if (!clipHasAudioUnlocked(voice->active_clip)) {
    voice->playing = false;
    return;
  }
  voice->playing = true;
}

void AudioSystem::stop(AudioSourceId id) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  Voice* voice = findVoice(id);
  if (voice != nullptr) {
    voice->playing = false;
    voice->cursor = 0.0f;
  }
}

void AudioSystem::setSourcePosition(AudioSourceId id, const Vec3& position) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  Voice* voice = findVoice(id);
  if (voice != nullptr) {
    voice->position = position;
  }
}

void AudioSystem::setSourceVolumeDb(AudioSourceId id, float volume_db) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  Voice* voice = findVoice(id);
  if (voice != nullptr) {
    voice->volume_db = volume_db;
  }
}

void AudioSystem::setSourcePlaying(AudioSourceId id, bool playing) {
  if (playing) {
    play(id, false);
    return;
  }
  stop(id);
}

void AudioSystem::setSourceLooping(AudioSourceId id, bool looping) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  Voice* voice = findVoice(id);
  if (voice != nullptr) {
    voice->looping = looping;
  }
}

bool AudioSystem::isPlaying(AudioSourceId id) const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  const Voice* voice = findVoice(id);
  return voice != nullptr && voice->playing;
}

AudioBus AudioSystem::sourceBus(AudioSourceId id) const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  const Voice* voice = findVoice(id);
  return voice != nullptr ? voice->bus : AudioBus::SFX;
}

const char* AudioSystem::sourceName(AudioSourceId id) const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  const Voice* voice = findVoice(id);
  return voice != nullptr ? voice->name.c_str() : "";
}

uint32_t AudioSystem::sourceCount() const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  return static_cast<uint32_t>(m_voices.size());
}

uint32_t AudioSystem::sourceClipCount(AudioSourceId id) const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  const Voice* voice = findVoice(id);
  if (voice == nullptr) {
    return 0;
  }
  uint32_t n = 0;
  for (const AudioClipId clip : voice->clips) {
    if (clipHasAudioUnlocked(clip)) {
      ++n;
    }
  }
  return n;
}

uint32_t AudioSystem::playingCount() const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  uint32_t n = 0;
  for (const Voice& v : m_voices) {
    n += v.playing ? 1u : 0u;
  }
  return n;
}

AudioClipId AudioSystem::sourceActiveClip(AudioSourceId id) const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  const Voice* voice = findVoice(id);
  return voice != nullptr ? voice->active_clip : k_invalid_audio_clip;
}

AudioSourceId AudioSystem::findSource(const char* name) const {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  if (name == nullptr) {
    return k_invalid_audio_source;
  }
  for (const Voice& v : m_voices) {
    if (v.name == name) {
      return v.id;
    }
  }
  return k_invalid_audio_source;
}

void AudioSystem::setListener(const Vec3& position, const Vec3& forward,
                              const Vec3& up) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  m_listener_pos = position;
  const float fl = glm::length(forward);
  m_listener_fwd = fl > 1.0e-5f ? forward / fl : Vec3(0.0f, 1.0f, 0.0f);
  const float ul = glm::length(up);
  m_listener_up = ul > 1.0e-5f ? up / ul : Vec3(0.0f, 0.0f, 1.0f);
}

void AudioSystem::setRandomSeed(uint32_t seed) {
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  m_rng = seed == 0 ? 1u : seed;
}

void AudioSystem::mixFrames(float* interleaved_stereo, int frames) {
  if (interleaved_stereo == nullptr || frames <= 0) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_audio_mutex);
  std::memset(interleaved_stereo, 0, static_cast<size_t>(frames) * 2 * sizeof(float));
  if (!m_initialized) {
    m_last_peak = 0.0f;
    return;
  }
  const float master = m_shell[(int)AudioBus::Master] *
                       m_bus_default[(int)AudioBus::Master];
  float peak = 0.0f;
  Vec3 right = glm::cross(m_listener_fwd, m_listener_up);
  const float rl = glm::length(right);
  if (rl < 1.0e-5f) {
    right = Vec3(1.0f, 0.0f, 0.0f);
  } else {
    right /= rl;
  }

  for (Voice& voice : m_voices) {
    if (!voice.playing) {
      continue;
    }
    if (voice.active_clip == k_invalid_audio_clip ||
        voice.active_clip > m_clips.size()) {
      voice.playing = false;
      continue;
    }
    const Clip& clip = m_clips[voice.active_clip - 1];
    if (clip.samples.size() < 2) {
      voice.playing = false;
      continue;
    }
    const int clip_frames = static_cast<int>(clip.samples.size() / 2);
    float src_gain = dbToLin(voice.volume_db);
    float gain_l = src_gain;
    float gain_r = src_gain;
    if (voice.spatial) {
      const Vec3 delta = voice.position - m_listener_pos;
      const float dist = glm::length(delta);
      if (voice.max_distance > 0.0f && dist > voice.max_distance) {
        src_gain = 0.0f;
      } else {
        const float safe_dist = std::max(dist, 0.001f);
        float att_db =
            -20.0f * std::log10(safe_dist / std::max(voice.unit_size, 0.001f));
        att_db = std::min(att_db, voice.max_db);
        src_gain *= dbToLin(att_db);
      }
      float x = 0.0f;
      if (dist > 1.0e-4f) {
        x = clampf(glm::dot(delta / dist, right) * voice.panning_strength, -1.0f,
                   1.0f);
      }
      const float angle = (x + 1.0f) * 0.78539816339f;
      gain_l = src_gain * std::cos(angle);
      gain_r = src_gain * std::sin(angle);
    }
    const float bus_gain =
        master * m_shell[(int)voice.bus] * m_bus_default[(int)voice.bus];
    gain_l *= bus_gain;
    gain_r *= bus_gain;
    if (std::fabs(gain_l) < 1.0e-8f && std::fabs(gain_r) < 1.0e-8f) {
      continue;
    }
    const float step = voice.play_pitch > 0.0f ? voice.play_pitch : voice.pitch;
    for (int i = 0; i < frames; ++i) {
      if (!voice.playing) {
        break;
      }
      int i0 = static_cast<int>(voice.cursor);
      while (i0 >= clip_frames) {
        if (!voice.looping) {
          voice.playing = false;
          voice.cursor = 0.0f;
          break;
        }
        voice.cursor -= static_cast<float>(clip_frames);
        i0 = static_cast<int>(voice.cursor);
      }
      if (!voice.playing) {
        break;
      }
      const int i1 = i0 + 1 >= clip_frames ? (voice.looping ? 0 : i0) : i0 + 1;
      const float frac = voice.cursor - static_cast<float>(i0);
      const float l0 = clip.samples[static_cast<size_t>(i0 * 2)];
      const float r0 = clip.samples[static_cast<size_t>(i0 * 2 + 1)];
      const float l1 = clip.samples[static_cast<size_t>(i1 * 2)];
      const float r1 = clip.samples[static_cast<size_t>(i1 * 2 + 1)];
      const float l = l0 + (l1 - l0) * frac;
      const float r = r0 + (r1 - r0) * frac;
      const float ol = interleaved_stereo[i * 2] + l * gain_l;
      const float orr = interleaved_stereo[i * 2 + 1] + r * gain_r;
      interleaved_stereo[i * 2] = ol;
      interleaved_stereo[i * 2 + 1] = orr;
      peak = std::max(peak, std::max(std::fabs(ol), std::fabs(orr)));
      voice.cursor += step;
    }
  }
  m_last_peak = peak;
}

void AudioSystem::onDeviceStream(void* stream, int additional_amount) {
  if (stream == nullptr || additional_amount <= 0) {
    return;
  }
  const int frames = additional_amount / static_cast<int>(sizeof(float) * 2);
  if (frames <= 0) {
    return;
  }
  if (m_mix_scratch.size() < static_cast<size_t>(frames * 2)) {
    m_mix_scratch.resize(static_cast<size_t>(frames * 2));
  }
  mixFrames(m_mix_scratch.data(), frames);
  SDL_PutAudioStreamData(static_cast<SDL_AudioStream*>(stream),
                         m_mix_scratch.data(), additional_amount);
}

}  // namespace Blunder
