#include "runtime/function/scene/game_shell.h"

#include "runtime/function/ui/layout/player_shell_chrome.h"
#include "runtime/platform/input/gameplay_input.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <glm/glm.hpp>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_video.h>

#include "EASTL/string.h"
#include "EASTL/unordered_map.h"
#include "EASTL/vector.h"

#include "runtime/core/log/log_system.h"
#include "runtime/function/audio/audio_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/localization.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/platform/window/window_system.h"

namespace Blunder {
namespace {

eastl::string g_save_directory_override;

eastl::string joinPath(const eastl::string& a, const eastl::string& b) {
  if (a.empty()) {
    return b;
  }
  if (a.back() == '/' || a.back() == '\\') {
    return a + b;
  }
  return a + "/" + b;
}

eastl::string localAppData() {
#ifdef _WIN32
  char path[MAX_PATH]{};
  if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0,
                                 path))) {
    return eastl::string(path);
  }
#endif
  if (const char* env = std::getenv("LOCALAPPDATA")) {
    return eastl::string(env);
  }
  // Match .NET SpecialFolder.LocalApplicationData on Linux/macOS (XDG).
  if (const char* env = std::getenv("XDG_DATA_HOME")) {
    return eastl::string(env);
  }
  if (const char* env = std::getenv("HOME")) {
    return joinPath(eastl::string(env), ".local/share");
  }
  return ".";
}

void ensureDir(const eastl::string& path) {
  std::error_code ec;
  std::filesystem::create_directories(path.c_str(), ec);
}

eastl::string readFile(const eastl::string& path) {
  std::ifstream in(path.c_str(), std::ios::binary);
  if (!in) {
    return {};
  }
  std::ostringstream body;
  body << in.rdbuf();
  const std::string text = body.str();
  return eastl::string(text.c_str(), text.c_str() + text.size());
}

void writeFile(const eastl::string& path, const eastl::string& body) {
  std::ofstream out(path.c_str(), std::ios::binary | std::ios::trunc);
  if (!out) {
    return;
  }
  out.write(body.c_str(), static_cast<std::streamsize>(body.size()));
}

eastl::string sanitizeSaveFolderName(const eastl::string& raw) {
  eastl::string out;
  out.reserve(raw.size());
  for (char c : raw) {
    const unsigned char uc = static_cast<unsigned char>(c);
    if (uc < 0x20u || c == '/' || c == '\\' || c == ':' || c == '*' ||
        c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
      out.push_back('_');
    } else {
      out.push_back(c);
    }
  }
  while (!out.empty() && (out.back() == ' ' || out.back() == '.')) {
    out.pop_back();
  }
  size_t start = 0;
  while (start < out.size() && out[start] == ' ') {
    ++start;
  }
  if (start > 0) {
    out = out.substr(start);
  }
  if (out.empty() || out == "." || out == "..") {
    return {};
  }
  return out;
}

bool fileExistsAt(const eastl::string& path) {
  std::error_code ec;
  return std::filesystem::is_regular_file(path.c_str(), ec);
}

bool migrateLegacySaveFiles(const eastl::string& legacy_dir,
                            const eastl::string& primary_dir) {
  std::error_code ec;
  std::filesystem::create_directories(primary_dir.c_str(), ec);
  if (ec) {
    return false;
  }
  const char* kFiles[] = {"savegame_0.save", "settings.cfg"};
  for (const char* name : kFiles) {
    const eastl::string src = joinPath(legacy_dir, name);
    if (!fileExistsAt(src)) {
      continue;
    }
    const eastl::string dst = joinPath(primary_dir, name);
    std::filesystem::copy_file(
        src.c_str(), dst.c_str(),
        std::filesystem::copy_options::skip_existing, ec);
    if (ec) {
      return false;
    }
  }
  return true;
}

}  // namespace

GameShell& GameShell::instance() {
  static GameShell shell;
  return shell;
}

void GameShell::reset() {
  *this = GameShell{};
}

void GameShell::setSaveDirectoryOverride(const char* path) {
  g_save_directory_override = path ? path : "";
}

