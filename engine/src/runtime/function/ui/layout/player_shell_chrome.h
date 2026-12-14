#pragma once

#include "runtime/function/ui/layout/yoga_surfaces.h"

#include <string>
#include <vector>

namespace Blunder {

/// Original player screens, drawn with the current shell. Button enabled bits
/// are inputs from game C#. This is not a new component type.
inline constexpr float kShellCoverSeconds = 8.0f;
inline constexpr float kShellCreditSlideSeconds = 4.3f;
inline constexpr const char* kShellSupportUrl = "https://studio.blender.org/";

enum class ShellChromeScreen {
  cover,
  title,
  pause,
  settings,
  credits,
  gameplay,
};

enum class ShellBubble {
  none = 0,
  branch = 1,
  snowman = 2,
  treat = 3,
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
  bool auto_save{true};
  const char* window_mode{"WINDOWED"};
  const char* shadow{"DEFAULT"};
  bool dof{true};
  bool ss_aa{true};
  bool bass_cut{false};
  bool mono{false};
  int resolution_x{1920};
  int resolution_y{1080};
  ShellBubble bubble{ShellBubble::none};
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
  ShellBubble bubble{ShellBubble::none};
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

std::vector<std::string> shellTitleLabels();
std::vector<std::string> shellPauseLabels(bool can_save);
std::vector<std::string> shellSettingsLabels(const ShellChromeState& state);
const char* shellBubbleName(ShellBubble bubble);
const char* shellDogWalkFontFileName();
const char* shellDogWalkFontFamily();
/// First existing original Dog Walk font file. Empty when this machine has none.
std::string shellDogWalkFontPath();
bool shellSettingAppliesNow(const char* key);
float shellTextWidth(const char* utf8, float font_px);
bool shellLabelFits(const ShellControl& control);

ShellChromeView presentShellChrome(const ShellChromeState& state, float window_w,
                                   float window_h);

}  // namespace Blunder
