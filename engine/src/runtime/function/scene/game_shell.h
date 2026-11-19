#pragma once

#include <cstdint>

#include "EASTL/string.h"

namespace Blunder {

/// Player-only Slint game shell. Editor Play does not host this, so fly stays.
enum class GameShellScreen {
  start,
  gameplay,
  pause,
  settings,
};

struct GameShellSettings {
  eastl::string window_mode{"WINDOWED"};
  int resolution_x{1920};
  int resolution_y{1080};
  float master_volume{1.0f};
  float music_volume{1.0f};
  float ambience_volume{1.0f};
  float sfx_volume{1.0f};
  float ui_volume{1.0f};
  /// Remembered. The shell does not change the picture for these.
  int auto_save{1};
  eastl::string shadow_quality{"DEFAULT"};
  int dof{1};
  int ss_aa{1};
  int bass_cut{0};
  float bass_freq{70.0f};
  int audio_mono{0};
  float mouse_sensitivity{1.0f};
};

enum class GameShellCommand : int {
  None = 0,
  NewGame = 1,
  Continue = 2,
  OpenSettings = 3,
  Quit = 4,
  Resume = 5,
  SaveAndQuit = 6,
  QuitToMenu = 7,
  ApplySettings = 8,
  CloseSettings = 9,
  Credits = 10,
  Escape = 11,
};

using GameFlowHook = void (*)(float delta_time);

class GameShell final {
 public:
  static GameShell& instance();

  void reset();
  /// Player host only. First show is the start overlay; gameplay is paused
  /// unless RuntimeGlobalContext::skipGameShell() (editor Play / --play-ipc).
  void onPlayerBoot();
  void tick(float delta_time, bool player_host, bool esc_pressed,
            float move_x, float move_y, float cursor_x, float cursor_y,
            uint32_t window_w, uint32_t window_h);

  GameShellScreen screen() const { return m_screen; }
  bool startVisible() const { return m_screen == GameShellScreen::start; }
  bool pauseVisible() const { return m_screen == GameShellScreen::pause; }
  bool settingsVisible() const { return m_screen == GameShellScreen::settings; }
  /// Logos, credits, and an explicit hold freeze the simulation. The editor
  /// fly camera is a different host and is never locked from here.
  bool gameplayPaused() const {
    return m_screen != GameShellScreen::gameplay || m_hold;
  }
  bool continueEnabled() const { return m_continue_enabled; }
  const GameShellSettings& settings() const { return m_settings; }
  GameShellSettings& settings() { return m_settings; }

  const eastl::string& subtitle() const { return m_subtitle; }
  float subtitleAge() const { return m_subtitle_age; }
  bool subtitleVisible() const {
    return !m_subtitle.empty() && m_subtitle_age < m_subtitle_duration;
  }

  float cursorX() const { return m_cursor_x; }
  float cursorY() const { return m_cursor_y; }
  int cursorFrame() const { return m_cursor_frame; }

  void newGame();
  void continueGame();
  void openSettings();
  void closeSettings();
  void applySettings();
  void resume();
  void saveGame();
  void loadGame();
  void quitToMenu();
  void quitGame();
  void showSubtitle(const char* text, float duration_s);
  void triggerEnding();
  void clearEnding();
  bool endingActive() const { return m_ending; }
  float endingBlend() const { return m_ending_blend; }
  void advanceEnding(float delta_time);

  static eastl::string saveDirectory();
  static eastl::string savePath();
  static eastl::string settingsPath();
  static eastl::string pendingContinuePath();
  static bool saveExists();
  /// Tests only. Empty restores `%LOCALAPPDATA%/Blunder/DogWalk`.
  static void setSaveDirectoryOverride(const char* path);

  void setFlowHook(GameFlowHook hook) { m_flow_hook = hook; }
  bool flowOwned() const { return m_flow_hook != nullptr; }
  void noteCommand(GameShellCommand command) {
    m_command = static_cast<int>(command);
  }
  int takeCommand();
  void setScreen(GameShellScreen screen) { m_screen = screen; }
  void setHold(bool hold) { m_hold = hold; }
  bool hold() const { return m_hold; }
  void setFade(float alpha);
  float fade() const { return m_fade; }
  void setBody(const char* text);
  const eastl::string& body() const { return m_body; }
  bool bodyVisible() const { return !m_body.empty(); }
  void setQuitLabel(const char* text);
  const eastl::string& quitLabel() const { return m_quit_label; }

 private:
  void loadSettingsFile();
  void writeSettingsFile() const;
  void applyWindowSettings();
  void writePendingContinue() const;

  GameShellScreen m_screen{GameShellScreen::start};
  GameShellScreen m_settings_return{GameShellScreen::start};
  GameShellSettings m_settings{};
  bool m_continue_enabled{false};
  bool m_booted{false};
  eastl::string m_subtitle;
  float m_subtitle_age{0.0f};
  float m_subtitle_duration{2.5f};
  float m_cursor_x{0.0f};
  float m_cursor_y{0.0f};
  int m_cursor_frame{0};
  bool m_ending{false};
  float m_ending_blend{0.0f};
  bool m_hold{false};
  float m_fade{0.0f};
  eastl::string m_body;
  eastl::string m_quit_label{"Quit"};
  int m_command{0};
  GameFlowHook m_flow_hook{nullptr};
};

}  // namespace Blunder