eastl::string GameShell::resolveSaveDirectory(const eastl::string& base_dir,
                                              const eastl::string& save_subdir,
                                              const eastl::string& project_name) {
  const eastl::string safe_subdir = sanitizeSaveFolderName(save_subdir);
  const eastl::string safe_project = sanitizeSaveFolderName(project_name);
  if (!safe_subdir.empty()) {
    const eastl::string primary = joinPath(base_dir, safe_subdir);
    if (!safe_project.empty() && safe_project != safe_subdir) {
      const eastl::string legacy = joinPath(base_dir, safe_project);
      const bool primary_has =
          fileExistsAt(joinPath(primary, "savegame_0.save")) ||
          fileExistsAt(joinPath(primary, "settings.cfg"));
      const bool legacy_has =
          fileExistsAt(joinPath(legacy, "savegame_0.save")) ||
          fileExistsAt(joinPath(legacy, "settings.cfg"));
      if (!primary_has && legacy_has &&
          !migrateLegacySaveFiles(legacy, primary)) {
        return legacy;
      }
    }
    return primary;
  }
  if (!safe_project.empty()) {
    return joinPath(base_dir, safe_project);
  }
  return joinPath(base_dir, "Default");
}

eastl::string GameShell::saveDirectory() {
  if (!g_save_directory_override.empty()) {
    return g_save_directory_override;
  }
  GameShell& shell = instance();
  eastl::string subdir = shell.m_save_subdir;
  eastl::string proj_name = shell.m_project_name;
  if (subdir.empty() && proj_name.empty() &&
      g_runtime_global_context.m_file_system) {
    const std::filesystem::path root =
        g_runtime_global_context.m_file_system->getProjectRoot();
    if (!root.empty()) {
      ProjectInfo info{};
      if (readProjectFile(root, info)) {
        subdir = info.save_subdir;
        proj_name = info.name;
      } else {
        proj_name = root.filename().string().c_str();
      }
    }
  }
  return resolveSaveDirectory(joinPath(localAppData(), "Blunder"), subdir,
                              proj_name);
}

eastl::string GameShell::savePath() {
  return joinPath(saveDirectory(), "savegame_0.save");
}

eastl::string GameShell::settingsPath() {
  return joinPath(saveDirectory(), "settings.cfg");
}

bool GameShell::saveExists() {
  std::ifstream in(savePath().c_str());
  return static_cast<bool>(in);
}

void GameShell::requestShellAction(uint32_t mask) {
  m_pending_requests |= mask;
}

void GameShell::clearShellAction(uint32_t mask) {
  m_pending_requests &= ~mask;
}

void GameShell::ackShellRequest(uint32_t mask, bool succeeded) {
  const uint32_t manual_save =
      static_cast<uint32_t>(GameShellRequest::ManualSave);
  const bool manual_save_was_pending =
      (m_pending_requests & manual_save) != 0u;
  m_pending_requests &= ~mask;
  m_last_ack_mask = mask;
  m_last_ack_succeeded = succeeded;
  if (manual_save_was_pending && (mask & manual_save) != 0u && succeeded) {
    m_continue_enabled = true;
  }
}

void GameShell::onPlayerBoot() {
  if (m_booted) {
    return;
  }
  m_booted = true;
  reloadProjectConfig();
  ensureDir(saveDirectory());
  const bool had_settings_file = !readFile(settingsPath()).empty();
  loadSettingsFile();
  if (WindowSystem* windows = g_runtime_global_context.m_window_system.get()) {
    if (!had_settings_file || windows->hasLockedClientSize()) {
      const eastl::array<int, 2> drawable = windows->getDrawableSize();
      if (drawable[0] > 0 && drawable[1] > 0) {
        m_settings.resolution_x = drawable[0];
        m_settings.resolution_y = drawable[1];
      }
    }
  }
  applyWindowSettings();
  applyCameraSettings();
  {
    AudioBusVolumes volumes;
    volumes.master = m_settings.master_volume;
    volumes.music = m_settings.music_volume;
    volumes.ambience = m_settings.ambience_volume;
    volumes.sfx = m_settings.sfx_volume;
    volumes.ui = m_settings.ui_volume;
    AudioSystem::instance().applyBusVolumes(volumes);
  }
  m_continue_enabled = saveExists();
  // Editor Play (--play-ipc) and a direct launch both hold the cover.
  // skipGameShell does not jump into the walk.
  (void)g_runtime_global_context.skipGameShell();
  const bool show_cover = coverSeconds() > 0.0f;
  m_cover = show_cover;
  m_cover_age = 0.0f;
  m_screen = GameShellScreen::start;
  m_fade = show_cover ? 1.0f : 0.0f;
  m_hold = show_cover;
  m_wordmark_visible = !show_cover;
  m_wordmark_rising = false;
  g_runtime_global_context.setPlayPaused(true);
  if (g_runtime_global_context.m_window_system) {
    SDL_ShowCursor();
  }
}

