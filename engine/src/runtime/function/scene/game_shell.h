#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include "EASTL/string.h"
#include "runtime/project/project_file.h"

namespace Blunder {

/// Player-only Slint game shell. Editor fly is a different host.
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
  /// Remembered. The shell does not change the picture for these.
  eastl::string shadow_quality{"DEFAULT"};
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
  SaveGame = 12,
  LoadGame = 13,
};

/// Bitmask of host->script shell action requests delivered over C-ABI.
enum class GameShellRequest : uint32_t {
  None = 0u,
  ContinueLoad = 1u << 0,
  ManualSave = 1u << 1,
  SettingsReload = 1u << 2,
};

using GameFlowHook = void (*)(float delta_time);

class BLUNDER_CORE_API GameShell final {
 public:
  static GameShell& instance();

  void reset();
  /// Player host only. Editor Play and a direct launch both hold the cover.
  /// `--play-ipc` does not skip it.
  void onPlayerBoot();
  void tick(float delta_time, bool player_host, bool esc_pressed,
            float move_x, float move_y, float cursor_x, float cursor_y,
            uint32_t window_w, uint32_t window_h);

  GameShellScreen screen() const { return m_screen; }
  bool startVisible() const {
    return m_screen == GameShellScreen::start && !m_cover;
  }
  bool pauseVisible() const { return m_screen == GameShellScreen::pause; }
  bool settingsVisible() const { return m_screen == GameShellScreen::settings; }
  bool settingsFromPause() const {
    return m_screen == GameShellScreen::settings &&
           m_settings_return == GameShellScreen::pause;
  }
  /// Logos, credits, and an explicit hold freeze the simulation. The editor
  /// fly camera is a different host and is never locked from here.
  bool gameplayPaused() const {
    return m_screen != GameShellScreen::gameplay || m_hold;
  }
  /// Live 3D backdrop animations (title menu, title-opened settings) advance
  /// even while gameplay scripts stay paused. Pause menu, pause-opened
  /// settings, and full-screen video playback freeze 3D animations.
  bool visualAnimationsActive() const {
    return m_screen != GameShellScreen::pause && !settingsFromPause() &&
           !m_video_active;
  }
  bool continueEnabled() const { return m_continue_enabled; }
  /// Game C# sets this. A hooked shell does not replace it from the save file.
  void setContinueEnabled(bool enabled) { m_continue_enabled = enabled; }
  bool canSave() const { return m_can_save; }
  void setCanSave(bool can_save) { m_can_save = can_save; }
  int bubble() const { return m_bubble; }
  void setBubble(int bubble) { m_bubble = bubble; }
  bool wordmarkVisible() const { return m_wordmark_visible && !m_cover; }
  bool wordmarkRising() const { return m_wordmark_rising && wordmarkVisible(); }
  float wordmarkRise() const { return m_wordmark_rise; }
  void setWordmark(bool visible, bool rising);
  void setWordmarkVisible(bool visible) { m_wordmark_visible = visible; }
  void setWordmarkRising(bool rising);
  bool walked() const { return m_walked; }
  void setWalked(bool walked) { m_walked = walked; }
  bool coverVisible() const { return m_cover; }
  float coverAge() const { return m_cover_age; }
  bool returnFocusSettings() const { return m_focus_settings; }
  void setReturnFocusSettings(bool enabled) {
    if (enabled != m_focus_settings) {
      m_menu_focus_slot = -1;
    }
    m_focus_settings = enabled;
  }
  int menuFocusSlot() const { return m_menu_focus_slot; }
  void moveMenuFocus(int delta);
  bool activateFocusedMenuItem();
  bool supportNoted() const { return m_support_noted; }
  const eastl::string& supportUrl() const { return m_support_url; }
  void noteSupport();
  /// No flow hook: the pause button still writes the save.
  void pauseQuitAction();
  void resetSettingsPage(int tab);
  const GameShellSettings& settings() const { return m_settings; }
  GameShellSettings& settings() { return m_settings; }
  const ProjectUiTheme& uiTheme() const { return m_ui_theme; }
  const ProjectInputSettings& inputSettings() const { return m_input_settings; }
  float coverSeconds() const;
  float creditSlideSeconds() const;
  const eastl::string& hudSlintPath() const { return m_ui_theme.hud_slint_path; }
  const eastl::string& saveSubdir() const { return m_save_subdir; }
  void reloadProjectConfig();

  const eastl::string& subtitle() const { return m_subtitle; }
  float subtitleAge() const { return m_subtitle_age; }
  bool subtitleVisible() const {
    return !m_subtitle.empty() && m_subtitle_age < m_subtitle_duration;
  }

  float cursorX() const { return m_cursor_x; }
  float cursorY() const { return m_cursor_y; }
  int cursorFrame() const { return m_cursor_frame; }
  int cursorSequenceFrame() const { return m_cursor_seq_frame; }
  float cursorAngleRad() const { return m_cursor_angle_rad; }

