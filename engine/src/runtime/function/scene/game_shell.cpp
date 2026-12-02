#include "runtime/function/scene/game_shell.h"

#include "runtime/function/ui/layout/player_shell_chrome.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <glm/glm.hpp>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_video.h>

#include "runtime/core/log/log_system.h"
#include "runtime/function/audio/audio_system.h"
#include "runtime/function/global/global_context.h"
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
  if (const char* env = std::getenv("HOME")) {
    return eastl::string(env);
  }
  return ".";
}

void ensureDir(const eastl::string& path) {
#ifdef _WIN32
  CreateDirectoryA(path.c_str(), nullptr);
#else
  (void)path;
#endif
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

eastl::string GameShell::saveDirectory() {
  if (!g_save_directory_override.empty()) {
    return g_save_directory_override;
  }
  return joinPath(joinPath(localAppData(), "Blunder"), "DogWalk");
}

eastl::string GameShell::savePath() {
  return joinPath(saveDirectory(), "savegame_0.save");
}

eastl::string GameShell::settingsPath() {
  return joinPath(saveDirectory(), "settings.cfg");
}

eastl::string GameShell::pendingContinuePath() {
  return joinPath(saveDirectory(), "pending_continue");
}

bool GameShell::saveExists() {
  std::ifstream in(savePath().c_str());
  return static_cast<bool>(in);
}

void GameShell::onPlayerBoot() {
  if (m_booted) {
    return;
  }
  m_booted = true;
  ensureDir(saveDirectory());
  loadSettingsFile();
  applyWindowSettings();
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
  m_cover = true;
  m_cover_age = 0.0f;
  m_screen = GameShellScreen::start;
  m_fade = 1.0f;
  m_hold = true;
  m_wordmark_visible = false;
  m_wordmark_rising = false;
  g_runtime_global_context.setPlayPaused(true);
  if (g_runtime_global_context.m_window_system) {
    SDL_ShowCursor();
  }
}

void GameShell::tick(float delta_time, bool player_host, bool esc_pressed,
                     float move_x, float move_y, float cursor_x, float cursor_y,
                     uint32_t window_w, uint32_t window_h) {
  (void)window_w;
  (void)window_h;
  if (!player_host) {
    return;
  }
  onPlayerBoot();
  if (!flowOwned()) {
    m_continue_enabled = saveExists();
  }
  m_cursor_x = cursor_x;
  m_cursor_y = cursor_y;
  const float mag = glm::clamp(std::sqrt(move_x * move_x + move_y * move_y),
                               0.0f, 1.0f);
  if (m_walked && m_screen == GameShellScreen::gameplay && !m_cover) {
    m_cursor_frame = mag < 0.15f ? 1 : (mag < 0.45f ? 2 : 3);
  } else {
    m_cursor_frame = 0;
  }
  if (m_wordmark_rising) {
    m_wordmark_rise = glm::clamp(m_wordmark_rise + delta_time, 0.0f, 1.0f);
  } else {
    m_wordmark_rise = 0.0f;
  }
  if (m_cover) {
    m_cover_age += delta_time;
    if (m_cover_age >= kShellCoverSeconds) {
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
    if (m_walked && m_screen == GameShellScreen::gameplay && !m_cover) {
      SDL_HideCursor();
    } else {
      SDL_ShowCursor();
    }
  }
  // Pause freezes behaviour tick. It does not lock the editor fly camera.
  g_runtime_global_context.setPlayPaused(gameplayPaused());
}

void GameShell::newGame() {
  m_ending = false;
  m_ending_blend = 0.0f;
  m_hold = false;
  m_fade = 0.0f;
  m_body.clear();
  m_cover = false;
  m_focus_settings = false;
  m_wordmark_visible = true;
  m_wordmark_rising = true;
  m_wordmark_rise = 0.0f;
  m_screen = GameShellScreen::gameplay;
  g_runtime_global_context.setPlayPaused(false);
  showSubtitle("Let's walk.", 2.5f);
}

void GameShell::continueGame() {
  if (!m_continue_enabled) {
    newGame();
    return;
  }
  writePendingContinue();
  m_screen = GameShellScreen::gameplay;
  g_runtime_global_context.setPlayPaused(false);
  showSubtitle("Welcome back.", 2.0f);
}

void GameShell::openSettings() {
  m_settings_return = m_screen;
  m_screen = GameShellScreen::settings;
}

void GameShell::closeSettings() {
  m_screen = m_settings_return;
  m_focus_settings = m_screen == GameShellScreen::start;
}

void GameShell::commitSettings() {
  writeSettingsFile();
  applyWindowSettings();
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
  // Picture toggles and bass/mono stay stored. Game C# closes the page
  // when it owns the lap, so the return screen is the one it chose.
  if (!flowOwned()) {
    closeSettings();
  }
}

void GameShell::resume() {
  m_screen = GameShellScreen::gameplay;
  g_runtime_global_context.setPlayPaused(false);
}

void GameShell::saveGame() {
  ensureDir(saveDirectory());
  eastl::string body = "GameStatus gate_opened=0\n";
  writeFile(savePath(), body);
  m_continue_enabled = true;
}

void GameShell::loadGame() {
  // continueGame() starts a new game when no save exists. Load must not.
  if (!m_continue_enabled) {
    return;
  }
  continueGame();
}

void GameShell::quitToMenu() {
  m_ending = false;
  m_ending_blend = 0.0f;
  m_hold = false;
  m_fade = 0.0f;
  m_body.clear();
  m_cover = false;
  m_walked = false;
  m_wordmark_visible = true;
  m_wordmark_rising = false;
  m_focus_settings = false;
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

void GameShell::triggerEnding() {
  if (m_ending) {
    return;
  }
  m_ending = true;
  m_ending_blend = 0.0f;
  m_screen = GameShellScreen::gameplay;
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
  m_support_url = kShellSupportUrl;
  m_settings.window_mode = "WINDOWED";
  applyWindowSettings();
  writeSettingsFile();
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
    m_settings.auto_save = 1;
  } else if (tab == 1) {
    m_settings.window_mode = "WINDOWED";
    m_settings.resolution_x = 1920;
    m_settings.resolution_y = 1080;
    m_settings.shadow_quality = "DEFAULT";
    m_settings.dof = 1;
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
  auto take = [&](const char* key, auto fn) {
    const eastl::string needle = eastl::string(key) + "=";
    const size_t at = body.find(needle);
    if (at == eastl::string::npos) {
      return;
    }
    size_t end = body.find('\n', at);
    if (end == eastl::string::npos) {
      end = body.size();
    }
    const eastl::string value =
        body.substr(at + needle.size(), end - at - needle.size());
    fn(value);
  };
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
  take("auto_save", [&](const eastl::string& v) {
    m_settings.auto_save = std::atoi(v.c_str());
  });
  take("shadow_quality", [&](const eastl::string& v) {
    m_settings.shadow_quality = v;
  });
  take("dof", [&](const eastl::string& v) { m_settings.dof = std::atoi(v.c_str()); });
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
  char line[256];
  eastl::string body;
  std::snprintf(line, sizeof(line), "window_mode=%s\n",
                m_settings.window_mode.c_str());
  body += line;
  std::snprintf(line, sizeof(line), "resolution_x=%d\nresolution_y=%d\n",
                m_settings.resolution_x, m_settings.resolution_y);
  body += line;
  std::snprintf(line, sizeof(line),
                "master_volume=%.4g\nmusic_volume=%.4g\nambience_volume=%.4g\n"
                "sfx_volume=%.4g\nui_volume=%.4g\n",
                static_cast<double>(m_settings.master_volume),
                static_cast<double>(m_settings.music_volume),
                static_cast<double>(m_settings.ambience_volume),
                static_cast<double>(m_settings.sfx_volume),
                static_cast<double>(m_settings.ui_volume));
  body += line;
  std::snprintf(line, sizeof(line),
                "auto_save=%d\nshadow_quality=%s\ndof=%d\nss_aa=%d\n"
                "bass_cut=%d\nbass_freq=%.4g\naudio_mono=%d\n"
                "mouse_sensitivity=%.4g\n",
                m_settings.auto_save, m_settings.shadow_quality.c_str(),
                m_settings.dof, m_settings.ss_aa, m_settings.bass_cut,
                static_cast<double>(m_settings.bass_freq), m_settings.audio_mono,
                static_cast<double>(m_settings.mouse_sensitivity));
  body += line;
  writeFile(settingsPath(), body);
}

void GameShell::applyWindowSettings() {
  WindowSystem* windows = g_runtime_global_context.m_window_system.get();
  if (windows == nullptr) {
    return;
  }
  // Resolution is remembered and does not resize the picture.
  windows->applyGameShellWindow(m_settings.window_mode.c_str(), 0, 0);
}

void GameShell::writePendingContinue() const {
  ensureDir(saveDirectory());
  writeFile(pendingContinuePath(), "1\n");
}

}  // namespace Blunder