float GameShell::coverSeconds() const {
  return m_ui_theme.cover_seconds >= 0.0f ? m_ui_theme.cover_seconds
                                          : kShellCoverSeconds;
}

float GameShell::creditSlideSeconds() const {
  return m_ui_theme.credit_slide_seconds >= 0.0f
             ? m_ui_theme.credit_slide_seconds
             : kShellCreditSlideSeconds;
}

void GameShell::reloadProjectConfig() {
  m_project_name.clear();
  m_save_subdir.clear();
  m_ui_theme = ProjectUiTheme{};
  m_input_settings = ProjectInputSettings{};
  Localization::instance().reset();
  if (g_runtime_global_context.m_file_system) {
    const std::filesystem::path root =
        g_runtime_global_context.m_file_system->getProjectRoot();
    ProjectInfo info{};
    if (!root.empty() && readProjectFile(root, info)) {
      m_project_name = eastl::move(info.name);
      m_save_subdir = eastl::move(info.save_subdir);
      m_ui_theme = eastl::move(info.ui_theme);
      m_input_settings = eastl::move(info.input_settings);
      if (!m_project_name.empty()) {
        Localization::instance().setEntry("en", "ui.title",
                                          m_project_name.c_str());
      }
    }
    if (!root.empty()) {
      const std::filesystem::path loc_path =
          root / "Resources" / "Localization" / "en.txt";
      std::error_code ec;
      if (std::filesystem::is_regular_file(loc_path, ec)) {
        Localization::instance().loadTableFile("en", loc_path.string().c_str());
      }
    }
  }
}

