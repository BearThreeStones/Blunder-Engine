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
  bool auto_save{true};
  bool dof_enabled{true};
  eastl::string window_mode{"WINDOWED"};
  int resolution_x{1920};
  int resolution_y{1080};
  float master_volume{1.0f};
  float music_volume{1.0f};
  float ambience_volume{1.0f};
  float sfx_volume{1.0f};
  float ui_volume{1.0f};
};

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
  bool gameplayPaused() const {
    return m_screen != GameShellScreen::gameplay;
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
  void resetSettingsToDefaults();
  void resume();
  void saveGame();
  void loadGame();
  void quitToMenu();
  void saveAndQuit();
  void quitGame();
  void showSubtitle(const char* text, float duration_s);
  void triggerEnding();
  bool endingActive() const { return m_ending; }
  float endingBlend() const { return m_ending_blend; }
  void advanceEnding(float delta_time);
  /// Re-apply DoF etc. after follow camera is created/replaced.
  void applyCameraSettings() const;

  static eastl::string saveDirectory();
  static eastl::string savePath();
  static eastl::string settingsPath();
  static eastl::string pendingContinuePath();
  static eastl::string pendingManualSavePath();
  static eastl::string pendingSettingsReloadPath();
  static bool saveExists();
  /// Tests only. Empty restores `%LOCALAPPDATA%/Blunder/DogWalk`.
  static void setSaveDirectoryOverride(const char* path);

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
  float m_cursor_anim_time{0.0f};
  bool m_ending{false};
  float m_ending_blend{0.0f};
};

}  // namespace Blunder
