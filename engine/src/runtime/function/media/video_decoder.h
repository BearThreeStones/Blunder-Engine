#pragma once

#include <cstdint>
#include <filesystem>

#include "EASTL/vector.h"

namespace Blunder {

/// Generic local video file frame decoder (Windows Media Foundation on Win32,
/// clean no-op stub on non-Windows hosts). Outputs tightly packed RGBA8 frames.
class VideoDecoder final {
 public:
  VideoDecoder() = default;
  ~VideoDecoder();

  VideoDecoder(const VideoDecoder&) = delete;
  VideoDecoder& operator=(const VideoDecoder&) = delete;

  bool open(const std::filesystem::path& file_path, bool loop = false);
  void close();

  bool isOpen() const { return m_open; }
  uint32_t width() const { return m_width; }
  uint32_t height() const { return m_height; }
  double frameDurationSeconds() const { return m_frame_duration_s; }
  bool ended() const { return m_ended; }

  /// Advances playback by delta_seconds; returns true when out_rgba was updated
  /// with a new frame.
  bool advance(float delta_seconds, eastl::vector<uint8_t>& out_rgba);

 private:
  bool readNextFrame(eastl::vector<uint8_t>& out_rgba);

  void* m_reader{nullptr};
  bool m_open{false};
  bool m_loop{false};
  bool m_ended{false};
  bool m_mf_started{false};
  bool m_com_started{false};
  uint32_t m_width{0};
  uint32_t m_height{0};
  uint32_t m_stride{0};
  double m_frame_duration_s{1.0 / 30.0};
  double m_accumulator_s{0.0};
  bool m_has_first_frame{false};
  eastl::vector<uint8_t> m_scratch_rgba;
};

}  // namespace Blunder