void GameShell::tick(float delta_time, bool player_host, bool esc_pressed,
                     float move_x, float move_y, float cursor_x, float cursor_y,
                     uint32_t window_w, uint32_t window_h) {
  if (!player_host) {
    return;
  }
  onPlayerBoot();
  if (!flowOwned()) {
    m_continue_enabled = saveExists();
  }
  m_cursor_anim_time += delta_time;
  const bool in_gameplay = m_screen == GameShellScreen::gameplay && !m_cover;
  const bool stick_cursor =
      in_gameplay && m_input_settings.cursor_mode == "virtual_stick" &&
      gameplayInputState().locomotionActive();
  float mag_x = move_x;
  float mag_y = move_y;
  if (stick_cursor) {
    const float shortest =
        static_cast<float>(window_w < window_h ? window_w : window_h);
    const float ax = gameplayInputState().aimX();
    const float ay = gameplayInputState().aimY();
    m_cursor_x = static_cast<float>(window_w) * 0.5f + ax * shortest * 0.5f;
    m_cursor_y = static_cast<float>(window_h) * 0.5f + ay * shortest * 0.5f;
    mag_x = gameplayInputState().locomotionX();
    mag_y = gameplayInputState().locomotionY();
  } else {
    // Always keep cursor coordinates aligned 1:1 with the real OS cursor.
    m_cursor_x = cursor_x;
    m_cursor_y = cursor_y;
    if (in_gameplay && gameplayInputState().locomotionActive()) {
      mag_x = gameplayInputState().locomotionX();
      mag_y = gameplayInputState().locomotionY();
    }
  }
  const float mag = glm::clamp(std::sqrt(mag_x * mag_x + mag_y * mag_y),
                               0.0f, 1.0f);
  if ((m_walked || gameplayInputState().locomotionActive()) && in_gameplay) {
    m_cursor_frame = mag < 0.15f ? 1 : (mag < 0.45f ? 2 : 3);
  } else {
    m_cursor_frame = 0;
  }
  if (in_gameplay) {
    float dir_x = mag_x;
    float dir_y = mag_y;
    if (stick_cursor) {
      dir_x = gameplayInputState().aimX();
      dir_y = gameplayInputState().aimY();
    } else if (std::fabs(dir_x) + std::fabs(dir_y) < 0.01f &&
               window_w > 0 && window_h > 0) {
      dir_x = m_cursor_x - static_cast<float>(window_w) * 0.5f;
      dir_y = m_cursor_y - static_cast<float>(window_h) * 0.5f;
    }
    const float dir_len = std::sqrt(dir_x * dir_x + dir_y * dir_y);
    if (dir_len > 1e-3f) {
      m_cursor_angle_rad = std::atan2(dir_y, dir_x) + 1.5707963f;
    }
    const float seq_mag =
        mag > 0.01f
            ? mag
            : (window_w > 0 && window_h > 0
                   ? glm::clamp(dir_len /
                                    (static_cast<float>(
                                         window_w < window_h ? window_w : window_h) *
                                     0.5f),
                                0.0f, 1.0f)
                   : 0.0f);
    m_cursor_seq_frame =
        glm::clamp(static_cast<int>(std::ceil(seq_mag * 7.0f)), 0, 7);
  } else {
    m_cursor_seq_frame = 0;
    m_cursor_angle_rad = 0.0f;
  }
  if (m_wordmark_rising) {
    m_wordmark_rise = glm::clamp(m_wordmark_rise + delta_time, 0.0f, 1.0f);
  } else {
    m_wordmark_rise = 0.0f;
  }
  if (m_cover) {
    m_cover_age += delta_time;
    if (m_cover_age >= coverSeconds()) {
      m_cover = false;
      if (!flowOwned()) {
        m_fade = 0.0f;
        m_hold = false;
        m_screen = GameShellScreen::start;
        m_wordmark_visible = true;
        m_wordmark_rising = false;
      }
    }
  }
  if (!m_subtitle.empty()) {
    m_subtitle_age += delta_time;
    if (m_subtitle_age >= m_subtitle_duration) {
      m_subtitle.clear();
    }
  }
  const bool script_lap = m_flow_hook != nullptr;
  if (script_lap) {
    if (esc_pressed && m_command == static_cast<int>(GameShellCommand::None)) {
      noteCommand(GameShellCommand::Escape);
    }
    m_flow_hook(delta_time);
  } else if (esc_pressed && !m_cover) {
    if (m_screen == GameShellScreen::gameplay) {
      m_screen = GameShellScreen::pause;
      g_runtime_global_context.setPlayPaused(true);
    } else if (m_screen == GameShellScreen::pause) {
      resume();
    } else if (m_screen == GameShellScreen::settings) {
      closeSettings();
    }
  }
  if (m_cover) {
    m_screen = GameShellScreen::start;
    m_fade = 1.0f;
    m_hold = true;
    m_wordmark_visible = false;
  }
  if (g_runtime_global_context.m_window_system) {
    // Hide the OS arrow for the whole walk, including intro. Do not grab or
    // clip the cursor; relative mode freezes this window.
    if (m_screen == GameShellScreen::gameplay && !m_cover &&
        m_input_settings.cursor_mode != "system") {
      SDL_HideCursor();
    } else {
      SDL_ShowCursor();
    }
  }
  // Pause freezes behaviour tick. It does not lock the editor fly camera.
  g_runtime_global_context.setPlayPaused(gameplayPaused());
}

void GameShell::newGame() {
  // Drop a stale Continue request so managed Ready/Tick does not load a save.
  clearShellAction(GameShellRequest::ContinueLoad);
  m_ending = false;
  m_ending_blend = 0.0f;
  m_hold = false;
  m_fade = 0.0f;
  m_body.clear();
  clearWorldPrompts();
  m_cover = false;
  m_focus_settings = false;
  m_menu_focus_slot = -1;
  m_wordmark_visible = flowOwned();
  m_wordmark_rising = flowOwned();
  m_wordmark_rise = 0.0f;
  m_screen = GameShellScreen::gameplay;
  g_runtime_global_context.setPlayPaused(false);
}

void GameShell::continueGame() {
  if (!m_continue_enabled) {
    newGame();
    return;
  }
  requestShellAction(GameShellRequest::ContinueLoad);
  m_menu_focus_slot = -1;
  m_screen = GameShellScreen::gameplay;
  g_runtime_global_context.setPlayPaused(false);
}

void GameShell::openSettings() {
  m_settings_return = m_screen;
  m_menu_focus_slot = -1;
  m_screen = GameShellScreen::settings;
}

void GameShell::closeSettings() {
  m_screen = m_settings_return;
  m_focus_settings = m_screen == GameShellScreen::start;
  m_menu_focus_slot = -1;
}

