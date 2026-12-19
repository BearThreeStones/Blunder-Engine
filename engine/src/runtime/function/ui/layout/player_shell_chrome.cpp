#include "runtime/function/ui/layout/player_shell_chrome.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace Blunder {
namespace {

const char* kContinue = "Continue";
const char* kNewGame = "New Game";
const char* kSettings = "Settings";
const char* kCredits = "Credits";
const char* kQuit = "Quit";
const char* kBackToTitle = "Main Menu";
const char* kPaused = "Paused.";
const char* kSaveGame = "Save Game";
const char* kLoadGame = "Load Game";
const char* kSaveAndQuit = "Save & Quit";
const char* kGeneral = "General";
const char* kPicture = "Graphics";
const char* kSound = "Sounds";
const char* kControls = "Controls";
const char* kAutoSave = "Auto-Save";
const char* kFullscreen = "Fullscreen";
const char* kBorderless = "Borderless";
const char* kWindowed = "Windowed";
const char* kWindowField = "Window";
const char* kResolution = "Resolution";
const char* kShadow = "Shadow Quality";
const char* kDof = "Depth of Field";
const char* kAa = "Anti-Aliasing";
const char* kMaster = "Master";
const char* kMusic = "Music";
const char* kAmbience = "Ambience";
const char* kSfx = "SFX";
const char* kUi = "UI";
const char* kBass = "Cut Bass";
const char* kFreq = "Cut Freq";
const char* kMono = "Mono";
const char* kMouse = "Mouse Sensitivity";
const char* kMove = "Move";
const char* kPause = "Pause";
const char* kBark = "Bark / Interact";
const char* kReset = "Reset";
const char* kBack = "Back";
const char* kOn = "On";
const char* kOff = "Off";
const char* kLow = "LOW";
const char* kDefault = "DEFAULT";
const char* kBranch = "Branch";
const char* kSnowman = "Snowman";
const char* kTreat = "Treat";

struct Frame {
  float x{0.0f};
  float y{0.0f};
  float w{0.0f};
  float h{0.0f};
};

struct Piece {
  int slot{-1};
  float w{0.0f};
  float h{0.0f};
};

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
               const Frame& frame) {
  if (name.empty() || frame.w < 1.0f || frame.h < 1.0f) {
    return;
  }
  ShellControl control;
  control.name = name;
  control.enabled = enabled;
  control.x = frame.x;
  control.y = frame.y;
  control.w = frame.w;
  control.h = frame.h;
  out.push_back(std::move(control));
}

/// Title column: left edge at 1.1% of the width, top near 53% of the height.
/// Same numbers as the Flexbox column in player_hud_window.slint.
std::vector<Frame> layoutTitleColumn(float window_w, float window_h, int count) {
  const float width = std::max(window_w, 1.0f);
  const float height = std::max(window_h, 1.0f);
  const int items = std::max(count, 1);
  const float item_h = std::clamp(height * 0.068f, 36.0f, 72.0f);
  const float item_w = std::max(240.0f, width * 0.2f);
  const float gap = std::max(6.0f, height * 0.012f);
  const float total =
      item_h * static_cast<float>(items) + gap * static_cast<float>(items - 1);
  const float margin = 8.0f;
  const float top = std::max(0.0f, std::min(height * 0.533f, height - total - margin));
  const float x = width * 0.011f;
  std::vector<Frame> frames(static_cast<std::size_t>(items));
  for (int i = 0; i < items; ++i) {
    Frame& frame = frames[static_cast<std::size_t>(i)];
    frame.x = x;
    frame.y = top + (item_h + gap) * static_cast<float>(i);
    frame.w = item_w;
    frame.h = item_h;
  }
  return frames;
}

/// Centered column. The first item can be a title with its own height.
std::vector<Frame> layoutCenteredColumn(float window_w, float window_h, float gap,
                                        const std::vector<std::pair<float, float>>& items) {
  const float width = std::max(window_w, 1.0f);
  const float height = std::max(window_h, 1.0f);
  float total = 0.0f;
  for (const std::pair<float, float>& item : items) {
    total += item.second;
  }
  if (items.size() > 1) {
    total += gap * static_cast<float>(items.size() - 1);
  }
  float y = std::max(0.0f, (height - total) * 0.5f);
  std::vector<Frame> frames;
  frames.reserve(items.size());
  for (const std::pair<float, float>& item : items) {
    Frame frame;
    frame.w = item.first;
    frame.h = item.second;
    frame.x = std::max(0.0f, (width - frame.w) * 0.5f);
    frame.y = y;
    frames.push_back(frame);
    y += frame.h + gap;
  }
  return frames;
}

