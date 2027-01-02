#include "runtime/project/project_file.h"

#include <algorithm>
#include <fstream>
#include <system_error>

#include <yaml-cpp/yaml.h>

namespace Blunder {

namespace {

namespace fs = std::filesystem;

fs::path resolveRoot(const fs::path& path) {
  if (path.filename() == k_project_file_name) {
    return path.parent_path();
  }
  return path;
}

fs::path projectFilePath(const fs::path& root) {
  return root / k_project_file_name;
}

bool normalizeRoot(const fs::path& root, fs::path& out_root) {
  std::error_code ec;
  out_root = fs::weakly_canonical(root, ec);
  if (ec) {
    out_root = root;
    ec.clear();
  }
  return !out_root.empty();
}

}  // namespace

bool isProjectDirectory(const fs::path& root) {
  ProjectInfo info;
  return readProjectFile(root, info);
}

bool readProjectFile(const fs::path& path, ProjectInfo& out_info) {
  const fs::path root = resolveRoot(path);
  const fs::path file = projectFilePath(root);
  if (!fs::is_regular_file(file)) {
    return false;
  }

  try {
    const YAML::Node doc = YAML::LoadFile(file.string());
    if (!doc || !doc.IsMap()) {
      return false;
    }
    const YAML::Node name_node = doc["name"];
    if (!name_node || !name_node.IsScalar()) {
      return false;
    }
    const std::string name = name_node.as<std::string>();
    if (name.empty()) {
      return false;
    }

    fs::path normalized;
    if (!normalizeRoot(root, normalized)) {
      return false;
    }
    out_info.name = name.c_str();
    out_info.save_subdir.clear();
    out_info.startup_scene.clear();
    out_info.root = normalized;
    out_info.ui_theme = ProjectUiTheme{};
    out_info.input_settings = ProjectInputSettings{};

    auto read_float = [](const YAML::Node& map, const char* key, float& out) {
      const YAML::Node n = map[key];
      if (n && n.IsScalar()) {
        try {
          out = n.as<float>();
        } catch (const YAML::Exception&) {
        }
      }
    };
    auto read_string = [](const YAML::Node& map, const char* key, eastl::string& out) {
      const YAML::Node n = map[key];
      if (n && n.IsScalar()) {
        try {
          out = n.as<std::string>().c_str();
        } catch (const YAML::Exception&) {
        }
      }
    };
    auto read_bool = [](const YAML::Node& map, const char* key, bool& out) {
      const YAML::Node n = map[key];
      if (n && n.IsScalar()) {
        try {
          out = n.as<bool>();
        } catch (const YAML::Exception&) {
        }
      }
    };
    auto read_int2 = [](const YAML::Node& map, const char* key, int out[2]) {
      const YAML::Node n = map[key];
      if (n && n.IsSequence() && n.size() >= 2) {
        try {
          out[0] = n[0].as<int>();
          out[1] = n[1].as<int>();
        } catch (const YAML::Exception&) {
        }
      }
    };
    auto read_color4 = [](const YAML::Node& map, const char* key, float out[4]) {
      const YAML::Node n = map[key];
      if (n && n.IsSequence() && n.size() >= 3) {
        try {
          out[0] = n[0].as<float>();
          out[1] = n[1].as<float>();
          out[2] = n[2].as<float>();
          out[3] = n.size() >= 4 ? n[3].as<float>() : 1.0f;
        } catch (const YAML::Exception&) {
        }
      }
    };

    read_string(doc, "save_subdir", out_info.save_subdir);
    read_string(doc, "startup_scene", out_info.startup_scene);

    if (const YAML::Node theme = doc["ui_theme"]; theme && theme.IsMap()) {
      read_string(theme, "font_file", out_info.ui_theme.font_file);
      read_string(theme, "font_family", out_info.ui_theme.font_family);
      read_float(theme, "cover_seconds", out_info.ui_theme.cover_seconds);
      read_float(theme, "credit_slide_seconds",
                 out_info.ui_theme.credit_slide_seconds);
      read_string(theme, "support_url", out_info.ui_theme.support_url);
      read_string(theme, "hud_slint_path", out_info.ui_theme.hud_slint_path);
      read_float(theme, "reference_width", out_info.ui_theme.reference_width);
      read_float(theme, "reference_height", out_info.ui_theme.reference_height);
      read_float(theme, "ui_scale", out_info.ui_theme.ui_scale);
      read_float(theme, "default_font_size", out_info.ui_theme.default_font_size);
      read_float(theme, "version_font_size", out_info.ui_theme.version_font_size);
      read_float(theme, "credits_title_font_size",
                 out_info.ui_theme.credits_title_font_size);
      read_float(theme, "pause_title_font_size",
                 out_info.ui_theme.pause_title_font_size);
      read_float(theme, "settings_title_font_size",
                 out_info.ui_theme.settings_title_font_size);
      read_float(theme, "settings_label_font_size",
                 out_info.ui_theme.settings_label_font_size);
      read_float(theme, "group_credits_title_font_size",
                 out_info.ui_theme.group_credits_title_font_size);
      read_float(theme, "group_credits_title_scale",
                 out_info.ui_theme.group_credits_title_scale);
      read_float(theme, "popup_menu_scale_divisor",
                 out_info.ui_theme.popup_menu_scale_divisor);
      read_float(theme, "menu_left_fraction",
                 out_info.ui_theme.menu_left_fraction);
      read_float(theme, "menu_center_x_fraction",
                 out_info.ui_theme.menu_center_x_fraction);
      read_float(theme, "menu_return_center_x_fraction",
                 out_info.ui_theme.menu_return_center_x_fraction);
      read_float(theme, "menu_top_fraction",
                 out_info.ui_theme.menu_top_fraction);
      read_float(theme, "menu_bottom_fraction",
                 out_info.ui_theme.menu_bottom_fraction);
      read_bool(theme, "menu_align_center",
                out_info.ui_theme.menu_align_center);
      read_float(theme, "menu_item_separation",
                 out_info.ui_theme.menu_item_separation);
      read_color4(theme, "text_color", out_info.ui_theme.text_color);
      read_color4(theme, "hover_color", out_info.ui_theme.hover_color);
      read_color4(theme, "pressed_color", out_info.ui_theme.pressed_color);
      read_color4(theme, "outline_color", out_info.ui_theme.outline_color);
      read_float(theme, "outline_size", out_info.ui_theme.outline_size);
      read_color4(theme, "shadow_color", out_info.ui_theme.shadow_color);
      read_color4(theme, "popup_bg_color", out_info.ui_theme.popup_bg_color);
      read_color4(theme, "pause_scrim_color",
                  out_info.ui_theme.pause_scrim_color);
      read_string(theme, "settings_backdrop_texture",
                  out_info.ui_theme.settings_backdrop_texture);
      read_float(theme, "settings_backdrop_left_bleed_fraction",
                 out_info.ui_theme.settings_backdrop_left_bleed_fraction);
      out_info.ui_theme.settings_backdrop_left_bleed_fraction =
          std::clamp(out_info.ui_theme.settings_backdrop_left_bleed_fraction,
                     0.0f, 0.5f);
      read_string(theme, "tab_selection_texture",
                  out_info.ui_theme.tab_selection_texture);
      read_string(theme, "tab_cycle_texture",
                  out_info.ui_theme.tab_cycle_texture);
      read_string(theme, "checkbox_empty_texture",
                  out_info.ui_theme.checkbox_empty_texture);
      read_string(theme, "checkbox_checked_texture",
                  out_info.ui_theme.checkbox_checked_texture);
      read_string(theme, "toggle_on_texture",
                  out_info.ui_theme.toggle_on_texture);
      read_string(theme, "toggle_off_texture",
                  out_info.ui_theme.toggle_off_texture);
      read_string(theme, "slider_base_texture",
                  out_info.ui_theme.slider_base_texture);
      read_string(theme, "slider_filled_texture",
                  out_info.ui_theme.slider_filled_texture);
      read_string(theme, "slider_handle_texture",
                  out_info.ui_theme.slider_handle_texture);
      read_string(theme, "dropdown_bg_texture",
                  out_info.ui_theme.dropdown_bg_texture);
      read_string(theme, "dropdown_hover_texture",
                  out_info.ui_theme.dropdown_hover_texture);
      read_string(theme, "keycap_back_texture",
                  out_info.ui_theme.keycap_back_texture);
      read_string(theme, "keycap_reset_texture",
                  out_info.ui_theme.keycap_reset_texture);
      read_string(theme, "controls_diagram_texture",
                  out_info.ui_theme.controls_diagram_texture);
      read_string(theme, "controls_action_label",
                  out_info.ui_theme.controls_action_label);
      read_string(theme, "controls_action_hint",
                  out_info.ui_theme.controls_action_hint);
      if (const YAML::Node bubbles = theme["bubble_labels"];
          bubbles && bubbles.IsSequence()) {
        for (const YAML::Node& item : bubbles) {
          if (item && item.IsScalar()) {
            try {
              out_info.ui_theme.bubble_labels.push_back(
                  item.as<std::string>().c_str());
            } catch (const YAML::Exception&) {
            }
          }
        }
      }
      read_string(theme, "credits_video", out_info.ui_theme.credits_video);
    }

    if (const YAML::Node input = doc["input_settings"]; input && input.IsMap()) {
      read_string(input, "cursor_mode", out_info.input_settings.cursor_mode);
      read_string(input, "menu_cursor_texture",
                  out_info.input_settings.menu_cursor_texture);
      read_string(input, "gameplay_cursor_texture",
                  out_info.input_settings.gameplay_cursor_texture);
      if (out_info.input_settings.gameplay_cursor_texture.empty()) {
        read_string(input, "game_cursor_texture",
                    out_info.input_settings.gameplay_cursor_texture);
      }
      read_int2(input, "menu_cursor_hotspot",
                out_info.input_settings.menu_cursor_hotspot);
      read_float(input, "cursor_size_px",
                 out_info.input_settings.cursor_size_px);
      read_float(input, "virtual_stick_inner_deadzone",
                 out_info.input_settings.virtual_stick_inner_deadzone);
      read_float(input, "virtual_stick_outer_deadzone",
                 out_info.input_settings.virtual_stick_outer_deadzone);
      read_float(input, "mouse_sensitivity",
                 out_info.input_settings.mouse_sensitivity);
      read_float(input, "pan_smoothing",
                 out_info.input_settings.pan_smoothing);
    }
    return true;
  } catch (const YAML::Exception&) {
    return false;
  }
}

bool writeProjectFile(const fs::path& root, const eastl::string& name) {
  ProjectInfo info;
  info.root = root;
  info.name = name;
  return writeProjectInfo(info);
}

bool writeProjectInfo(const ProjectInfo& info) {
  if (info.name.empty()) {
    return false;
  }

  std::error_code ec;
  fs::create_directories(info.root, ec);
  if (ec) {
    return false;
  }

  auto emit_color4 = [](YAML::Emitter& em, const char* key, const float c[4]) {
    em << YAML::Key << key << YAML::Value << YAML::Flow << YAML::BeginSeq
       << c[0] << c[1] << c[2] << c[3] << YAML::EndSeq;
  };

  YAML::Emitter emitter;
  emitter << YAML::BeginMap;
  emitter << YAML::Key << "name" << YAML::Value << info.name.c_str();
  if (!info.save_subdir.empty()) {
    emitter << YAML::Key << "save_subdir" << YAML::Value
            << info.save_subdir.c_str();
  }
  if (!info.startup_scene.empty()) {
    emitter << YAML::Key << "startup_scene" << YAML::Value
            << info.startup_scene.c_str();
  }
  const bool has_ui_theme = !info.ui_theme.font_file.empty() ||
                            !info.ui_theme.font_family.empty() ||
                            info.ui_theme.cover_seconds >= 0.0f ||
                            info.ui_theme.credit_slide_seconds >= 0.0f ||
                            !info.ui_theme.support_url.empty() ||
                            !info.ui_theme.hud_slint_path.empty() ||
                            !info.ui_theme.controls_action_label.empty() ||
                            !info.ui_theme.controls_action_hint.empty() ||
                            !info.ui_theme.bubble_labels.empty();
  if (has_ui_theme) {
    emitter << YAML::Key << "ui_theme" << YAML::Value << YAML::BeginMap;
    if (!info.ui_theme.font_file.empty()) {
      emitter << YAML::Key << "font_file" << YAML::Value
              << info.ui_theme.font_file.c_str();
    }
    if (!info.ui_theme.font_family.empty()) {
      emitter << YAML::Key << "font_family" << YAML::Value
              << info.ui_theme.font_family.c_str();
    }
    if (info.ui_theme.cover_seconds >= 0.0f) {
      emitter << YAML::Key << "cover_seconds" << YAML::Value
              << info.ui_theme.cover_seconds;
    }
    if (info.ui_theme.credit_slide_seconds >= 0.0f) {
      emitter << YAML::Key << "credit_slide_seconds" << YAML::Value
              << info.ui_theme.credit_slide_seconds;
    }
    if (!info.ui_theme.support_url.empty()) {
      emitter << YAML::Key << "support_url" << YAML::Value
              << info.ui_theme.support_url.c_str();
    }
    if (!info.ui_theme.hud_slint_path.empty()) {
      emitter << YAML::Key << "hud_slint_path" << YAML::Value
              << info.ui_theme.hud_slint_path.c_str();
    }
    emitter << YAML::Key << "reference_width" << YAML::Value
            << info.ui_theme.reference_width;
    emitter << YAML::Key << "reference_height" << YAML::Value
            << info.ui_theme.reference_height;
    emitter << YAML::Key << "ui_scale" << YAML::Value << info.ui_theme.ui_scale;
    emitter << YAML::Key << "default_font_size" << YAML::Value
            << info.ui_theme.default_font_size;
    emitter << YAML::Key << "version_font_size" << YAML::Value
            << info.ui_theme.version_font_size;
    emitter << YAML::Key << "credits_title_font_size" << YAML::Value
            << info.ui_theme.credits_title_font_size;
    emitter << YAML::Key << "pause_title_font_size" << YAML::Value
            << info.ui_theme.pause_title_font_size;
    emitter << YAML::Key << "settings_title_font_size" << YAML::Value
            << info.ui_theme.settings_title_font_size;
    emitter << YAML::Key << "settings_label_font_size" << YAML::Value
            << info.ui_theme.settings_label_font_size;
    emitter << YAML::Key << "group_credits_title_font_size" << YAML::Value
            << info.ui_theme.group_credits_title_font_size;
    emitter << YAML::Key << "group_credits_title_scale" << YAML::Value
            << info.ui_theme.group_credits_title_scale;
    emitter << YAML::Key << "popup_menu_scale_divisor" << YAML::Value
            << info.ui_theme.popup_menu_scale_divisor;
    emitter << YAML::Key << "menu_left_fraction" << YAML::Value
            << info.ui_theme.menu_left_fraction;
    emitter << YAML::Key << "menu_center_x_fraction" << YAML::Value
            << info.ui_theme.menu_center_x_fraction;
    if (info.ui_theme.menu_return_center_x_fraction > 0.0f) {
      emitter << YAML::Key << "menu_return_center_x_fraction" << YAML::Value
              << info.ui_theme.menu_return_center_x_fraction;
    }
    emitter << YAML::Key << "menu_top_fraction" << YAML::Value
            << info.ui_theme.menu_top_fraction;
    emitter << YAML::Key << "menu_bottom_fraction" << YAML::Value
            << info.ui_theme.menu_bottom_fraction;
    emitter << YAML::Key << "menu_align_center" << YAML::Value
            << info.ui_theme.menu_align_center;
    emitter << YAML::Key << "menu_item_separation" << YAML::Value
            << info.ui_theme.menu_item_separation;
    emit_color4(emitter, "text_color", info.ui_theme.text_color);
    emit_color4(emitter, "hover_color", info.ui_theme.hover_color);
    emit_color4(emitter, "pressed_color", info.ui_theme.pressed_color);
    emit_color4(emitter, "outline_color", info.ui_theme.outline_color);
    emitter << YAML::Key << "outline_size" << YAML::Value
            << info.ui_theme.outline_size;
    emit_color4(emitter, "shadow_color", info.ui_theme.shadow_color);
    emit_color4(emitter, "popup_bg_color", info.ui_theme.popup_bg_color);
    emit_color4(emitter, "pause_scrim_color",
                info.ui_theme.pause_scrim_color);
    auto emit_opt_str = [&](const char* key, const eastl::string& v) {
      if (!v.empty()) {
        emitter << YAML::Key << key << YAML::Value << v.c_str();
      }
    };
    emit_opt_str("settings_backdrop_texture",
                 info.ui_theme.settings_backdrop_texture);
    if (info.ui_theme.settings_backdrop_left_bleed_fraction > 0.0f) {
      emitter << YAML::Key << "settings_backdrop_left_bleed_fraction"
              << YAML::Value
              << std::clamp(info.ui_theme.settings_backdrop_left_bleed_fraction,
                            0.0f, 0.5f);
    }
    emit_opt_str("tab_selection_texture", info.ui_theme.tab_selection_texture);
    emit_opt_str("tab_cycle_texture", info.ui_theme.tab_cycle_texture);
    emit_opt_str("checkbox_empty_texture",
                 info.ui_theme.checkbox_empty_texture);
    emit_opt_str("checkbox_checked_texture",
                 info.ui_theme.checkbox_checked_texture);
    emit_opt_str("toggle_on_texture", info.ui_theme.toggle_on_texture);
    emit_opt_str("toggle_off_texture", info.ui_theme.toggle_off_texture);
    emit_opt_str("slider_base_texture", info.ui_theme.slider_base_texture);
    emit_opt_str("slider_filled_texture", info.ui_theme.slider_filled_texture);
    emit_opt_str("slider_handle_texture", info.ui_theme.slider_handle_texture);
    emit_opt_str("dropdown_bg_texture", info.ui_theme.dropdown_bg_texture);
    emit_opt_str("dropdown_hover_texture",
                 info.ui_theme.dropdown_hover_texture);
    emit_opt_str("keycap_back_texture", info.ui_theme.keycap_back_texture);
    emit_opt_str("keycap_reset_texture", info.ui_theme.keycap_reset_texture);
    emit_opt_str("controls_diagram_texture",
                 info.ui_theme.controls_diagram_texture);
    emit_opt_str("controls_action_label",
                 info.ui_theme.controls_action_label);
    emit_opt_str("controls_action_hint",
                 info.ui_theme.controls_action_hint);
    if (!info.ui_theme.bubble_labels.empty()) {
      emitter << YAML::Key << "bubble_labels" << YAML::Value << YAML::Flow
              << YAML::BeginSeq;
      for (const eastl::string& label : info.ui_theme.bubble_labels) {
        emitter << label.c_str();
      }
      emitter << YAML::EndSeq;
    }
    emit_opt_str("credits_video", info.ui_theme.credits_video);
    emitter << YAML::EndMap;
  }
  emitter << YAML::Key << "input_settings" << YAML::Value << YAML::BeginMap;
  emitter << YAML::Key << "cursor_mode" << YAML::Value
          << (info.input_settings.cursor_mode.empty()
                  ? "follow_mouse"
                  : info.input_settings.cursor_mode.c_str());
  if (!info.input_settings.menu_cursor_texture.empty()) {
    emitter << YAML::Key << "menu_cursor_texture" << YAML::Value
            << info.input_settings.menu_cursor_texture.c_str();
  }
  if (!info.input_settings.gameplay_cursor_texture.empty()) {
    emitter << YAML::Key << "gameplay_cursor_texture" << YAML::Value
            << info.input_settings.gameplay_cursor_texture.c_str();
  }
  emitter << YAML::Key << "menu_cursor_hotspot" << YAML::Value << YAML::Flow
          << YAML::BeginSeq << info.input_settings.menu_cursor_hotspot[0]
          << info.input_settings.menu_cursor_hotspot[1] << YAML::EndSeq;
  emitter << YAML::Key << "cursor_size_px" << YAML::Value
          << info.input_settings.cursor_size_px;
  emitter << YAML::Key << "virtual_stick_inner_deadzone" << YAML::Value
          << info.input_settings.virtual_stick_inner_deadzone;
  emitter << YAML::Key << "virtual_stick_outer_deadzone" << YAML::Value
          << info.input_settings.virtual_stick_outer_deadzone;
  emitter << YAML::Key << "mouse_sensitivity" << YAML::Value
          << info.input_settings.mouse_sensitivity;
  emitter << YAML::Key << "pan_smoothing" << YAML::Value
          << info.input_settings.pan_smoothing;
  emitter << YAML::EndMap;
  emitter << YAML::EndMap;
  if (!emitter.good()) {
    return false;
  }

  const fs::path file = projectFilePath(info.root);
  std::ofstream stream(file, std::ios::trunc);
  if (!stream) {
    return false;
  }
  stream << emitter.c_str() << '\n';
  return static_cast<bool>(stream);
}

}  // namespace Blunder