void GameShell::commitSettings() {
  writeSettingsFile();
  ensureDir(saveDirectory());
  requestShellAction(GameShellRequest::SettingsReload);
  applyWindowSettings();
  applyCameraSettings();
  AudioBusVolumes volumes;
  volumes.master = m_settings.master_volume;
  volumes.music = m_settings.music_volume;
  volumes.ambience = m_settings.ambience_volume;
  volumes.sfx = m_settings.sfx_volume;
  volumes.ui = m_settings.ui_volume;
  AudioSystem::instance().applyBusVolumes(volumes);
}

void GameShell::applySettings() {
  commitSettings();
  showSubtitle(Localization::instance().tr("sub.settings_saved"), 1.8f);
  // Picture toggles and bass/mono stay stored. Game C# closes the page
  // when it owns the lap, so the return screen is the one it chose.
  if (!flowOwned()) {
    closeSettings();
  }
}

void GameShell::resetSettingsToDefaults() {
  m_settings = GameShellSettings{};
  writeSettingsFile();
  ensureDir(saveDirectory());
  requestShellAction(GameShellRequest::SettingsReload);
  applyWindowSettings();
  applyCameraSettings();
  AudioBusVolumes volumes;
  volumes.master = m_settings.master_volume;
  volumes.music = m_settings.music_volume;
  volumes.ambience = m_settings.ambience_volume;
  volumes.sfx = m_settings.sfx_volume;
  volumes.ui = m_settings.ui_volume;
  AudioSystem::instance().applyBusVolumes(volumes);
}

void GameShell::resume() {
  m_menu_focus_slot = -1;
  m_screen = GameShellScreen::gameplay;
  g_runtime_global_context.setPlayPaused(false);
}

void GameShell::saveGame() {
  // Do not overwrite with a thin gate-only file. Ask managed Persist (rich
  // serializer) to write via the C-ABI ManualSave request on the next Tick.
  ensureDir(saveDirectory());
  requestShellAction(GameShellRequest::ManualSave);
  m_continue_enabled = true;
  showSubtitle(Localization::instance().tr("sub.game_saved"), 2.0f);
}

void GameShell::loadGame() {
  // continueGame() starts a new game when no save exists. Load must not.
  if (!m_continue_enabled || !saveExists()) {
    return;
  }
  requestShellAction(GameShellRequest::ContinueLoad);
  m_screen = GameShellScreen::gameplay;
  g_runtime_global_context.setPlayPaused(false);
  showSubtitle(Localization::instance().tr("sub.game_loaded"), 2.0f);
}

void GameShell::quitToMenu() {
  m_ending = false;
  m_ending_blend = 0.0f;
  m_hold = false;
  m_fade = 0.0f;
  m_body.clear();
  clearWorldPrompts();
  m_cover = false;
  m_walked = false;
  m_wordmark_visible = true;
  m_wordmark_rising = false;
  m_focus_settings = false;
  m_menu_focus_slot = -1;
  m_screen = GameShellScreen::start;
  g_runtime_global_context.setPlayPaused(true);
}

void GameShell::clearEnding() {
  m_ending = false;
  m_ending_blend = 0.0f;
}

int GameShell::takeCommand() {
  const int command = m_command;
  m_command = static_cast<int>(GameShellCommand::None);
  return command;
}

void GameShell::setFade(float alpha) {
  m_fade = glm::clamp(alpha, 0.0f, 1.0f);
}

void GameShell::setBody(const char* text) {
  m_body = text ? text : "";
}

void GameShell::setQuitLabel(const char* text) {
  m_quit_label = (text != nullptr && text[0] != '\0') ? text : "Quit";
}

void GameShell::saveAndQuit() {
  saveGame();
  quitGame();
}

void GameShell::triggerEnding() {
  if (m_ending) {
    return;
  }
  m_ending = true;
  m_ending_blend = 0.0f;
  m_screen = GameShellScreen::gameplay;
  showSubtitle(Localization::instance().tr("sub.the_end"), 4.0f);
}

void GameShell::advanceEnding(float delta_time) {
  if (!m_ending) {
    return;
  }
  m_ending_blend = glm::clamp(m_ending_blend + delta_time / 2.5f, 0.0f, 1.0f);
}

void GameShell::quitGame() { g_runtime_global_context.requestQuit(); }

void GameShell::showSubtitle(const char* text, float duration_s) {
  m_subtitle = text ? text : "";
  m_subtitle_age = 0.0f;
  m_subtitle_duration = duration_s;
}

void GameShell::setWordmark(bool visible, bool rising) {
  if (rising && !m_wordmark_rising) {
    m_wordmark_rise = 0.0f;
  }
  m_wordmark_visible = visible;
  m_wordmark_rising = rising;
}