  struct WorldPrompt {
    bool visible{false};
    eastl::string texture_path;
    float world_x{0.0f};
    float world_y{0.0f};
    float world_z{0.0f};
    float size_px{96.0f};
  };
  static constexpr int kMaxWorldPrompts = 4;
  void setWorldPrompt(int slot, bool visible, const char* texture_path,
                      float wx, float wy, float wz, float size_px);
  void clearWorldPrompts();
  const WorldPrompt& worldPrompt(int slot) const {
    return m_world_prompts[(slot >= 0 && slot < kMaxWorldPrompts) ? slot : 0];
  }

  void newGame();
  void continueGame();
  void openSettings();
  void closeSettings();
  void commitSettings();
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
  void clearEnding();
  bool endingActive() const { return m_ending; }
  float endingBlend() const { return m_ending_blend; }
  void advanceEnding(float delta_time);
  /// Re-apply DoF etc. after follow camera is created/replaced.
  void applyCameraSettings() const;

  static eastl::string resolveSaveDirectory(const eastl::string& base_dir,
                                            const eastl::string& save_subdir,
                                            const eastl::string& project_name);
  static eastl::string saveDirectory();
  static eastl::string savePath();
  static eastl::string settingsPath();
  static bool saveExists();
  /// Tests only. Empty restores the project save directory under `%LOCALAPPDATA%/Blunder`.
  static void setSaveDirectoryOverride(const char* path);

  void requestShellAction(uint32_t mask);
  void requestShellAction(GameShellRequest req) {
    requestShellAction(static_cast<uint32_t>(req));
  }
  void clearShellAction(uint32_t mask);
  void clearShellAction(GameShellRequest req) {
    clearShellAction(static_cast<uint32_t>(req));
  }
  uint32_t pendingShellRequests() const { return m_pending_requests; }
  bool hasPendingShellRequest(GameShellRequest req) const {
    return (m_pending_requests & static_cast<uint32_t>(req)) != 0u;
  }
  void ackShellRequest(uint32_t mask, bool succeeded);
  uint32_t lastAckMask() const { return m_last_ack_mask; }
  bool lastAckSucceeded() const { return m_last_ack_succeeded; }

  void setFlowHook(GameFlowHook hook) { m_flow_hook = hook; }
  bool flowOwned() const { return m_flow_hook != nullptr; }
  void noteCommand(GameShellCommand command) {
    m_command = static_cast<int>(command);
  }
  int takeCommand();
  void setScreen(GameShellScreen screen) {
    if (screen != m_screen) {
      if (screen == GameShellScreen::settings) {
        m_settings_return = m_screen;
      }
      m_menu_focus_slot = -1;
    }
    m_screen = screen;
  }
  void setHold(bool hold) { m_hold = hold; }
  bool hold() const { return m_hold; }
  void setFade(float alpha);
  float fade() const { return m_fade; }
  void setBody(const char* text);
  const eastl::string& body() const { return m_body; }
  bool bodyVisible() const { return !m_body.empty(); }
  void setQuitLabel(const char* text);
  const eastl::string& quitLabel() const { return m_quit_label; }

  void playVideo(const char* virtual_path, bool loop);
  void stopVideo();
  bool videoActive() const { return m_video_active; }
  const eastl::string& videoPath() const { return m_video_path; }
  bool videoLoop() const { return m_video_loop; }
  uint32_t videoGeneration() const { return m_video_generation; }

 private:
  void loadSettingsFile();
  void writeSettingsFile() const;
  void applyWindowSettings();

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
  int m_cursor_seq_frame{0};
  float m_cursor_angle_rad{0.0f};
  float m_cursor_anim_time{0.0f};
  WorldPrompt m_world_prompts[kMaxWorldPrompts]{};
  bool m_ending{false};
  float m_ending_blend{0.0f};
  bool m_hold{false};
  float m_fade{0.0f};
  eastl::string m_body;
  eastl::string m_quit_label{"Quit"};
  int m_command{0};
  uint32_t m_pending_requests{0u};
  uint32_t m_last_ack_mask{0u};
  bool m_last_ack_succeeded{false};
  GameFlowHook m_flow_hook{nullptr};
  bool m_can_save{false};
  int m_bubble{0};
  bool m_wordmark_visible{false};
  bool m_wordmark_rising{false};
  float m_wordmark_rise{0.0f};
  bool m_walked{false};
  bool m_cover{true};
  float m_cover_age{0.0f};
  bool m_focus_settings{false};
  int m_menu_focus_slot{-1};
  bool m_support_noted{false};
  eastl::string m_support_url;
  eastl::string m_project_name;
  eastl::string m_save_subdir;
  ProjectUiTheme m_ui_theme{};
  ProjectInputSettings m_input_settings{};
  bool m_video_active{false};
  bool m_video_loop{false};
  eastl::string m_video_path;
  uint32_t m_video_generation{0};
};

}  // namespace Blunder
