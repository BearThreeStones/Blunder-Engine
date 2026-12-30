#include "runtime/core/reflection/engine_c_abi.h"

#include <cstdio>
#include <cstdlib>

#include "runtime/function/audio/audio_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/slint/slint_dynamic_hud.h"
#include "runtime/platform/file_system/file_system.h"

extern "C" {

int blunder_flow_set_hook(BlunderFlowHook hook) {
  Blunder::GameShell::instance().setFlowHook(
      reinterpret_cast<Blunder::GameFlowHook>(hook));
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_active(int* out_active) {
  if (out_active == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const bool active =
      Blunder::g_runtime_global_context.hostMode() ==
      Blunder::EngineHostMode::Player;
  *out_active = active ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_get_screen(int* out_screen) {
  if (out_screen == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_screen = static_cast<int>(Blunder::GameShell::instance().screen());
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_set_screen(int screen) {
  if (screen < 0 ||
      screen > static_cast<int>(Blunder::GameShellScreen::settings)) {
    return BLUNDER_ENGINE_ERROR;
  }
  Blunder::GameShell::instance().setScreen(
      static_cast<Blunder::GameShellScreen>(screen));
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_set_fade(float alpha) {
  Blunder::GameShell::instance().setFade(alpha);
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_set_body(const char* text) {
  Blunder::GameShell::instance().setBody(text);
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_set_hold(int hold) {
  Blunder::GameShell::instance().setHold(hold != 0);
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_set_ending(int active) {
  if (active) {
    Blunder::GameShell::instance().triggerEnding();
  } else {
    Blunder::GameShell::instance().clearEnding();
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_set_subtitle(const char* text, float seconds) {
  Blunder::GameShell::instance().showSubtitle(text, seconds);
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_take_command(int* out_command) {
  if (out_command == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_command = Blunder::GameShell::instance().takeCommand();
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_set_quit_label(const char* text) {
  Blunder::GameShell::instance().setQuitLabel(text);
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_prefs_line(char* out, int capacity) {
  if (out == nullptr || capacity < 16) {
    return BLUNDER_ENGINE_ERROR;
  }
  const Blunder::GameShellSettings& settings =
      Blunder::GameShell::instance().settings();
  std::snprintf(
      out, static_cast<size_t>(capacity),
      "auto=%d;window=%s;rx=%d;ry=%d;shadow=%s;dof=%d;aa=%d;"
      "master=%.4g;music=%.4g;ambience=%.4g;sfx=%.4g;ui=%.4g;"
      "bass_cut=%d;bass_freq=%.4g;mono=%d;sens=%.4g",
      settings.auto_save ? 1 : 0, settings.window_mode.c_str(),
      settings.resolution_x, settings.resolution_y,
      settings.shadow_quality.c_str(), settings.dof_enabled ? 1 : 0,
      settings.ss_aa, static_cast<double>(settings.master_volume),
      static_cast<double>(settings.music_volume),
      static_cast<double>(settings.ambience_volume),
      static_cast<double>(settings.sfx_volume),
      static_cast<double>(settings.ui_volume), settings.bass_cut,
      static_cast<double>(settings.bass_freq), settings.audio_mono,
      static_cast<double>(settings.mouse_sensitivity));
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_quit(void) {
  Blunder::GameShell::instance().quitGame();
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_save_directory(char* out, int capacity) {
  if (out == nullptr || capacity <= 1) {
    return BLUNDER_ENGINE_ERROR;
  }
  const eastl::string dir = Blunder::GameShell::saveDirectory();
  if (static_cast<int>(dir.size()) + 1 > capacity) {
    return BLUNDER_ENGINE_ERROR;
  }
  std::snprintf(out, static_cast<size_t>(capacity), "%s", dir.c_str());
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_play_video(const char* virtual_path, int loop) {
  Blunder::GameShell::instance().playVideo(virtual_path, loop != 0);
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_stop_video(void) {
  Blunder::GameShell::instance().stopVideo();
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_set_world_prompt(int slot, int visible,
                                   const char* texture_path,
                                   float wx, float wy, float wz,
                                   float size_px) {
  Blunder::GameShell::instance().setWorldPrompt(
      slot, visible != 0, texture_path, wx, wy, wz, size_px);
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_peek_requests(uint32_t* out_mask) {
  if (out_mask == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_mask = Blunder::GameShell::instance().pendingShellRequests();
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_ack_request(uint32_t mask, int succeeded) {
  Blunder::GameShell::instance().ackShellRequest(mask, succeeded != 0);
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_request_action(uint32_t mask) {
  Blunder::GameShell::instance().requestShellAction(mask);
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_is_dynamic(int* out_dynamic) {
  if (out_dynamic == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const Blunder::SlintDynamicHud* hud =
      Blunder::SlintDynamicHud::activeInstance();
  *out_dynamic = (hud != nullptr && hud->isLoaded()) ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_set_bool(const char* name, int value) {
  Blunder::SlintDynamicHud* hud = Blunder::SlintDynamicHud::activeInstance();
  if (hud == nullptr || name == nullptr || !hud->setBool(name, value != 0)) {
    return BLUNDER_ENGINE_ERROR;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_get_bool(const char* name, int* out_value) {
  const Blunder::SlintDynamicHud* hud =
      Blunder::SlintDynamicHud::activeInstance();
  bool val = false;
  if (hud == nullptr || name == nullptr || out_value == nullptr ||
      !hud->getBool(name, val)) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_value = val ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_set_int(const char* name, int value) {
  Blunder::SlintDynamicHud* hud = Blunder::SlintDynamicHud::activeInstance();
  if (hud == nullptr || name == nullptr || !hud->setInt(name, value)) {
    return BLUNDER_ENGINE_ERROR;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_get_int(const char* name, int* out_value) {
  const Blunder::SlintDynamicHud* hud =
      Blunder::SlintDynamicHud::activeInstance();
  if (hud == nullptr || name == nullptr || out_value == nullptr ||
      !hud->getInt(name, *out_value)) {
    return BLUNDER_ENGINE_ERROR;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_set_float(const char* name, float value) {
  Blunder::SlintDynamicHud* hud = Blunder::SlintDynamicHud::activeInstance();
  if (hud == nullptr || name == nullptr || !hud->setFloat(name, value)) {
    return BLUNDER_ENGINE_ERROR;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_get_float(const char* name, float* out_value) {
  const Blunder::SlintDynamicHud* hud =
      Blunder::SlintDynamicHud::activeInstance();
  if (hud == nullptr || name == nullptr || out_value == nullptr ||
      !hud->getFloat(name, *out_value)) {
    return BLUNDER_ENGINE_ERROR;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_set_string(const char* name, const char* value) {
  Blunder::SlintDynamicHud* hud = Blunder::SlintDynamicHud::activeInstance();
  if (hud == nullptr || name == nullptr ||
      !hud->setString(name, value != nullptr ? value : "")) {
    return BLUNDER_ENGINE_ERROR;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_get_string(const char* name, char* out_buf, int capacity) {
  const Blunder::SlintDynamicHud* hud =
      Blunder::SlintDynamicHud::activeInstance();
  if (hud == nullptr || name == nullptr || out_buf == nullptr || capacity < 1) {
    return BLUNDER_ENGINE_ERROR;
  }
  std::string value;
  if (!hud->getString(name, value)) {
    return BLUNDER_ENGINE_ERROR;
  }
  std::snprintf(out_buf, static_cast<size_t>(capacity), "%s", value.c_str());
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_set_image(const char* name, const char* content_rel_path) {
  Blunder::SlintDynamicHud* hud = Blunder::SlintDynamicHud::activeInstance();
  if (hud == nullptr || name == nullptr ||
      !hud->setImageFromContentPath(
          name, content_rel_path != nullptr ? content_rel_path : "")) {
    return BLUNDER_ENGINE_ERROR;
  }
  return BLUNDER_ENGINE_OK;
}

int blunder_hud_poll_callback(char* out_name, int name_cap, char* out_arg,
                              int arg_cap, int* out_has_event) {
  if (out_has_event == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_has_event = 0;
  if (out_name == nullptr || name_cap <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  Blunder::SlintDynamicHud* hud = Blunder::SlintDynamicHud::activeInstance();
  if (hud == nullptr || !hud->isLoaded()) {
    return BLUNDER_ENGINE_OK;
  }
  Blunder::SlintDynamicHud::CallbackEvent event;
  if (!hud->pollCallback(event)) {
    return BLUNDER_ENGINE_OK;
  }
  std::snprintf(out_name, static_cast<size_t>(name_cap), "%s",
                event.name.c_str());
  if (out_arg != nullptr && arg_cap > 0) {
    std::snprintf(out_arg, static_cast<size_t>(arg_cap), "%s",
                  event.arg.c_str());
  }
  *out_has_event = 1;
  return BLUNDER_ENGINE_OK;
}

int blunder_shell_set_flag(int kind, int value) {
  using Blunder::GameShell;
  GameShell& shell = GameShell::instance();
  switch (kind) {
    case 1:
      shell.setContinueEnabled(value != 0);
      return BLUNDER_ENGINE_OK;
    case 2:
      shell.setCanSave(value != 0);
      return BLUNDER_ENGINE_OK;
    case 3:
      shell.setBubble(value);
      return BLUNDER_ENGINE_OK;
    case 4:
      shell.setWordmarkVisible(value != 0);
      return BLUNDER_ENGINE_OK;
    case 5:
      shell.setWordmarkRising(value != 0);
      return BLUNDER_ENGINE_OK;
    case 6:
      shell.setWalked(value != 0);
      return BLUNDER_ENGINE_OK;
    case 7:
      if (value != 0) {
        shell.noteSupport();
      }
      return BLUNDER_ENGINE_OK;
    case 8:
      shell.setReturnFocusSettings(value != 0);
      return BLUNDER_ENGINE_OK;
    default:
      return BLUNDER_ENGINE_ERROR;
  }
}

int blunder_shell_query(int kind, int* out_int, float* out_float) {
  const Blunder::GameShell& shell = Blunder::GameShell::instance();
  if (kind == 1) {
    if (out_int == nullptr) {
      return BLUNDER_ENGINE_ERROR;
    }
    *out_int = shell.coverVisible() ? 1 : 0;
    return BLUNDER_ENGINE_OK;
  }
  if (kind == 2) {
    if (out_float == nullptr) {
      return BLUNDER_ENGINE_ERROR;
    }
    *out_float = shell.coverAge();
    return BLUNDER_ENGINE_OK;
  }
  return BLUNDER_ENGINE_ERROR;
}

int blunder_play_set_paused(int paused) {
  // Behaviour tick stops. The editor fly camera is not locked.
  Blunder::GameShell::instance().setHold(paused != 0);
  Blunder::g_runtime_global_context.setPlayPaused(paused != 0);
  return BLUNDER_ENGINE_OK;
}

int blunder_audio_play(const char* key, int bus, float x, float y, float z,
                       int spatial, int loop) {
  using namespace Blunder;
  if (key == nullptr || key[0] == '\0') {
    return BLUNDER_ENGINE_ERROR;
  }
  if (bus < 0 || bus >= static_cast<int>(AudioBus::Count)) {
    bus = static_cast<int>(AudioBus::SFX);
  }
  AudioSystem& audio = AudioSystem::instance();
  const bool player =
      g_runtime_global_context.hostMode() == EngineHostMode::Player;
  if (!audio.isInitialized()) {
    audio.initialize(player);
  }
  if (g_runtime_global_context.m_file_system) {
    const auto root = g_runtime_global_context.m_file_system->getProjectRoot();
    if (!root.empty()) {
      audio.addSearchRoot((root / "Audio").string().c_str());
    }
  }
  if (const char* env = std::getenv("BLUNDER_AUDIO_ROOT");
      env != nullptr && env[0] != '\0') {
    audio.addSearchRoot(env);
  }
  AudioSourceId id = audio.findSource(key);
  if (id == k_invalid_audio_source) {
    AudioSourceDesc desc{};
    desc.name = key;
    desc.bus = static_cast<AudioBus>(bus);
    desc.spatial = spatial != 0;
    desc.position = Vec3(x, y, z);
    desc.looping = loop != 0;
    desc.volume_db = 0.0f;
    id = audio.createSource(desc);
  } else {
    audio.setSourcePosition(id, Vec3(x, y, z));
    audio.setSourceLooping(id, loop != 0);
  }
  const AudioClipId clip = audio.loadClip(key);
  if (clip == k_invalid_audio_clip) {
    return BLUNDER_ENGINE_ERROR;
  }
  if (audio.sourceClipCount(id) == 0) {
    audio.addSourceClip(id, clip);
  }
  audio.play(id, true);
  return BLUNDER_ENGINE_OK;
}

}  // extern "C"