void GameShell::setWordmarkRising(bool rising) {
  if (rising && !m_wordmark_rising) {
    m_wordmark_rise = 0.0f;
  }
  m_wordmark_rising = rising;
  if (rising) {
    m_wordmark_visible = true;
  }
}

void GameShell::noteSupport() {
  m_support_noted = true;
  m_support_url = !m_ui_theme.support_url.empty()
                      ? m_ui_theme.support_url
                      : eastl::string(kShellSupportUrl);
  m_settings.window_mode = "WINDOWED";
  applyWindowSettings();
  writeSettingsFile();
}

void GameShell::moveMenuFocus(int delta) {
  if (delta == 0) {
    return;
  }
  if (startVisible()) {
    int slots[5];
    int count = 0;
    if (m_continue_enabled) {
      slots[count++] = 0;
    }
    slots[count++] = 1;
    slots[count++] = 2;
    slots[count++] = 3;
    slots[count++] = 4;
    const int current =
        m_menu_focus_slot >= 0
            ? m_menu_focus_slot
            : (m_focus_settings ? 2 : (m_continue_enabled ? 0 : 1));
    int idx = 0;
    for (int i = 0; i < count; ++i) {
      if (slots[i] == current) {
        idx = i;
        break;
      }
    }
    idx = std::max(0, std::min(count - 1, idx + delta));
    m_menu_focus_slot = slots[idx];
    return;
  }
  if (pauseVisible()) {
    constexpr int kPauseSlots[4] = {1, 4, 5, 6};
    const int current = m_menu_focus_slot >= 0 ? m_menu_focus_slot : 1;
    int idx = 0;
    for (int i = 0; i < 4; ++i) {
      if (kPauseSlots[i] == current) {
        idx = i;
        break;
      }
    }
    idx = std::max(0, std::min(3, idx + delta));
    m_menu_focus_slot = kPauseSlots[idx];
  }
}

bool GameShell::activateFocusedMenuItem() {
  auto fire = [this](GameShellCommand command, auto fallback) {
    if (flowOwned()) {
      noteCommand(command);
    } else {
      fallback();
    }
  };
  if (startVisible()) {
    const int slot =
        m_menu_focus_slot >= 0
            ? m_menu_focus_slot
            : (m_focus_settings ? 2 : (m_continue_enabled ? 0 : 1));
    switch (slot) {
      case 0:
        if (!m_continue_enabled) {
          return false;
        }
        fire(GameShellCommand::Continue, [this]() { continueGame(); });
        return true;
      case 1:
        fire(GameShellCommand::NewGame, [this]() { newGame(); });
        return true;
      case 2:
        fire(GameShellCommand::OpenSettings, [this]() { openSettings(); });
        return true;
      case 3:
        setReturnFocusSettings(false);
        if (flowOwned()) {
          noteCommand(GameShellCommand::Credits);
        }
        return true;
      case 4:
        fire(GameShellCommand::Quit, [this]() { quitGame(); });
        return true;
      default:
        return false;
    }
  }
  if (pauseVisible()) {
    const int slot = m_menu_focus_slot >= 0 ? m_menu_focus_slot : 1;
    switch (slot) {
      case 1:
        fire(GameShellCommand::Resume, [this]() { resume(); });
        return true;
      case 4:
        fire(GameShellCommand::QuitToMenu, [this]() { quitToMenu(); });
        return true;
      case 5:
        fire(GameShellCommand::OpenSettings, [this]() { openSettings(); });
        return true;
      case 6:
        pauseQuitAction();
        return true;
      default:
        return false;
    }
  }
  return false;
}

void GameShell::pauseQuitAction() {
  if (flowOwned()) {
    noteCommand(m_can_save ? GameShellCommand::SaveAndQuit : GameShellCommand::Quit);
    return;
  }
  saveGame();
}

void GameShell::resetSettingsPage(int tab) {
  if (tab == 0) {
    m_settings.auto_save = true;
  } else if (tab == 1) {
    m_settings.window_mode = "WINDOWED";
    m_settings.resolution_x = 1920;
    m_settings.resolution_y = 1080;
    m_settings.shadow_quality = "DEFAULT";
    m_settings.dof_enabled = true;
    m_settings.ss_aa = 1;
  } else if (tab == 2) {
    m_settings.master_volume = 1.0f;
    m_settings.music_volume = 1.0f;
    m_settings.ambience_volume = 1.0f;
    m_settings.sfx_volume = 1.0f;
    m_settings.ui_volume = 1.0f;
    m_settings.bass_cut = 0;
    m_settings.bass_freq = 70.0f;
    m_settings.audio_mono = 0;
  } else if (tab == 3) {
    m_settings.mouse_sensitivity = 1.0f;
  }
  commitSettings();
}

