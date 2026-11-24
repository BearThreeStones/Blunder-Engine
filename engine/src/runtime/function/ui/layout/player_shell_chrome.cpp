#include "runtime/function/ui/layout/player_shell_chrome.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace Blunder {
namespace {

const char* kContinue = "\xE7\xBB\xA7\xE7\xBB\xAD";
const char* kNewGame = "\xE6\x96\xB0\xE6\xB8\xB8\xE6\x88\x8F";
const char* kSettings = "\xE8\xAE\xBE\xE7\xBD\xAE";
const char* kCredits = "\xE5\x88\xB6\xE4\xBD\x9C\xE4\xBA\xBA\xE5\x91\x98";
const char* kQuit = "\xE9\x80\x80\xE5\x87\xBA";
const char* kSupport = "\xE6\x94\xAF\xE6\x8C\x81";
const char* kVersion = "\xE7\x89\x88\xE6\x9C\xAC v1.0.2";
const char* kBackToTitle = "\xE5\x9B\x9E\xE6\xA0\x87\xE9\xA2\x98";
const char* kSaveAndQuit = "\xE4\xBF\x9D\xE5\xAD\x98\xE5\xB9\xB6\xE9\x80\x80\xE5\x87\xBA";
const char* kGeneral = "\xE5\xB8\xB8\xE8\xA7\x84";
const char* kPicture = "\xE7\x94\xBB\xE9\x9D\xA2";
const char* kSound = "\xE5\xA3\xB0\xE9\x9F\xB3";
const char* kControls = "\xE6\x93\x8D\xE4\xBD\x9C";
const char* kAutoSave = "\xE8\x87\xAA\xE5\x8A\xA8\xE5\xAD\x98\xE6\xA1\xA3";
const char* kFullscreen = "\xE5\x85\xA8\xE5\xB1\x8F";
const char* kBorderless = "\xE6\x97\xA0\xE8\xBE\xB9\xE6\xA1\x86";
const char* kWindowed = "\xE7\xAA\x97\xE5\x8F\xA3";
const char* kResolution = "\xE5\x88\x86\xE8\xBE\xA8\xE7\x8E\x87";
const char* kShadow = "\xE9\x98\xB4\xE5\xBD\xB1";
const char* kDof = "\xE6\x99\xAF\xE6\xB7\xB1";
const char* kAa = "\xE6\x8A\x97\xE9\x94\xAF\xE9\xBD\xBF";
const char* kMaster = "\xE6\x80\xBB\xE9\x9F\xB3\xE9\x87\x8F";
const char* kMusic = "\xE9\x9F\xB3\xE4\xB9\x90";
const char* kAmbience = "\xE7\x8E\xAF\xE5\xA2\x83";
const char* kSfx = "\xE9\x9F\xB3\xE6\x95\x88";
const char* kUi = "\xE7\x95\x8C\xE9\x9D\xA2";
const char* kBass = "\xE5\x88\x87\xE4\xBD\x8E\xE9\xA2\x91";
const char* kFreq = "\xE5\x88\x87\xE9\xA2\x91\xE7\x8E\x87";
const char* kMono = "\xE5\x8D\x95\xE5\xA3\xB0\xE9\x81\x93";
const char* kMouse = "\xE9\xBC\xA0\xE6\xA0\x87\xE7\x81\xB5\xE6\x95\x8F\xE5\xBA\xA6";
const char* kMove = "\xE7\xA7\xBB\xE5\x8A\xA8";
const char* kPause = "\xE6\x9A\x82\xE5\x81\x9C";
const char* kBark = "\xE5\x8F\xAB / \xE4\xBA\x92\xE5\x8A\xA8";
const char* kReset = "\xE9\x87\x8D\xE7\xBD\xAE";
const char* kBack = "\xE8\xBF\x94\xE5\x9B\x9E";
const char* kOn = "\xE5\xBC\x80";
const char* kOff = "\xE5\x85\xB3";
const char* kLow = "\xE4\xBD\x8E";
const char* kDefault = "\xE9\xBB\x98\xE8\xAE\xA4";
const char* kBranch = "\xE6\xA0\x91\xE6\x9E\x9D";
const char* kSnowman = "\xE9\x9B\xAA\xE4\xBA\xBA";
const char* kTreat = "\xE7\x82\xB9\xE5\xBF\x83";

std::string withState(const char* label, bool on) {
  std::string text = label;
  text += " ";
  text += on ? kOn : kOff;
  return text;
}

const char* windowWord(const char* mode) {
  if (mode != nullptr && std::strcmp(mode, "FULLSCREEN") == 0) {
    return kFullscreen;
  }
  if (mode != nullptr && std::strcmp(mode, "BORDERLESS") == 0) {
    return kBorderless;
  }
  return kWindowed;
}

void addPlaced(std::vector<ShellControl>& out, const std::string& name, bool enabled,
               const YogaFrame& frame) {
  if (name.empty() || frame.width < 1.0f || frame.height < 1.0f) {
    return;
  }
  ShellControl control;
  control.name = name;
  control.enabled = enabled;
  control.x = frame.x;
  control.y = frame.y;
  control.w = frame.width;
  control.h = frame.height;
  out.push_back(std::move(control));
}

}  // namespace

