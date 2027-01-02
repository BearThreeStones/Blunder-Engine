#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <filesystem>

#include "EASTL/string.h"
#include "EASTL/unordered_set.h"

#include "runtime/core/base/core_export.h"
#include "runtime/core/base/high_precision_timer.h"
#include "runtime/core/event/event.h"
#include "runtime/function/global/engine_host_mode.h"

namespace Blunder {

BLUNDER_CORE_API extern bool g_is_editor_mode;
BLUNDER_CORE_API extern eastl::unordered_set<eastl::string> g_editor_tick_component_types;

class FrameTimingService;
class InputPresentPhaseTrace;
class Layer;
class InputReplayRuntime;
class SlintSystem;

class BLUNDER_CORE_API BlunderEngine {
  // friend class BlunderEditor;

  static const float s_fps_alpha;

 public:
  void startEngine(const std::filesystem::path& project_root =
                       std::filesystem::path{},
                   EngineHostMode host_mode = EngineHostMode::Editor);
  void startEngine(const std::filesystem::path& project_root,
                   EngineHostMode host_mode, const eastl::string& play_scene,
                   bool headless = false, int window_width = 0,
                   int window_height = 0);
  void shutdownEngine();
  void setInputReplayRuntime(InputReplayRuntime* replay) {
    m_input_replay = replay;
  }
  InputReplayRuntime* inputReplayRuntime() const { return m_input_replay; }

  /// Windowed Editor uses Editor Session restore for the Live scene unless
  /// `--scene` (`play_scene`) is set. Headless / CLI / MCP skip restore.
  /// `use_startup_scene_when_empty` is false for CLI/MCP with no `--scene`.
  /// Player passes CLI `--scene`.
  void initialize(const eastl::string& play_scene = {},
                  bool use_startup_scene_when_empty = true);
  void clear();

  bool isQuit() const { return m_is_quit; }
  void run();
  bool tickOneFrame(float delta_time);
  /// Player only: drain pending GpuMeshes and run uncounted warmup ticks so the
  /// first presented frames are not a large-scene stream/pack hitch. Idempotent.
  void preparePlayerFirstFrames();

  /// SDL_AppEvent / legacy run-loop event delivery (does not pump SDL).
  void processSdlEvent(const SDL_Event& event);

  float calculateDeltaTime();

  void onWin32ModalResizeBegin();
  void onWin32ModalResizeEnd();

  void finalizePendingWindowResize();

  int getFPS() const { return m_fps; }

  // Event handling
  static void onEvent(Event& e);

  // Layer management
  void pushLayer(Layer* layer);
  void pushOverlay(Layer* overlay);

 protected:
  // void logicalTick(float delta_time);
  bool rendererTick(float delta_time);

  void calculateFPS(float delta_time);

 private:
  void tickContentBrowserAndDeferredMaterials(bool tick_content_browser,
                                              SlintSystem* slint_system);
  void tickGameplayInputAndShell(float delta_time, SlintSystem* slint_system);
  void tickSceneAndEditorPreviews(float delta_time,
                                  InputPresentPhaseTrace& phases);
  void tickPhysicsStep(float delta_time, InputPresentPhaseTrace& phases);
  void tickBehavioursAndAnimations(float delta_time,
                                   InputPresentPhaseTrace& phases);
  void tickWorldFollowLookAndAudio(float delta_time,
                                   InputPresentPhaseTrace& phases);
  void syncSceneToRenderAndRecordTrace(float delta_time,
                                       FrameTimingService* timing,
                                       InputPresentPhaseTrace& phases);
  void tickRendererAndPresent(float delta_time, bool defer_heavy,
                              SlintSystem* slint_system,
                              InputPresentPhaseTrace& phases);
  void updateWindowTitle(float delta_time, SlintSystem* slint_system);
  bool evaluateReplayAndExitConditions();

 protected:
  bool m_is_quit{false};

  HighPrecisionTimer m_frame_timer{};

  float m_average_duration{0.f};
  int m_frame_count{0};
  int m_fps{0};

  bool m_pending_finalize_window_resize{false};
  bool m_skip_renderer_after_defer{false};
  bool m_content_browser_refresh_pending{false};
  bool m_player_first_frames_ready{false};
  bool m_count_player_smoke{true};
  int m_player_smoke_frames{0};
  InputReplayRuntime* m_input_replay{nullptr};
};

}  // namespace Blunder