void GameShell::loadSettingsFile() {
  const eastl::string body = readFile(settingsPath());
  if (body.empty()) {
    return;
  }
  eastl::unordered_map<eastl::string, eastl::string> entries;
  size_t at = 0;
  while (at < body.size()) {
    size_t end = body.find('\n', at);
    if (end == eastl::string::npos) {
      end = body.size();
    }
    eastl::string line = body.substr(at, end - at);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    const size_t eq = line.find('=');
    if (eq != eastl::string::npos && eq > 0) {
      entries[line.substr(0, eq)] = line.substr(eq + 1);
    }
    at = end + 1;
  }
  auto take = [&](const char* key, auto fn) {
    const auto it = entries.find(eastl::string(key));
    if (it == entries.end()) {
      return;
    }
    fn(it->second);
  };
  take("auto_save", [&](const eastl::string& v) {
    m_settings.auto_save = !(v == "0" || v == "false" || v == "False");
  });
  take("dof", [&](const eastl::string& v) {
    m_settings.dof_enabled = !(v == "0" || v == "false" || v == "False");
  });
  take("window_mode", [&](const eastl::string& v) { m_settings.window_mode = v; });
  take("resolution_x", [&](const eastl::string& v) {
    m_settings.resolution_x = std::atoi(v.c_str());
  });
  take("resolution_y", [&](const eastl::string& v) {
    m_settings.resolution_y = std::atoi(v.c_str());
  });
  take("master_volume", [&](const eastl::string& v) {
    m_settings.master_volume = std::strtof(v.c_str(), nullptr);
  });
  take("music_volume", [&](const eastl::string& v) {
    m_settings.music_volume = std::strtof(v.c_str(), nullptr);
  });
  take("ambience_volume", [&](const eastl::string& v) {
    m_settings.ambience_volume = std::strtof(v.c_str(), nullptr);
  });
  take("sfx_volume", [&](const eastl::string& v) {
    m_settings.sfx_volume = std::strtof(v.c_str(), nullptr);
  });
  take("ui_volume", [&](const eastl::string& v) {
    m_settings.ui_volume = std::strtof(v.c_str(), nullptr);
  });
  take("shadow_quality", [&](const eastl::string& v) {
    m_settings.shadow_quality = v;
  });
  take("ss_aa", [&](const eastl::string& v) { m_settings.ss_aa = std::atoi(v.c_str()); });
  take("bass_cut", [&](const eastl::string& v) {
    m_settings.bass_cut = std::atoi(v.c_str());
  });
  take("bass_freq", [&](const eastl::string& v) {
    m_settings.bass_freq = std::strtof(v.c_str(), nullptr);
  });
  take("audio_mono", [&](const eastl::string& v) {
    m_settings.audio_mono = std::atoi(v.c_str());
  });
  take("mouse_sensitivity", [&](const eastl::string& v) {
    m_settings.mouse_sensitivity = std::strtof(v.c_str(), nullptr);
  });
}