float shellTextWidth(const char* utf8, float font_px) {
  float width = 0.0f;
  if (utf8 == nullptr) {
    return 0.0f;
  }
  const auto* p = reinterpret_cast<const unsigned char*>(utf8);
  while (*p != 0) {
    if (*p < 0x80) {
      width += font_px * 0.56f;
      ++p;
    } else if ((*p & 0xE0) == 0xC0 && p[1] != 0) {
      width += font_px;
      p += 2;
    } else if ((*p & 0xF0) == 0xE0 && p[1] != 0 && p[2] != 0) {
      width += font_px;
      p += 3;
    } else if (p[1] != 0 && p[2] != 0 && p[3] != 0) {
      width += font_px;
      p += 4;
    } else {
      break;
    }
  }
  return width;
}

bool shellLabelFits(const ShellControl& control) {
  const float font = control.h >= 32.0f ? 16.0f : 14.0f;
  return shellTextWidth(control.name.c_str(), font) + 12.0f <= control.w + 0.1f;
}

std::vector<std::string> shellTitleLabels() {
  return {kContinue, kNewGame, kSettings, kCredits, kQuit, kSupport, kVersion};
}

std::vector<std::string> shellPauseLabels(bool can_save) {
  return {kContinue, kBackToTitle, kSettings, can_save ? kSaveAndQuit : kQuit};
}

const char* shellBubbleName(ShellBubble bubble) {
  switch (bubble) {
    case ShellBubble::branch:
      return kBranch;
    case ShellBubble::snowman:
      return kSnowman;
    case ShellBubble::treat:
      return kTreat;
    case ShellBubble::none:
      break;
  }
  return "";
}

bool shellSettingAppliesNow(const char* key) {
  if (key == nullptr) {
    return false;
  }
  return std::strcmp(key, "auto_save") == 0 || std::strcmp(key, "window_mode") == 0 ||
         std::strcmp(key, "master_volume") == 0 || std::strcmp(key, "music_volume") == 0 ||
         std::strcmp(key, "ambience_volume") == 0 || std::strcmp(key, "sfx_volume") == 0 ||
         std::strcmp(key, "ui_volume") == 0 ||
         std::strcmp(key, "mouse_sensitivity") == 0;
}