std::vector<Frame> layoutSettings(float window_w, float window_h, int tab) {
  if (tab < 0 || tab > 3) {
    tab = 0;
  }
  const float width = std::max(window_w, 1.0f);
  const float height = std::max(window_h, 1.0f);
  constexpr float kGap = 10.0f;
  constexpr float kInner = 8.0f;
  std::vector<std::vector<Piece>> rows;
  auto add = [&](std::initializer_list<Piece> pieces) { rows.emplace_back(pieces); };
  add({{HudSettingsSlots::title, 258.0f, 40.0f}});
  add({{HudSettingsSlots::tab_general, 110.0f, 36.0f},
       {HudSettingsSlots::tab_graphics, 110.0f, 36.0f},
       {HudSettingsSlots::tab_sounds, 110.0f, 36.0f},
       {HudSettingsSlots::tab_controls, 110.0f, 36.0f}});
  if (tab == 0) {
    add({{HudSettingsSlots::auto_save, 240.0f, 36.0f}});
  } else if (tab == 1) {
    add({{HudSettingsSlots::window_label, 168.0f, 36.0f},
         {HudSettingsSlots::window_button, 184.0f, 36.0f}});
    add({{HudSettingsSlots::resolution_label, 168.0f, 36.0f},
         {HudSettingsSlots::resolution_button, 184.0f, 36.0f}});
    add({{HudSettingsSlots::shadow_label, 168.0f, 36.0f},
         {HudSettingsSlots::shadow_button, 184.0f, 36.0f}});
    add({{HudSettingsSlots::dof, 240.0f, 36.0f}});
    add({{HudSettingsSlots::aa, 240.0f, 36.0f}});
  } else if (tab == 2) {
    for (int volume = 0; volume < 5; ++volume) {
      const int base = HudSettingsSlots::volume0 + volume * 4;
      add({{base, 90.0f, 36.0f},
           {base + 1, 36.0f, 36.0f},
           {base + 2, 48.0f, 36.0f},
           {base + 3, 36.0f, 36.0f}});
    }
    add({{HudSettingsSlots::bass_cut, 240.0f, 36.0f}});
    add({{HudSettingsSlots::freq_label, 90.0f, 36.0f},
         {HudSettingsSlots::freq_minus, 36.0f, 36.0f},
         {HudSettingsSlots::freq_value, 48.0f, 36.0f},
         {HudSettingsSlots::freq_plus, 36.0f, 36.0f}});
    add({{HudSettingsSlots::mono, 240.0f, 36.0f}});
  } else {
    add({{HudSettingsSlots::move_label, 240.0f, 36.0f}});
    add({{HudSettingsSlots::pause_label, 240.0f, 36.0f}});
    add({{HudSettingsSlots::bark_label, 240.0f, 36.0f}});
    add({{HudSettingsSlots::mouse_label, 190.0f, 36.0f},
         {HudSettingsSlots::mouse_minus, 36.0f, 36.0f},
         {HudSettingsSlots::mouse_value, 48.0f, 36.0f},
         {HudSettingsSlots::mouse_plus, 36.0f, 36.0f}});
  }
  add({{HudSettingsSlots::apply, 240.0f, 36.0f}});
  add({{HudSettingsSlots::back, 240.0f, 36.0f}});

  float total = 0.0f;
  std::vector<float> row_h(rows.size(), 0.0f);
  std::vector<float> row_w(rows.size(), 0.0f);
  for (std::size_t r = 0; r < rows.size(); ++r) {
    for (const Piece& piece : rows[r]) {
      row_h[r] = std::max(row_h[r], piece.h);
      row_w[r] += piece.w;
    }
    if (rows[r].size() > 1) {
      row_w[r] += kInner * static_cast<float>(rows[r].size() - 1);
    }
    total += row_h[r];
  }
  if (rows.size() > 1) {
    total += kGap * static_cast<float>(rows.size() - 1);
  }
  float y = std::max(0.0f, (height - total) * 0.5f);
  std::vector<Frame> frames(static_cast<std::size_t>(HudSettingsSlots::count));
  for (std::size_t r = 0; r < rows.size(); ++r) {
    float x = std::max(0.0f, (width - row_w[r]) * 0.5f);
    for (const Piece& piece : rows[r]) {
      if (piece.slot >= 0 && piece.slot < HudSettingsSlots::count) {
        Frame& frame = frames[static_cast<std::size_t>(piece.slot)];
        frame.x = x;
        frame.y = y + (row_h[r] - piece.h) * 0.5f;
        frame.w = piece.w;
        frame.h = piece.h;
      }
      x += piece.w + kInner;
    }
    y += row_h[r] + kGap;
  }
  return frames;
}

}  // namespace

const char* shellDogWalkFontFileName() { return "chocotini-regular.otf"; }

const char* shellDogWalkFontFamily() { return "Chocotini"; }

