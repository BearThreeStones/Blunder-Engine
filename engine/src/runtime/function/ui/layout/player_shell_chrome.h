#pragma once

#include "runtime/core/base/core_export.h"

#include <string>
#include <vector>

namespace Blunder {

/// Original player screens. Slint Flexbox places the columns. This records the
/// names, which buttons are enabled, and where that column sits, so a 960x640
/// window still keeps every label inside the frame. Button enabled bits come
/// from game C#. This is not a new component type.
inline constexpr float kShellCoverSeconds = 0.0f;
inline constexpr float kShellCreditSlideSeconds = 4.0f;
inline constexpr const char* kShellSupportUrl = "";

enum class ShellChromeScreen {
  cover,
  title,
  pause,
  settings,
  credits,
  gameplay,
};

inline constexpr int kShellBubbleNone = 0;

/// Indices shared with the settings column. A hidden tab's slots stay empty.
struct HudSettingsSlots {
  static constexpr int title = 0;
  static constexpr int tab_general = 1;
  static constexpr int tab_graphics = 2;
  static constexpr int tab_sounds = 3;
  static constexpr int tab_controls = 4;
  static constexpr int auto_save = 5;
  static constexpr int window_label = 6;
  static constexpr int window_button = 7;
  static constexpr int shadow_label = 8;
  static constexpr int shadow_button = 9;
  static constexpr int dof = 10;
  static constexpr int aa = 11;
  static constexpr int volume0 = 12;
  static constexpr int bass_cut = 32;
  static constexpr int freq_label = 33;
  static constexpr int freq_minus = 34;
  static constexpr int freq_value = 35;
  static constexpr int freq_plus = 36;
  static constexpr int mono = 37;
  static constexpr int mouse_label = 38;
  static constexpr int mouse_minus = 39;
  static constexpr int mouse_value = 40;
  static constexpr int mouse_plus = 41;
  static constexpr int apply = 42;
  static constexpr int back = 43;
  static constexpr int resolution_label = 44;
  static constexpr int resolution_button = 45;
  static constexpr int move_label = 46;
  static constexpr int pause_label = 47;
  static constexpr int action_label = 48;
  static constexpr int count = 49;
};

struct ShellChromeState {
  ShellChromeScreen screen{ShellChromeScreen::cover};
  int settings_tab{0};
  bool continue_enabled{false};
  bool can_save{false};
  bool walked{false};
  bool subtitle{false};
  bool wordmark_visible{false};
  bool wordmark_rising{false};
  bool return_focus_settings{false};
  bool continue_mask{false};
  float cover_age{0.0f};
  /// Negative means unset (uses kShellCoverSeconds).
  float cover_seconds{-1.0f};
  /// Negative means unset (uses kShellCreditSlideSeconds).
  float credit_slide_seconds{-1.0f};
  bool auto_save{true};
  const char* window_mode{"WINDOWED"};
  const char* shadow{"DEFAULT"};
  bool dof{true};
  bool ss_aa{true};
  bool bass_cut{false};
  bool mono{false};
  int resolution_x{1920};
  int resolution_y{1080};
  int bubble_slot{kShellBubbleNone};
  const std::vector<std::string>* bubble_labels{nullptr};
  const char* action_label{nullptr};
};

struct ShellControl {
  std::string name;
  bool enabled{true};
  bool focused{false};
  float x{0.0f};
  float y{0.0f};
  float w{0.0f};
  float h{0.0f};
};

struct ShellChromeView {
  std::vector<ShellControl> controls;
  bool cover_visible{false};
  float cover_seconds{kShellCoverSeconds};
  bool wordmark_visible{false};
  bool wordmark_rising{false};
  int bubble_slot{kShellBubbleNone};
  std::string bubble_name;
  bool subtitle_visible{false};
  bool cursor_visible{false};
  bool cursor_walk{false};
  bool system_cursor_hidden{false};
  bool continue_mask{false};
  bool paper{true};
  bool credits_video{false};
  float credit_slide_seconds{kShellCreditSlideSeconds};
  std::string focus_name;
  int focus_slot{-1};
};

BLUNDER_CORE_API std::vector<std::string> shellTitleLabels();
BLUNDER_CORE_API std::vector<std::string> shellPauseLabels(bool can_save);
BLUNDER_CORE_API std::vector<std::string> shellSettingsLabels(const ShellChromeState& state);
BLUNDER_CORE_API std::string shellBubbleLabel(
    int slot, const std::vector<std::string>* configured_labels);
/// Resolve a project-relative UI font file (or project-local fallback).
/// Never probes hardcoded external machine paths.
BLUNDER_CORE_API std::string resolveProjectUiFontPath(const std::string& project_root,
                                     const std::string& configured_font_file);
/// Resolve a project-configured UI font family (empty when unset).
BLUNDER_CORE_API std::string resolveProjectUiFontFamily(
    const std::string& configured_font_family);
BLUNDER_CORE_API bool shellSettingAppliesNow(const char* key);
BLUNDER_CORE_API float shellTextWidth(const char* utf8, float font_px);
BLUNDER_CORE_API bool shellLabelFits(const ShellControl& control);

BLUNDER_CORE_API ShellChromeView presentShellChrome(const ShellChromeState& state, float window_w,
                                   float window_h);

}  // namespace Blunder