void GameShell::writeSettingsFile() const {
  ensureDir(saveDirectory());
  // Merge with existing settings.cfg so managed-only keys (dof, bass_cut,
  // shadow_quality, mouse_sensitivity, …) survive a native Apply.
  eastl::vector<eastl::string> keys;
  eastl::unordered_map<eastl::string, eastl::string> values;
  const eastl::string existing = readFile(settingsPath());
  if (!existing.empty()) {
    size_t at = 0;
    while (at < existing.size()) {
      size_t end = existing.find('\n', at);
      if (end == eastl::string::npos) {
        end = existing.size();
      }
      eastl::string line = existing.substr(at, end - at);
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      const size_t eq = line.find('=');
      if (eq != eastl::string::npos && eq > 0) {
        eastl::string key = line.substr(0, eq);
        eastl::string val = line.substr(eq + 1);
        if (values.find(key) == values.end()) {
          keys.push_back(key);
        }
        values[key] = val;
      }
      at = end + 1;
    }
  }

  auto put = [&](const char* key, const eastl::string& val) {
    const eastl::string k(key);
    if (values.find(k) == values.end()) {
      keys.push_back(k);
    }
    values[k] = val;
  };

  char buf[64];
  put("auto_save", m_settings.auto_save ? "1" : "0");
  put("dof", m_settings.dof_enabled ? "1" : "0");
  put("window_mode", m_settings.window_mode);
  std::snprintf(buf, sizeof(buf), "%d", m_settings.resolution_x);
  put("resolution_x", buf);
  std::snprintf(buf, sizeof(buf), "%d", m_settings.resolution_y);
  put("resolution_y", buf);
  std::snprintf(buf, sizeof(buf), "%.4g",
                static_cast<double>(m_settings.master_volume));
  put("master_volume", buf);
  std::snprintf(buf, sizeof(buf), "%.4g",
                static_cast<double>(m_settings.music_volume));
  put("music_volume", buf);
  std::snprintf(buf, sizeof(buf), "%.4g",
                static_cast<double>(m_settings.ambience_volume));
  put("ambience_volume", buf);
  std::snprintf(buf, sizeof(buf), "%.4g",
                static_cast<double>(m_settings.sfx_volume));
  put("sfx_volume", buf);
  std::snprintf(buf, sizeof(buf), "%.4g",
                static_cast<double>(m_settings.ui_volume));
  put("ui_volume", buf);
  put("shadow_quality", m_settings.shadow_quality);
  std::snprintf(buf, sizeof(buf), "%d", m_settings.ss_aa);
  put("ss_aa", buf);
  std::snprintf(buf, sizeof(buf), "%d", m_settings.bass_cut);
  put("bass_cut", buf);
  std::snprintf(buf, sizeof(buf), "%.4g",
                static_cast<double>(m_settings.bass_freq));
  put("bass_freq", buf);
  std::snprintf(buf, sizeof(buf), "%d", m_settings.audio_mono);
  put("audio_mono", buf);
  std::snprintf(buf, sizeof(buf), "%.4g",
                static_cast<double>(m_settings.mouse_sensitivity));
  put("mouse_sensitivity", buf);

  eastl::string body;
  for (const eastl::string& key : keys) {
    body += key;
    body += "=";
    body += values[key];
    body += "\n";
  }
  writeFile(settingsPath(), body);
}

void GameShell::playVideo(const char* virtual_path, bool loop) {
  m_video_path = virtual_path != nullptr ? virtual_path : "";
  m_video_loop = loop;
  m_video_active = !m_video_path.empty();
  ++m_video_generation;
}

void GameShell::stopVideo() {
  m_video_active = false;
  m_video_path.clear();
  m_video_loop = false;
  ++m_video_generation;
}

void GameShell::setWorldPrompt(int slot, bool visible, const char* texture_path,
                               float wx, float wy, float wz, float size_px) {
  if (slot < 0 || slot >= kMaxWorldPrompts) {
    return;
  }
  WorldPrompt& p = m_world_prompts[slot];
  p.visible = visible && texture_path != nullptr && texture_path[0] != '\0';
  p.texture_path = p.visible ? texture_path : "";
  p.world_x = wx;
  p.world_y = wy;
  p.world_z = wz;
  p.size_px = size_px > 4.0f ? size_px : 96.0f;
}

void GameShell::clearWorldPrompts() {
  for (int i = 0; i < kMaxWorldPrompts; ++i) {
    m_world_prompts[i] = WorldPrompt{};
  }
}

void GameShell::applyWindowSettings() {
  WindowSystem* windows = g_runtime_global_context.m_window_system.get();
  if (windows == nullptr || windows->hasLockedClientSize()) {
    return;
  }
  const bool windowed = m_settings.window_mode == "WINDOWED";
  windows->applyGameShellWindow(
      m_settings.window_mode.c_str(),
      windowed ? m_settings.resolution_x : 0,
      windowed ? m_settings.resolution_y : 0);
}

void GameShell::applyCameraSettings() const {
  if (!g_runtime_global_context.m_scene_system) {
    return;
  }
  SceneInstance* scene =
      g_runtime_global_context.m_scene_system->getActiveInstance();
  if (scene == nullptr) {
    return;
  }
  scene->forEachCamera([&](EntityId id, const CameraComponent&) {
    if (CameraComponent* cam = scene->getCamera(id)) {
      cam->dof_enabled = m_settings.dof_enabled;
    }
  });
}

}  // namespace Blunder
