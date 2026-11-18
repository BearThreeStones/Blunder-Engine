#pragma once

#include "runtime/function/ui/layout/yoga_layout.h"

#include <vector>

namespace Blunder {

// Indices match editor_window.slint shell-places.
struct EditorShellSlots {
  static constexpr int window = 0;
  static constexpr int app_bar = 1;
  static constexpr int dock_host = 2;
  static constexpr int wordmark = 3;
  static constexpr int word_gap = 4;
  static constexpr int save = 5;
  static constexpr int undo = 6;
  static constexpr int redo = 7;
  static constexpr int save_as = 8;
  static constexpr int spacer_left = 9;
  static constexpr int play_group = 10;
  static constexpr int spacer_right = 11;
  static constexpr int view_button = 12;
  static constexpr int play = 13;
  static constexpr int pause = 14;
  static constexpr int reload = 15;
  static constexpr int stop = 16;
  static constexpr int menu_panel = 17;
  static constexpr int menu_row0 = 18;
  static constexpr int menu_rows = 8;
  static constexpr int count = menu_row0 + menu_rows;
};

// Indices match slint_preview_panel.slint places.
struct PreviewSlots {
  static constexpr int panel = 0;
  static constexpr int list_column = 1;
  static constexpr int rule_left = 2;
  static constexpr int canvas = 3;
  static constexpr int rule_right = 4;
  static constexpr int inspector = 5;
  static constexpr int header = 6;
  static constexpr int rule_after_header = 7;
  static constexpr int file_list = 8;
  static constexpr int rule_after_files = 9;
  static constexpr int hierarchy_label = 10;
  static constexpr int hierarchy_list = 11;
  static constexpr int rule_before_library = 12;
  static constexpr int library = 13;
  static constexpr int header_title = 14;
  static constexpr int header_new = 15;
  static constexpr int header_save = 16;
  static constexpr int inspector_title = 17;
  static constexpr int inspector_rule = 18;
  static constexpr int length_list = 19;
  static constexpr int dialog_card = 20;
  static constexpr int dialog_text = 21;
  static constexpr int dialog_save = 22;
  static constexpr int dialog_discard = 23;
  static constexpr int count = 24;
};

struct HierarchyChromeSlots {
  static constexpr int header = 0;
  static constexpr int tree = 1;
  static constexpr int header_icon = 2;
  static constexpr int header_label = 3;
  static constexpr int count = 4;
};

struct HierarchyRowPlaces {
  float y{0.0f};
  float height{22.0f};
  float chevron_x{0.0f};
  float checkbox_x{0.0f};
  float label_x{0.0f};
  float label_width{0.0f};
  float icon_x{0.0f};
  float icon_stride{18.0f};
  float gutter_stride{18.0f};
};

struct LengthRowPlaces {
  float y{0.0f};
  float height{36.0f};
  float field_x{0.0f};
  float field_y{0.0f};
  float field_width{0.0f};
  float handle_x{0.0f};
  float handle_width{0.0f};
};

struct FrameTimingLayout {
  YogaFrame box{};
  std::vector<YogaFrame> lines;
  std::vector<YogaFrame> passes;
};

struct HudStartSlots {
  static constexpr int title = 0;
  static constexpr int button0 = 1;
  static constexpr int count = 6;
};

struct HudPauseSlots {
  static constexpr int title = 0;
  static constexpr int button0 = 1;
  static constexpr int count = 5;
};

// Indices are the player HUD settings-places slots. Tab content is filled for
// the visible tab only; Apply and Back stay at the end of that column.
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
  static constexpr int count = 44;
};

// Fixed chrome heights shared with editor_theme.slint and DockChromeMetrics.
inline constexpr float k_yoga_app_bar_height = 48.0f;
inline constexpr float k_yoga_dock_chrome = 32.0f;
inline constexpr float k_yoga_pane_min = 120.0f;
inline constexpr float k_yoga_preview_list_width = 200.0f;
inline constexpr float k_yoga_preview_inspector_width = 220.0f;
inline constexpr float k_yoga_row_height = 22.0f;

std::vector<YogaFrame> layoutEditorShell(float window_w, float window_h);
std::vector<YogaFrame> layoutFloatChrome(float width, float height);
std::vector<YogaFrame> layoutPreviewPanel(float panel_w, float panel_h, int library_count);
std::vector<YogaFrame> layoutLibraryRows(int library_count, float width);
std::vector<YogaFrame> layoutStackedRows(int count, float row_height, float width);
std::vector<YogaFrame> layoutHierarchyChrome(float panel_w, float panel_h);
HierarchyRowPlaces layoutHierarchyRow(float row_width, int depth, int icon_count, float y);
std::vector<LengthRowPlaces> layoutLengthRows(float content_width, const std::vector<bool>& plain);
FrameTimingLayout layoutFrameTiming(bool unreliable, int pass_count);
std::vector<YogaFrame> layoutHudSettingsTab(float window_w, float window_h, int tab);
std::vector<YogaFrame> layoutHudStart(float window_w, float window_h);
std::vector<YogaFrame> layoutHudPause(float window_w, float window_h);
std::vector<YogaFrame> layoutHudSettings(float window_w, float window_h);

}  // namespace Blunder