std::string resolveProjectUiFontPath(const std::string& project_root,
                                     const std::string& configured_font_file) {
  std::vector<std::filesystem::path> candidates;
  if (!configured_font_file.empty()) {
    const std::filesystem::path configured(configured_font_file);
    if (configured.is_absolute()) {
      candidates.push_back(configured);
    } else if (!project_root.empty()) {
      candidates.push_back(std::filesystem::path(project_root) / configured);
    }
  }
  if (!project_root.empty()) {
    const std::filesystem::path root(project_root);
    candidates.push_back(root / "Resources" / "Fonts" / shellDogWalkFontFileName());
    candidates.push_back(root / "Assets" / "Fonts" / shellDogWalkFontFileName());
    candidates.push_back(root / "Resources" / shellDogWalkFontFileName());
  }
  for (const std::filesystem::path& path : candidates) {
    std::error_code error;
    if (std::filesystem::is_regular_file(path, error)) {
      return path.generic_string();
    }
  }
  return {};
}

std::string shellDogWalkFontPath() { return {}; }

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
  return {kContinue, kNewGame, kSettings, kCredits, kQuit};
}

std::vector<std::string> shellPauseLabels(bool can_save) {
  // Index 0 is the "Paused." label. The rest are buttons.
  return {kPaused,   kContinue, kSaveGame, kLoadGame, kBackToTitle,
          kSettings, can_save ? kSaveAndQuit : kQuit};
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
         std::strcmp(key, "ui_volume") == 0 || std::strcmp(key, "mouse_sensitivity") == 0;
}

std::vector<std::string> shellSettingsLabels(const ShellChromeState& state) {
  std::vector<std::string> labels(static_cast<std::size_t>(HudSettingsSlots::count));
  labels[HudSettingsSlots::title] = kSettings;
  labels[HudSettingsSlots::tab_general] = kGeneral;
  labels[HudSettingsSlots::tab_graphics] = kPicture;
  labels[HudSettingsSlots::tab_sounds] = kSound;
  labels[HudSettingsSlots::tab_controls] = kControls;
  labels[HudSettingsSlots::auto_save] = withState(kAutoSave, state.auto_save);
  labels[HudSettingsSlots::window_label] = kWindowField;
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
  std::snprintf(resolution, sizeof(resolution), "%d x %d", state.resolution_x, state.resolution_y);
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
  // The 3D wordmark is the title, so the flat word stays off that screen.
  view.wordmark_visible = state.wordmark_visible && !view.cover_visible &&
                          state.screen != ShellChromeScreen::title;
  view.wordmark_rising = view.wordmark_visible && state.wordmark_rising;
  const bool playing = state.screen == ShellChromeScreen::gameplay && !state.continue_mask;
  view.bubble = playing ? state.bubble : ShellBubble::none;
  view.bubble_name = shellBubbleName(view.bubble);
  view.subtitle_visible = state.subtitle && playing;
  view.cursor_visible = true;
  view.cursor_walk = state.walked && playing;
  view.system_cursor_hidden = playing;

  if (view.cover_visible || view.continue_mask) {
    return view;
  }

  if (state.screen == ShellChromeScreen::title) {
    const std::vector<std::string> names = shellTitleLabels();
    const std::vector<Frame> frames =
        layoutTitleColumn(window_w, window_h, static_cast<int>(names.size()));
    for (std::size_t i = 0; i < names.size() && i < frames.size(); ++i) {
      const bool enabled = i != 0 || state.continue_enabled;
      addPlaced(view.controls, names[i], enabled, frames[i]);
    }
  } else if (state.screen == ShellChromeScreen::pause) {
    const std::vector<std::string> names = shellPauseLabels(state.can_save);
    std::vector<std::pair<float, float>> sizes;
    sizes.reserve(names.size());
    for (std::size_t i = 0; i < names.size(); ++i) {
      sizes.emplace_back(240.0f, i == 0 ? 40.0f : 36.0f);
    }
    const std::vector<Frame> frames = layoutCenteredColumn(window_w, window_h, 10.0f, sizes);
    for (std::size_t i = 1; i < names.size() && i < frames.size(); ++i) {
      const bool enabled = names[i] != kLoadGame || state.continue_enabled;
      addPlaced(view.controls, names[i], enabled, frames[i]);
    }
  } else if (state.screen == ShellChromeScreen::settings) {
    const std::vector<std::string> names = shellSettingsLabels(state);
    const std::vector<Frame> frames = layoutSettings(window_w, window_h, state.settings_tab);
    for (std::size_t i = 0; i < names.size() && i < frames.size(); ++i) {
      addPlaced(view.controls, names[i], true, frames[i]);
    }
  } else if (state.screen == ShellChromeScreen::credits) {
    Frame card;
    card.w = 480.0f;
    card.h = 120.0f;
    card.x = std::max(0.0f, (std::max(window_w, 1.0f) - card.w) * 0.5f);
    card.y = std::max(0.0f, (std::max(window_h, 1.0f) - card.h) * 0.5f);
    addPlaced(view.controls, kCredits, true, card);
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
        state.screen == ShellChromeScreen::title      ? shellTitleLabels()
        : state.screen == ShellChromeScreen::pause    ? shellPauseLabels(state.can_save)
        : state.screen == ShellChromeScreen::settings ? shellSettingsLabels(state)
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
