#pragma once

#include "runtime/core/base/core_export.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL_events.h>
#include <glm/vec3.hpp>

#include "runtime/platform/input/gameplay_input.h"
#include "runtime/project/input_replay.h"

namespace Blunder {

class BlunderEngine;
class SceneInstance;
class WindowSystem;

enum class ReplayCaptureSource : uint8_t {
  Auto = 0,
  Offscreen = 1,
  Window = 2,
};

struct ReplayFrameInput {
  GameplayInputKeys keys{};
  bool esc_down{false};
  float cursor_x{0.0f};
  float cursor_y{0.0f};
  float mouse_dx{0.0f};
  float mouse_dy{0.0f};
  uint32_t viewport_w{1280};
  uint32_t viewport_h{720};
};

struct ReplayCaptureManifestEntry {
  std::string id;
  std::string path;
  uint64_t frame_index{0};
  double elapsed_s{0.0};
  uint32_t width{0};
  uint32_t height{0};
  std::string source;
  std::vector<ReplayNormalizedRect> ignore_rects;
};

class BLUNDER_CORE_API InputReplayRuntime {
 public:
  InputReplayRuntime() = default;
  ~InputReplayRuntime();

  bool initialize(const std::filesystem::path& script_path,
                  const std::filesystem::path& out_dir,
                  const std::string& capture_source_name,
                  double fixed_dt_override, std::string& out_error);

  bool isActive() const { return m_active; }
  bool isFinished() const { return m_finished; }
  double fixedDt() const { return m_fixed_dt; }
  int resolutionWidth() const { return m_resolution_w; }
  int resolutionHeight() const { return m_resolution_h; }
  const std::filesystem::path& outDir() const { return m_out_dir; }
  const std::string& captureSourceLabel() const { return m_resolved_source_label; }

  /// Advance the replay timeline for the current frame, dispatch synthetic SDL
  /// events for Slint HUD/layers, and populate `out_input` to replace live OS
  /// polling inside `BlunderEngine::tickOneFrame`.
  void beginFrame(float delta_time, BlunderEngine* engine,
                  WindowSystem* window_system, bool is_headless,
                  ReplayFrameInput& out_input);

  /// Execute any due captures and telemetry samples after rendering/compositing.
  void endFrame(SceneInstance* scene, WindowSystem* window_system,
                bool is_headless);

  /// Flush `telemetry.ndjson` and write `manifest.json`.
  void finalize();

 private:
  bool writePngRgba(const std::filesystem::path& path, const uint8_t* rgba,
                    uint32_t width, uint32_t height);
  bool captureFrame(const ReplayAction& cap, WindowSystem* window_system,
                    bool is_headless, ReplayCaptureManifestEntry& out_entry);
  void emitTelemetry(SceneInstance* scene, const char* kind,
                     const std::string& event_id);
  void writeManifest();

  bool m_active{false};
  bool m_finished{false};
  bool m_finalized{false};
  bool m_first_capture_waited{false};
  double m_fixed_dt{1.0 / 60.0};
  int m_resolution_w{1280};
  int m_resolution_h{720};
  ReplayCaptureSource m_capture_source{ReplayCaptureSource::Auto};
  std::string m_resolved_source_label{"offscreen"};

  std::filesystem::path m_script_path;
  std::filesystem::path m_out_dir;
  std::filesystem::path m_frames_dir;
  std::ofstream m_telemetry_stream;

  InputReplayScript m_script{};
  InputReplayScheduler* m_scheduler{nullptr};
  InputReplayFrameStep m_current_step{};
  InputReplayFrameStep m_prev_step{};
  bool m_have_prev_step{false};
  ReplayFrameInput m_last_input{};

  std::vector<ReplayCaptureManifestEntry> m_captures;
  std::unordered_map<std::string, glm::vec3> m_prev_entity_pos;
  std::unordered_map<std::string, double> m_entity_total_dist;
};

ReplayCaptureSource parseReplayCaptureSource(const std::string& name);

}  // namespace Blunder