std::vector<std::string> shellSettingsLabels(const ShellChromeState& state) {
  std::vector<std::string> labels(static_cast<std::size_t>(HudSettingsSlots::count));
  labels[HudSettingsSlots::title] = kSettings;
  labels[HudSettingsSlots::tab_general] = kGeneral;
  labels[HudSettingsSlots::tab_graphics] = kPicture;
  labels[HudSettingsSlots::tab_sounds] = kSound;
  labels[HudSettingsSlots::tab_controls] = kControls;
  labels[HudSettingsSlots::auto_save] = withState(kAutoSave, state.auto_save);
  labels[HudSettingsSlots::window_label] = kWindowed;
  labels[HudSettingsSlots::window_button] = windowWord(state.window_mode);
  labels[HudSettingsSlots::shadow_label] = kShadow;
  labels[HudSettingsSlots::shadow_button] =
      (state.shadow != nullptr && std::strcmp(state.shadow, "LOW") == 0) ? kLow : kDefault;
  labels[HudSettingsSlots::dof] = withState(kDof, state.dof);
  labels[HudSettingsSlots::aa] = withState(kAa, state.ss_aa);
  const char* volumes[] = {kMaster, kMusic, kAmbience, kSfx, kUi};
  for (int i = 0; i < 5; ++i) {
    const int base = HudSettingsSlots::volume0 + i * 4;
    labels[static_cast<std::size_t>(base)] = volumes[i];
    labels[static_cast<std::size_t>(base + 1)] = "-";
    labels[static_cast<std::size_t>(base + 3)] = "+";
  }
  labels[HudSettingsSlots::bass_cut] = withState(kBass, state.bass_cut);
  labels[HudSettingsSlots::freq_label] = kFreq;
  labels[HudSettingsSlots::freq_minus] = "-";
  labels[HudSettingsSlots::freq_plus] = "+";
  labels[HudSettingsSlots::mono] = withState(kMono, state.mono);
  labels[HudSettingsSlots::mouse_label] = kMouse;
  labels[HudSettingsSlots::mouse_minus] = "-";
  labels[HudSettingsSlots::mouse_plus] = "+";
  labels[HudSettingsSlots::apply] = kReset;
  labels[HudSettingsSlots::back] = kBack;
  labels[HudSettingsSlots::resolution_label] = kResolution;
  char resolution[32];
  std::snprintf(resolution, sizeof(resolution), "%d x %d", state.resolution_x,
                state.resolution_y);
  labels[HudSettingsSlots::resolution_button] = resolution;
  labels[HudSettingsSlots::move_label] = kMove;
  labels[HudSettingsSlots::pause_label] = kPause;
  labels[HudSettingsSlots::bark_label] = kBark;
  return labels;
}

