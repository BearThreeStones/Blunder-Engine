#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include <filesystem>

namespace Blunder {

inline constexpr const char* k_project_file_name = "project.blunder";

/// Project-level generic UI theme configuration (font, typography scale, colors, menu layout).
struct ProjectUiTheme {
  eastl::string font_file;
  eastl::string font_family;
  /// Cover duration in seconds. Negative means unset (uses kShellCoverSeconds).
  float cover_seconds{-1.0f};
  /// Credit slide duration in seconds. Negative means unset (uses kShellCreditSlideSeconds).
  float credit_slide_seconds{-1.0f};
  /// Optional external support URL opened/noted from the shell. Empty means unset.
  eastl::string support_url;
  /// Optional project-relative `.slint` HUD entry path. Empty falls back to PlayerHudWindow.
  eastl::string hud_slint_path;
  float reference_width{3840.0f};
  float reference_height{2160.0f};
  float ui_scale{0.5f};
  float default_font_size{120.0f};
  float version_font_size{92.0f};
  float credits_title_font_size{240.0f};
  float pause_title_font_size{240.0f};
  float settings_title_font_size{180.0f};
  float settings_label_font_size{96.0f};
  float group_credits_title_font_size{22.0f};
  float group_credits_title_scale{1.4f};
  float popup_menu_scale_divisor{2160.0f};
  float menu_left_fraction{0.011f};
  float menu_center_x_fraction{0.0f};
  float menu_return_center_x_fraction{0.0f};
  float menu_top_fraction{0.533f};
  float menu_bottom_fraction{0.85f};
  bool menu_align_center{false};
  float menu_item_separation{18.0f};
  float text_color[4]{0.5139f, 0.4275f, 0.2824f, 1.0f};
  float hover_color[4]{0.9515f, 0.9170f, 0.8614f, 1.0f};
  float pressed_color[4]{0.9515f, 0.9170f, 0.8614f, 1.0f};
  float outline_color[4]{0.16f, 0.1301f, 0.0784f, 1.0f};
  float outline_size{0.0f};
  float shadow_color[4]{0.0f, 0.0f, 0.0f, 0.2353f};
  float popup_bg_color[4]{0.2627f, 0.2627f, 0.2627f, 1.0f};
  float pause_scrim_color[4]{0.78f, 0.7488f, 0.702f, 0.5882f};
  // Optional project-configured UI skin textures and cutscene/credits video.
  eastl::string settings_backdrop_texture;
  float settings_backdrop_left_bleed_fraction{0.0f};
  eastl::string tab_selection_texture;
  eastl::string tab_cycle_texture;
  eastl::string checkbox_empty_texture;
  eastl::string checkbox_checked_texture;
  eastl::string toggle_on_texture;
  eastl::string toggle_off_texture;
  eastl::string slider_base_texture;
  eastl::string slider_filled_texture;
  eastl::string slider_handle_texture;
  eastl::string dropdown_bg_texture;
  eastl::string dropdown_hover_texture;
  eastl::string keycap_back_texture;
  eastl::string keycap_reset_texture;
  eastl::string controls_diagram_texture;
  eastl::string controls_action_label;
  eastl::string controls_action_hint;
  eastl::vector<eastl::string> bubble_labels;
  eastl::string credits_video;
};

/// Project-level generic input and cursor mapping configuration.
/// Never enables clip-cursor or relative mouse mode.
struct ProjectInputSettings {
  /// "system" | "follow_mouse" | "virtual_stick" | "hidden"
  eastl::string cursor_mode{"follow_mouse"};
  eastl::string menu_cursor_texture;
  eastl::string gameplay_cursor_texture;
  int menu_cursor_hotspot[2]{0, 0};
  float cursor_size_px{0.0f};
  float virtual_stick_inner_deadzone{0.08f};
  float virtual_stick_outer_deadzone{0.75f};
  float mouse_sensitivity{1.0f};
  float pan_smoothing{5.0f};
};

struct ProjectInfo {
  eastl::string name;
  /// Optional subdirectory under `%LOCALAPPDATA%/Blunder/`. Empty falls back to `name`.
  eastl::string save_subdir;
  /// Optional default startup scene virtual path (e.g. "assets/Scenes/main.scene.asset").
  eastl::string startup_scene;
  std::filesystem::path root;
  ProjectUiTheme ui_theme{};
  ProjectInputSettings input_settings{};
};

/// True when `root` contains a readable Project File.
BLUNDER_CORE_API bool isProjectDirectory(const std::filesystem::path& root);

/// `path` may be the Project root or the `project.blunder` file itself.
BLUNDER_CORE_API bool readProjectFile(const std::filesystem::path& path, ProjectInfo& out_info);

BLUNDER_CORE_API bool writeProjectFile(const std::filesystem::path& root,
                      const eastl::string& name);

BLUNDER_CORE_API bool writeProjectInfo(const ProjectInfo& info);

}  // namespace Blunder