ShellChromeView presentShellChrome(const ShellChromeState& state, float window_w,
                                   float window_h) {
  ShellChromeView view;
  view.cover_seconds = kShellCoverSeconds;
  view.credit_slide_seconds = kShellCreditSlideSeconds;
  view.paper = true;
  view.credits_video = false;
  view.cover_visible =
      state.screen == ShellChromeScreen::cover && state.cover_age < kShellCoverSeconds;
  view.continue_mask = state.continue_mask;
  view.wordmark_visible = state.wordmark_visible && !view.cover_visible;
  view.wordmark_rising = view.wordmark_visible && state.wordmark_rising;
  const bool playing =
      state.screen == ShellChromeScreen::gameplay && !state.continue_mask;
  view.bubble = playing ? state.bubble : ShellBubble::none;
  view.bubble_name = shellBubbleName(view.bubble);
  view.subtitle_visible = state.subtitle && playing;
  view.cursor_visible = true;
  view.cursor_walk = state.walked && playing;
  view.system_cursor_hidden = view.cursor_walk;

  if (view.cover_visible || view.continue_mask) {
    return view;
  }

  if (state.screen == ShellChromeScreen::title) {
    const std::vector<std::string> names = shellTitleLabels();
    const std::vector<YogaFrame> frames = layoutHudStart(window_w, window_h);
    for (std::size_t i = 0; i < names.size() && i < frames.size(); ++i) {
      const bool enabled = i != 0 || state.continue_enabled;
      addPlaced(view.controls, names[i], enabled, frames[i]);
    }
  } else if (state.screen == ShellChromeScreen::pause) {
    const std::vector<std::string> names = shellPauseLabels(state.can_save);
    const std::vector<YogaFrame> frames = layoutHudPause(window_w, window_h);
    for (std::size_t i = 0; i < names.size() && i < frames.size(); ++i) {
      addPlaced(view.controls, names[i], true, frames[i]);
    }
  } else if (state.screen == ShellChromeScreen::settings) {
    const std::vector<std::string> names = shellSettingsLabels(state);
    const std::vector<YogaFrame> frames =
        layoutHudSettingsTab(window_w, window_h, state.settings_tab);
    for (std::size_t i = 0; i < names.size() && i < frames.size(); ++i) {
      addPlaced(view.controls, names[i], true, frames[i]);
    }
  } else if (state.screen == ShellChromeScreen::credits) {
    const std::vector<YogaFrame> frames =
        layoutHudStart(window_w, window_h);
    if (!frames.empty()) {
      YogaFrame card = frames[0];
      card.width = 480.0f;
      card.height = 120.0f;
      card.x = std::max(0.0f, (std::max(window_w, 1.0f) - card.width) * 0.5f);
      card.y = std::max(0.0f, (std::max(window_h, 1.0f) - card.height) * 0.5f);
      addPlaced(view.controls, kCredits, true, card);
    }
  }

  std::stable_sort(view.controls.begin(), view.controls.end(),
                   [](const ShellControl& a, const ShellControl& b) {
                     if (std::fabs(a.y - b.y) > 0.5f) {
                       return a.y < b.y;
                     }
                     return a.x < b.x;
                   });

  int focus = -1;
  if (state.screen == ShellChromeScreen::title) {
    if (state.return_focus_settings) {
      for (int i = 0; i < static_cast<int>(view.controls.size()); ++i) {
        if (view.controls[static_cast<std::size_t>(i)].name == kSettings) {
          focus = i;
          break;
        }
      }
    } else if (!state.continue_enabled) {
      for (int i = 0; i < static_cast<int>(view.controls.size()); ++i) {
        if (view.controls[static_cast<std::size_t>(i)].name == kNewGame) {
          focus = i;
          break;
        }
      }
    } else {
      focus = 0;
    }
  } else if (state.screen == ShellChromeScreen::pause) {
    focus = 0;
  } else if (state.screen == ShellChromeScreen::settings) {
    const char* tab = kGeneral;
    if (state.settings_tab == 1) {
      tab = kPicture;
    } else if (state.settings_tab == 2) {
      tab = kSound;
    } else if (state.settings_tab == 3) {
      tab = kControls;
    }
    for (int i = 0; i < static_cast<int>(view.controls.size()); ++i) {
      if (view.controls[static_cast<std::size_t>(i)].name == tab) {
        focus = i;
        break;
      }
    }
  }
  if (focus >= 0 && focus < static_cast<int>(view.controls.size()) &&
      view.controls[static_cast<std::size_t>(focus)].enabled) {
    view.controls[static_cast<std::size_t>(focus)].focused = true;
    view.focus_name = view.controls[static_cast<std::size_t>(focus)].name;
    const std::vector<std::string> slots =
        state.screen == ShellChromeScreen::title        ? shellTitleLabels()
        : state.screen == ShellChromeScreen::pause      ? shellPauseLabels(state.can_save)
        : state.screen == ShellChromeScreen::settings   ? shellSettingsLabels(state)
                                                         : std::vector<std::string>{};
    for (int i = 0; i < static_cast<int>(slots.size()); ++i) {
      if (slots[static_cast<std::size_t>(i)] == view.focus_name) {
        view.focus_slot = i;
        break;
      }
    }
  }
  return view;
}

}  // namespace Blunder
