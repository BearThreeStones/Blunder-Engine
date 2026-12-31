// Generated from player_hud_window.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct PlayerHudWindowViewModel {
  static constexpr std::size_t k_property_count = 137;
  static constexpr std::size_t k_two_way_count = 19;
  std::string ui_font_family{""};
  float ui_ref_width{3840.0f};
  float ui_ref_height{2160.0f};
  float ui_default_font_size{120.0f};
  float ui_version_font_size{92.0f};
  float ui_credits_title_font_size{240.0f};
  float ui_pause_title_font_size{240.0f};
  float ui_settings_title_font_size{180.0f};
  float ui_settings_label_font_size{96.0f};
  float ui_group_credits_font_size{22.0f};
  float ui_group_credits_scale{1.4f};
  float ui_popup_menu_scale_divisor{2160.0f};
  float ui_menu_left_fraction{0.068f};
  float ui_menu_center_x_fraction{0.0f};
  bool ui_menu_align_center{false};
  float ui_menu_top_fraction{0.4f};
  float ui_menu_separation{25.0f};
  std::uint32_t ui_text_color{0xFF836D48u};
  std::uint32_t ui_hover_color{0xFFF3EADCu};
  std::uint32_t ui_outline_color{0xFF292114u};
  std::uint32_t ui_popup_bg_color{0xFF434343u};
  std::uint32_t ui_pause_scrim_color{0x96C7BFB3u};
  bool ui_has_settings_backdrop{false};
  float ui_settings_backdrop_left_bleed{0.0f};
  bool ui_has_tab_selection{false};
  bool ui_has_tab_cycle{false};
  bool ui_has_checkbox_empty{false};
  bool ui_has_checkbox_checked{false};
  bool ui_has_toggle_on{false};
  bool ui_has_toggle_off{false};
  bool ui_has_slider_base{false};
  bool ui_has_slider_fill{false};
  bool ui_has_slider_handle{false};
  bool ui_has_dropdown_bg{false};
  bool ui_has_dropdown_hover{false};
  bool ui_has_keycap_back{false};
  bool ui_has_keycap_reset{false};
  bool ui_has_controls_diagram{false};
  bool shell_video_active{false};
  bool shell_has_gameplay_cursor_image{false};
  float shell_cursor_angle_rad{0.0f};
  bool shell_settings_from_pause{false};
  bool shell_prompt_0_visible{false};
  float shell_prompt_0_x{0.0f};
  float shell_prompt_0_y{0.0f};
  float shell_prompt_0_size{88.0f};
  bool shell_prompt_1_visible{false};
  float shell_prompt_1_x{0.0f};
  float shell_prompt_1_y{0.0f};
  float shell_prompt_1_size{88.0f};
  bool shell_prompt_2_visible{false};
  float shell_prompt_2_x{0.0f};
  float shell_prompt_2_y{0.0f};
  float shell_prompt_2_size{88.0f};
  bool shell_prompt_3_visible{false};
  float shell_prompt_3_x{0.0f};
  float shell_prompt_3_y{0.0f};
  float shell_prompt_3_size{88.0f};
  int shell_open_option_popup{0};
  bool viewport_image_ready{false};
  bool frame_timing_hud_visible{false};
  int hud_fps{0};
  std::string hud_cpu_text{"0.00"};
  std::string hud_gpu_text{"0.00"};
  int hud_instance_count{0};
  int hud_light_count{0};
  int hud_batch_count{0};
  int hud_draw_count{0};
  bool hud_gpu_unreliable{false};
  bool shell_start_visible{false};
  bool shell_pause_visible{false};
  bool shell_settings_visible{false};
  bool shell_continue_enabled{false};
  bool shell_can_save{false};
  std::string shell_subtitle{""};
  bool shell_subtitle_visible{false};
  float shell_fade{0.0f};
  std::string shell_body{""};
  bool shell_body_visible{false};
  std::string shell_pause_quit_label{"Quit"};
  float shell_cursor_x{0.0f};
  float shell_cursor_y{0.0f};
  int shell_cursor_frame{0};
  bool shell_cursor_visible{true};
  bool shell_cover_visible{false};
  bool shell_wordmark_visible{false};
  float shell_wordmark_rise{0.0f};
  bool shell_bubble_visible{false};
  std::string shell_bubble_text{""};
  int shell_focus{-1};
  std::string tr_title{"Dog Walk"};
  std::string tr_new_game{"New Game"};
  std::string tr_continue{"Continue"};
  std::string tr_settings{"Settings"};
  std::string tr_quit{"Quit"};
  std::string tr_paused{"Paused."};
  std::string tr_resume{"Resume"};
  std::string tr_save{"Save Game"};
  std::string tr_load{"Load Game"};
  std::string tr_quit_to_menu{"Main Menu"};
  std::string tr_save_and_quit{"Save & Quit"};
  std::string tr_window_mode{"Window"};
  std::string tr_resolution{"Resolution"};
  std::string tr_auto_save{"Auto-Save"};
  std::string tr_dof{"Depth of Field"};
  std::string tr_vol_master{"Master"};
  std::string tr_vol_music{"Music"};
  std::string tr_vol_ambience{"Ambience"};
  std::string tr_vol_sfx{"SFX"};
  std::string tr_vol_ui{"UI"};
  std::string tr_apply{"Apply"};
  std::string tr_reset{"Reset"};
  std::string tr_back{"Back"};
  std::string tr_on{"On"};
  std::string tr_off{"Off"};
  std::string tr_window_windowed{"Windowed"};
  std::string tr_window_borderless{"Borderless"};
  std::string tr_window_fullscreen{"Fullscreen"};
  std::string tr_controls_action{"Interact — Left Click"};
  std::string settings_window_mode{"WINDOWED"};
  int settings_resolution_x{1920};
  int settings_resolution_y{1080};
  float settings_master_volume{1.0f};
  float settings_music_volume{1.0f};
  float settings_ambience_volume{1.0f};
  float settings_sfx_volume{1.0f};
  float settings_ui_volume{1.0f};
  int settings_tab{0};
  bool settings_auto_save{true};
  std::string settings_shadow{"DEFAULT"};
  bool settings_dof{true};
  bool settings_ss_aa{true};
  bool settings_bass_cut{false};
  float settings_bass_freq{70.0f};
  bool settings_mono{false};
  float settings_mouse_sensitivity{1.0f};
  float hud_box_height{110.0f};

  bool operator==(const PlayerHudWindowViewModel&) const = default;
};

struct PlayerHudWindowBinding {
  PlayerHudWindowViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, PlayerHudWindowViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const int cur = ui.get_shell_open_option_popup();
      if (!UiBinding::sameScalar(cur, last.shell_open_option_popup)) {
        vm.shell_open_option_popup = cur;
        last.shell_open_option_popup = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_frame_timing_hud_visible();
      if (!UiBinding::sameScalar(cur, last.frame_timing_hud_visible)) {
        vm.frame_timing_hud_visible = cur;
        last.frame_timing_hud_visible = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_settings_window_mode());
      if (!UiBinding::sameScalar(cur, last.settings_window_mode)) {
        vm.settings_window_mode = cur;
        last.settings_window_mode = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_settings_resolution_x();
      if (!UiBinding::sameScalar(cur, last.settings_resolution_x)) {
        vm.settings_resolution_x = cur;
        last.settings_resolution_x = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_settings_resolution_y();
      if (!UiBinding::sameScalar(cur, last.settings_resolution_y)) {
        vm.settings_resolution_y = cur;
        last.settings_resolution_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_settings_master_volume();
      if (!UiBinding::sameScalar(cur, last.settings_master_volume)) {
        vm.settings_master_volume = cur;
        last.settings_master_volume = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_settings_music_volume();
      if (!UiBinding::sameScalar(cur, last.settings_music_volume)) {
        vm.settings_music_volume = cur;
        last.settings_music_volume = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_settings_ambience_volume();
      if (!UiBinding::sameScalar(cur, last.settings_ambience_volume)) {
        vm.settings_ambience_volume = cur;
        last.settings_ambience_volume = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_settings_sfx_volume();
      if (!UiBinding::sameScalar(cur, last.settings_sfx_volume)) {
        vm.settings_sfx_volume = cur;
        last.settings_sfx_volume = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_settings_ui_volume();
      if (!UiBinding::sameScalar(cur, last.settings_ui_volume)) {
        vm.settings_ui_volume = cur;
        last.settings_ui_volume = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_settings_tab();
      if (!UiBinding::sameScalar(cur, last.settings_tab)) {
        vm.settings_tab = cur;
        last.settings_tab = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_settings_auto_save();
      if (!UiBinding::sameScalar(cur, last.settings_auto_save)) {
        vm.settings_auto_save = cur;
        last.settings_auto_save = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_settings_shadow());
      if (!UiBinding::sameScalar(cur, last.settings_shadow)) {
        vm.settings_shadow = cur;
        last.settings_shadow = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_settings_dof();
      if (!UiBinding::sameScalar(cur, last.settings_dof)) {
        vm.settings_dof = cur;
        last.settings_dof = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_settings_ss_aa();
      if (!UiBinding::sameScalar(cur, last.settings_ss_aa)) {
        vm.settings_ss_aa = cur;
        last.settings_ss_aa = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_settings_bass_cut();
      if (!UiBinding::sameScalar(cur, last.settings_bass_cut)) {
        vm.settings_bass_cut = cur;
        last.settings_bass_cut = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_settings_bass_freq();
      if (!UiBinding::sameScalar(cur, last.settings_bass_freq)) {
        vm.settings_bass_freq = cur;
        last.settings_bass_freq = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_settings_mono();
      if (!UiBinding::sameScalar(cur, last.settings_mono)) {
        vm.settings_mono = cur;
        last.settings_mono = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_settings_mouse_sensitivity();
      if (!UiBinding::sameScalar(cur, last.settings_mouse_sensitivity)) {
        vm.settings_mouse_sensitivity = cur;
        last.settings_mouse_sensitivity = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const PlayerHudWindowViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.ui_font_family, last.ui_font_family)) {
      ui.set_ui_font_family(UiBinding::toUiString(vm.ui_font_family));
      last.ui_font_family = vm.ui_font_family;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_ref_width, last.ui_ref_width)) {
      ui.set_ui_ref_width(vm.ui_ref_width);
      last.ui_ref_width = vm.ui_ref_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_ref_height, last.ui_ref_height)) {
      ui.set_ui_ref_height(vm.ui_ref_height);
      last.ui_ref_height = vm.ui_ref_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_default_font_size, last.ui_default_font_size)) {
      ui.set_ui_default_font_size(vm.ui_default_font_size);
      last.ui_default_font_size = vm.ui_default_font_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_version_font_size, last.ui_version_font_size)) {
      ui.set_ui_version_font_size(vm.ui_version_font_size);
      last.ui_version_font_size = vm.ui_version_font_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_credits_title_font_size, last.ui_credits_title_font_size)) {
      ui.set_ui_credits_title_font_size(vm.ui_credits_title_font_size);
      last.ui_credits_title_font_size = vm.ui_credits_title_font_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_pause_title_font_size, last.ui_pause_title_font_size)) {
      ui.set_ui_pause_title_font_size(vm.ui_pause_title_font_size);
      last.ui_pause_title_font_size = vm.ui_pause_title_font_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_settings_title_font_size, last.ui_settings_title_font_size)) {
      ui.set_ui_settings_title_font_size(vm.ui_settings_title_font_size);
      last.ui_settings_title_font_size = vm.ui_settings_title_font_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_settings_label_font_size, last.ui_settings_label_font_size)) {
      ui.set_ui_settings_label_font_size(vm.ui_settings_label_font_size);
      last.ui_settings_label_font_size = vm.ui_settings_label_font_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_group_credits_font_size, last.ui_group_credits_font_size)) {
      ui.set_ui_group_credits_font_size(vm.ui_group_credits_font_size);
      last.ui_group_credits_font_size = vm.ui_group_credits_font_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_group_credits_scale, last.ui_group_credits_scale)) {
      ui.set_ui_group_credits_scale(vm.ui_group_credits_scale);
      last.ui_group_credits_scale = vm.ui_group_credits_scale;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_popup_menu_scale_divisor, last.ui_popup_menu_scale_divisor)) {
      ui.set_ui_popup_menu_scale_divisor(vm.ui_popup_menu_scale_divisor);
      last.ui_popup_menu_scale_divisor = vm.ui_popup_menu_scale_divisor;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_menu_left_fraction, last.ui_menu_left_fraction)) {
      ui.set_ui_menu_left_fraction(vm.ui_menu_left_fraction);
      last.ui_menu_left_fraction = vm.ui_menu_left_fraction;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_menu_center_x_fraction, last.ui_menu_center_x_fraction)) {
      ui.set_ui_menu_center_x_fraction(vm.ui_menu_center_x_fraction);
      last.ui_menu_center_x_fraction = vm.ui_menu_center_x_fraction;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_menu_align_center, last.ui_menu_align_center)) {
      ui.set_ui_menu_align_center(vm.ui_menu_align_center);
      last.ui_menu_align_center = vm.ui_menu_align_center;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_menu_top_fraction, last.ui_menu_top_fraction)) {
      ui.set_ui_menu_top_fraction(vm.ui_menu_top_fraction);
      last.ui_menu_top_fraction = vm.ui_menu_top_fraction;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_menu_separation, last.ui_menu_separation)) {
      ui.set_ui_menu_separation(vm.ui_menu_separation);
      last.ui_menu_separation = vm.ui_menu_separation;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_text_color, last.ui_text_color)) {
      ui.set_ui_text_color(UiBinding::toUiColor(vm.ui_text_color));
      last.ui_text_color = vm.ui_text_color;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_hover_color, last.ui_hover_color)) {
      ui.set_ui_hover_color(UiBinding::toUiColor(vm.ui_hover_color));
      last.ui_hover_color = vm.ui_hover_color;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_outline_color, last.ui_outline_color)) {
      ui.set_ui_outline_color(UiBinding::toUiColor(vm.ui_outline_color));
      last.ui_outline_color = vm.ui_outline_color;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_popup_bg_color, last.ui_popup_bg_color)) {
      ui.set_ui_popup_bg_color(UiBinding::toUiColor(vm.ui_popup_bg_color));
      last.ui_popup_bg_color = vm.ui_popup_bg_color;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_pause_scrim_color, last.ui_pause_scrim_color)) {
      ui.set_ui_pause_scrim_color(UiBinding::toUiColor(vm.ui_pause_scrim_color));
      last.ui_pause_scrim_color = vm.ui_pause_scrim_color;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_settings_backdrop, last.ui_has_settings_backdrop)) {
      ui.set_ui_has_settings_backdrop(vm.ui_has_settings_backdrop);
      last.ui_has_settings_backdrop = vm.ui_has_settings_backdrop;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_settings_backdrop_left_bleed, last.ui_settings_backdrop_left_bleed)) {
      ui.set_ui_settings_backdrop_left_bleed(vm.ui_settings_backdrop_left_bleed);
      last.ui_settings_backdrop_left_bleed = vm.ui_settings_backdrop_left_bleed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_tab_selection, last.ui_has_tab_selection)) {
      ui.set_ui_has_tab_selection(vm.ui_has_tab_selection);
      last.ui_has_tab_selection = vm.ui_has_tab_selection;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_tab_cycle, last.ui_has_tab_cycle)) {
      ui.set_ui_has_tab_cycle(vm.ui_has_tab_cycle);
      last.ui_has_tab_cycle = vm.ui_has_tab_cycle;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_checkbox_empty, last.ui_has_checkbox_empty)) {
      ui.set_ui_has_checkbox_empty(vm.ui_has_checkbox_empty);
      last.ui_has_checkbox_empty = vm.ui_has_checkbox_empty;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_checkbox_checked, last.ui_has_checkbox_checked)) {
      ui.set_ui_has_checkbox_checked(vm.ui_has_checkbox_checked);
      last.ui_has_checkbox_checked = vm.ui_has_checkbox_checked;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_toggle_on, last.ui_has_toggle_on)) {
      ui.set_ui_has_toggle_on(vm.ui_has_toggle_on);
      last.ui_has_toggle_on = vm.ui_has_toggle_on;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_toggle_off, last.ui_has_toggle_off)) {
      ui.set_ui_has_toggle_off(vm.ui_has_toggle_off);
      last.ui_has_toggle_off = vm.ui_has_toggle_off;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_slider_base, last.ui_has_slider_base)) {
      ui.set_ui_has_slider_base(vm.ui_has_slider_base);
      last.ui_has_slider_base = vm.ui_has_slider_base;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_slider_fill, last.ui_has_slider_fill)) {
      ui.set_ui_has_slider_fill(vm.ui_has_slider_fill);
      last.ui_has_slider_fill = vm.ui_has_slider_fill;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_slider_handle, last.ui_has_slider_handle)) {
      ui.set_ui_has_slider_handle(vm.ui_has_slider_handle);
      last.ui_has_slider_handle = vm.ui_has_slider_handle;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_dropdown_bg, last.ui_has_dropdown_bg)) {
      ui.set_ui_has_dropdown_bg(vm.ui_has_dropdown_bg);
      last.ui_has_dropdown_bg = vm.ui_has_dropdown_bg;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_dropdown_hover, last.ui_has_dropdown_hover)) {
      ui.set_ui_has_dropdown_hover(vm.ui_has_dropdown_hover);
      last.ui_has_dropdown_hover = vm.ui_has_dropdown_hover;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_keycap_back, last.ui_has_keycap_back)) {
      ui.set_ui_has_keycap_back(vm.ui_has_keycap_back);
      last.ui_has_keycap_back = vm.ui_has_keycap_back;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_keycap_reset, last.ui_has_keycap_reset)) {
      ui.set_ui_has_keycap_reset(vm.ui_has_keycap_reset);
      last.ui_has_keycap_reset = vm.ui_has_keycap_reset;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.ui_has_controls_diagram, last.ui_has_controls_diagram)) {
      ui.set_ui_has_controls_diagram(vm.ui_has_controls_diagram);
      last.ui_has_controls_diagram = vm.ui_has_controls_diagram;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_video_active, last.shell_video_active)) {
      ui.set_shell_video_active(vm.shell_video_active);
      last.shell_video_active = vm.shell_video_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_has_gameplay_cursor_image, last.shell_has_gameplay_cursor_image)) {
      ui.set_shell_has_gameplay_cursor_image(vm.shell_has_gameplay_cursor_image);
      last.shell_has_gameplay_cursor_image = vm.shell_has_gameplay_cursor_image;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_cursor_angle_rad, last.shell_cursor_angle_rad)) {
      ui.set_shell_cursor_angle_rad(vm.shell_cursor_angle_rad);
      last.shell_cursor_angle_rad = vm.shell_cursor_angle_rad;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_settings_from_pause, last.shell_settings_from_pause)) {
      ui.set_shell_settings_from_pause(vm.shell_settings_from_pause);
      last.shell_settings_from_pause = vm.shell_settings_from_pause;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_0_visible, last.shell_prompt_0_visible)) {
      ui.set_shell_prompt_0_visible(vm.shell_prompt_0_visible);
      last.shell_prompt_0_visible = vm.shell_prompt_0_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_0_x, last.shell_prompt_0_x)) {
      ui.set_shell_prompt_0_x(vm.shell_prompt_0_x);
      last.shell_prompt_0_x = vm.shell_prompt_0_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_0_y, last.shell_prompt_0_y)) {
      ui.set_shell_prompt_0_y(vm.shell_prompt_0_y);
      last.shell_prompt_0_y = vm.shell_prompt_0_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_0_size, last.shell_prompt_0_size)) {
      ui.set_shell_prompt_0_size(vm.shell_prompt_0_size);
      last.shell_prompt_0_size = vm.shell_prompt_0_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_1_visible, last.shell_prompt_1_visible)) {
      ui.set_shell_prompt_1_visible(vm.shell_prompt_1_visible);
      last.shell_prompt_1_visible = vm.shell_prompt_1_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_1_x, last.shell_prompt_1_x)) {
      ui.set_shell_prompt_1_x(vm.shell_prompt_1_x);
      last.shell_prompt_1_x = vm.shell_prompt_1_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_1_y, last.shell_prompt_1_y)) {
      ui.set_shell_prompt_1_y(vm.shell_prompt_1_y);
      last.shell_prompt_1_y = vm.shell_prompt_1_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_1_size, last.shell_prompt_1_size)) {
      ui.set_shell_prompt_1_size(vm.shell_prompt_1_size);
      last.shell_prompt_1_size = vm.shell_prompt_1_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_2_visible, last.shell_prompt_2_visible)) {
      ui.set_shell_prompt_2_visible(vm.shell_prompt_2_visible);
      last.shell_prompt_2_visible = vm.shell_prompt_2_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_2_x, last.shell_prompt_2_x)) {
      ui.set_shell_prompt_2_x(vm.shell_prompt_2_x);
      last.shell_prompt_2_x = vm.shell_prompt_2_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_2_y, last.shell_prompt_2_y)) {
      ui.set_shell_prompt_2_y(vm.shell_prompt_2_y);
      last.shell_prompt_2_y = vm.shell_prompt_2_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_2_size, last.shell_prompt_2_size)) {
      ui.set_shell_prompt_2_size(vm.shell_prompt_2_size);
      last.shell_prompt_2_size = vm.shell_prompt_2_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_3_visible, last.shell_prompt_3_visible)) {
      ui.set_shell_prompt_3_visible(vm.shell_prompt_3_visible);
      last.shell_prompt_3_visible = vm.shell_prompt_3_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_3_x, last.shell_prompt_3_x)) {
      ui.set_shell_prompt_3_x(vm.shell_prompt_3_x);
      last.shell_prompt_3_x = vm.shell_prompt_3_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_3_y, last.shell_prompt_3_y)) {
      ui.set_shell_prompt_3_y(vm.shell_prompt_3_y);
      last.shell_prompt_3_y = vm.shell_prompt_3_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_prompt_3_size, last.shell_prompt_3_size)) {
      ui.set_shell_prompt_3_size(vm.shell_prompt_3_size);
      last.shell_prompt_3_size = vm.shell_prompt_3_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_open_option_popup, last.shell_open_option_popup)) {
      ui.set_shell_open_option_popup(vm.shell_open_option_popup);
      last.shell_open_option_popup = vm.shell_open_option_popup;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.viewport_image_ready, last.viewport_image_ready)) {
      ui.set_viewport_image_ready(vm.viewport_image_ready);
      last.viewport_image_ready = vm.viewport_image_ready;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.frame_timing_hud_visible, last.frame_timing_hud_visible)) {
      ui.set_frame_timing_hud_visible(vm.frame_timing_hud_visible);
      last.frame_timing_hud_visible = vm.frame_timing_hud_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.hud_fps, last.hud_fps)) {
      ui.set_hud_fps(vm.hud_fps);
      last.hud_fps = vm.hud_fps;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.hud_cpu_text, last.hud_cpu_text)) {
      ui.set_hud_cpu_text(UiBinding::toUiString(vm.hud_cpu_text));
      last.hud_cpu_text = vm.hud_cpu_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.hud_gpu_text, last.hud_gpu_text)) {
      ui.set_hud_gpu_text(UiBinding::toUiString(vm.hud_gpu_text));
      last.hud_gpu_text = vm.hud_gpu_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.hud_instance_count, last.hud_instance_count)) {
      ui.set_hud_instance_count(vm.hud_instance_count);
      last.hud_instance_count = vm.hud_instance_count;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.hud_light_count, last.hud_light_count)) {
      ui.set_hud_light_count(vm.hud_light_count);
      last.hud_light_count = vm.hud_light_count;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.hud_batch_count, last.hud_batch_count)) {
      ui.set_hud_batch_count(vm.hud_batch_count);
      last.hud_batch_count = vm.hud_batch_count;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.hud_draw_count, last.hud_draw_count)) {
      ui.set_hud_draw_count(vm.hud_draw_count);
      last.hud_draw_count = vm.hud_draw_count;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.hud_gpu_unreliable, last.hud_gpu_unreliable)) {
      ui.set_hud_gpu_unreliable(vm.hud_gpu_unreliable);
      last.hud_gpu_unreliable = vm.hud_gpu_unreliable;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_start_visible, last.shell_start_visible)) {
      ui.set_shell_start_visible(vm.shell_start_visible);
      last.shell_start_visible = vm.shell_start_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_pause_visible, last.shell_pause_visible)) {
      ui.set_shell_pause_visible(vm.shell_pause_visible);
      last.shell_pause_visible = vm.shell_pause_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_settings_visible, last.shell_settings_visible)) {
      ui.set_shell_settings_visible(vm.shell_settings_visible);
      last.shell_settings_visible = vm.shell_settings_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_continue_enabled, last.shell_continue_enabled)) {
      ui.set_shell_continue_enabled(vm.shell_continue_enabled);
      last.shell_continue_enabled = vm.shell_continue_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_can_save, last.shell_can_save)) {
      ui.set_shell_can_save(vm.shell_can_save);
      last.shell_can_save = vm.shell_can_save;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_subtitle, last.shell_subtitle)) {
      ui.set_shell_subtitle(UiBinding::toUiString(vm.shell_subtitle));
      last.shell_subtitle = vm.shell_subtitle;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_subtitle_visible, last.shell_subtitle_visible)) {
      ui.set_shell_subtitle_visible(vm.shell_subtitle_visible);
      last.shell_subtitle_visible = vm.shell_subtitle_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_fade, last.shell_fade)) {
      ui.set_shell_fade(vm.shell_fade);
      last.shell_fade = vm.shell_fade;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_body, last.shell_body)) {
      ui.set_shell_body(UiBinding::toUiString(vm.shell_body));
      last.shell_body = vm.shell_body;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_body_visible, last.shell_body_visible)) {
      ui.set_shell_body_visible(vm.shell_body_visible);
      last.shell_body_visible = vm.shell_body_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_pause_quit_label, last.shell_pause_quit_label)) {
      ui.set_shell_pause_quit_label(UiBinding::toUiString(vm.shell_pause_quit_label));
      last.shell_pause_quit_label = vm.shell_pause_quit_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_cursor_x, last.shell_cursor_x)) {
      ui.set_shell_cursor_x(vm.shell_cursor_x);
      last.shell_cursor_x = vm.shell_cursor_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_cursor_y, last.shell_cursor_y)) {
      ui.set_shell_cursor_y(vm.shell_cursor_y);
      last.shell_cursor_y = vm.shell_cursor_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_cursor_frame, last.shell_cursor_frame)) {
      ui.set_shell_cursor_frame(vm.shell_cursor_frame);
      last.shell_cursor_frame = vm.shell_cursor_frame;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_cursor_visible, last.shell_cursor_visible)) {
      ui.set_shell_cursor_visible(vm.shell_cursor_visible);
      last.shell_cursor_visible = vm.shell_cursor_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_cover_visible, last.shell_cover_visible)) {
      ui.set_shell_cover_visible(vm.shell_cover_visible);
      last.shell_cover_visible = vm.shell_cover_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_wordmark_visible, last.shell_wordmark_visible)) {
      ui.set_shell_wordmark_visible(vm.shell_wordmark_visible);
      last.shell_wordmark_visible = vm.shell_wordmark_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_wordmark_rise, last.shell_wordmark_rise)) {
      ui.set_shell_wordmark_rise(vm.shell_wordmark_rise);
      last.shell_wordmark_rise = vm.shell_wordmark_rise;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_bubble_visible, last.shell_bubble_visible)) {
      ui.set_shell_bubble_visible(vm.shell_bubble_visible);
      last.shell_bubble_visible = vm.shell_bubble_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_bubble_text, last.shell_bubble_text)) {
      ui.set_shell_bubble_text(UiBinding::toUiString(vm.shell_bubble_text));
      last.shell_bubble_text = vm.shell_bubble_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.shell_focus, last.shell_focus)) {
      ui.set_shell_focus(vm.shell_focus);
      last.shell_focus = vm.shell_focus;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_title, last.tr_title)) {
      ui.set_tr_title(UiBinding::toUiString(vm.tr_title));
      last.tr_title = vm.tr_title;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_new_game, last.tr_new_game)) {
      ui.set_tr_new_game(UiBinding::toUiString(vm.tr_new_game));
      last.tr_new_game = vm.tr_new_game;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_continue, last.tr_continue)) {
      ui.set_tr_continue(UiBinding::toUiString(vm.tr_continue));
      last.tr_continue = vm.tr_continue;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_settings, last.tr_settings)) {
      ui.set_tr_settings(UiBinding::toUiString(vm.tr_settings));
      last.tr_settings = vm.tr_settings;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_quit, last.tr_quit)) {
      ui.set_tr_quit(UiBinding::toUiString(vm.tr_quit));
      last.tr_quit = vm.tr_quit;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_paused, last.tr_paused)) {
      ui.set_tr_paused(UiBinding::toUiString(vm.tr_paused));
      last.tr_paused = vm.tr_paused;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_resume, last.tr_resume)) {
      ui.set_tr_resume(UiBinding::toUiString(vm.tr_resume));
      last.tr_resume = vm.tr_resume;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_save, last.tr_save)) {
      ui.set_tr_save(UiBinding::toUiString(vm.tr_save));
      last.tr_save = vm.tr_save;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_load, last.tr_load)) {
      ui.set_tr_load(UiBinding::toUiString(vm.tr_load));
      last.tr_load = vm.tr_load;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_quit_to_menu, last.tr_quit_to_menu)) {
      ui.set_tr_quit_to_menu(UiBinding::toUiString(vm.tr_quit_to_menu));
      last.tr_quit_to_menu = vm.tr_quit_to_menu;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_save_and_quit, last.tr_save_and_quit)) {
      ui.set_tr_save_and_quit(UiBinding::toUiString(vm.tr_save_and_quit));
      last.tr_save_and_quit = vm.tr_save_and_quit;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_window_mode, last.tr_window_mode)) {
      ui.set_tr_window_mode(UiBinding::toUiString(vm.tr_window_mode));
      last.tr_window_mode = vm.tr_window_mode;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_resolution, last.tr_resolution)) {
      ui.set_tr_resolution(UiBinding::toUiString(vm.tr_resolution));
      last.tr_resolution = vm.tr_resolution;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_auto_save, last.tr_auto_save)) {
      ui.set_tr_auto_save(UiBinding::toUiString(vm.tr_auto_save));
      last.tr_auto_save = vm.tr_auto_save;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_dof, last.tr_dof)) {
      ui.set_tr_dof(UiBinding::toUiString(vm.tr_dof));
      last.tr_dof = vm.tr_dof;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_vol_master, last.tr_vol_master)) {
      ui.set_tr_vol_master(UiBinding::toUiString(vm.tr_vol_master));
      last.tr_vol_master = vm.tr_vol_master;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_vol_music, last.tr_vol_music)) {
      ui.set_tr_vol_music(UiBinding::toUiString(vm.tr_vol_music));
      last.tr_vol_music = vm.tr_vol_music;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_vol_ambience, last.tr_vol_ambience)) {
      ui.set_tr_vol_ambience(UiBinding::toUiString(vm.tr_vol_ambience));
      last.tr_vol_ambience = vm.tr_vol_ambience;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_vol_sfx, last.tr_vol_sfx)) {
      ui.set_tr_vol_sfx(UiBinding::toUiString(vm.tr_vol_sfx));
      last.tr_vol_sfx = vm.tr_vol_sfx;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_vol_ui, last.tr_vol_ui)) {
      ui.set_tr_vol_ui(UiBinding::toUiString(vm.tr_vol_ui));
      last.tr_vol_ui = vm.tr_vol_ui;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_apply, last.tr_apply)) {
      ui.set_tr_apply(UiBinding::toUiString(vm.tr_apply));
      last.tr_apply = vm.tr_apply;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_reset, last.tr_reset)) {
      ui.set_tr_reset(UiBinding::toUiString(vm.tr_reset));
      last.tr_reset = vm.tr_reset;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_back, last.tr_back)) {
      ui.set_tr_back(UiBinding::toUiString(vm.tr_back));
      last.tr_back = vm.tr_back;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_on, last.tr_on)) {
      ui.set_tr_on(UiBinding::toUiString(vm.tr_on));
      last.tr_on = vm.tr_on;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_off, last.tr_off)) {
      ui.set_tr_off(UiBinding::toUiString(vm.tr_off));
      last.tr_off = vm.tr_off;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_window_windowed, last.tr_window_windowed)) {
      ui.set_tr_window_windowed(UiBinding::toUiString(vm.tr_window_windowed));
      last.tr_window_windowed = vm.tr_window_windowed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_window_borderless, last.tr_window_borderless)) {
      ui.set_tr_window_borderless(UiBinding::toUiString(vm.tr_window_borderless));
      last.tr_window_borderless = vm.tr_window_borderless;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_window_fullscreen, last.tr_window_fullscreen)) {
      ui.set_tr_window_fullscreen(UiBinding::toUiString(vm.tr_window_fullscreen));
      last.tr_window_fullscreen = vm.tr_window_fullscreen;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tr_controls_action, last.tr_controls_action)) {
      ui.set_tr_controls_action(UiBinding::toUiString(vm.tr_controls_action));
      last.tr_controls_action = vm.tr_controls_action;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_window_mode, last.settings_window_mode)) {
      ui.set_settings_window_mode(UiBinding::toUiString(vm.settings_window_mode));
      last.settings_window_mode = vm.settings_window_mode;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_resolution_x, last.settings_resolution_x)) {
      ui.set_settings_resolution_x(vm.settings_resolution_x);
      last.settings_resolution_x = vm.settings_resolution_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_resolution_y, last.settings_resolution_y)) {
      ui.set_settings_resolution_y(vm.settings_resolution_y);
      last.settings_resolution_y = vm.settings_resolution_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_master_volume, last.settings_master_volume)) {
      ui.set_settings_master_volume(vm.settings_master_volume);
      last.settings_master_volume = vm.settings_master_volume;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_music_volume, last.settings_music_volume)) {
      ui.set_settings_music_volume(vm.settings_music_volume);
      last.settings_music_volume = vm.settings_music_volume;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_ambience_volume, last.settings_ambience_volume)) {
      ui.set_settings_ambience_volume(vm.settings_ambience_volume);
      last.settings_ambience_volume = vm.settings_ambience_volume;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_sfx_volume, last.settings_sfx_volume)) {
      ui.set_settings_sfx_volume(vm.settings_sfx_volume);
      last.settings_sfx_volume = vm.settings_sfx_volume;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_ui_volume, last.settings_ui_volume)) {
      ui.set_settings_ui_volume(vm.settings_ui_volume);
      last.settings_ui_volume = vm.settings_ui_volume;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_tab, last.settings_tab)) {
      ui.set_settings_tab(vm.settings_tab);
      last.settings_tab = vm.settings_tab;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_auto_save, last.settings_auto_save)) {
      ui.set_settings_auto_save(vm.settings_auto_save);
      last.settings_auto_save = vm.settings_auto_save;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_shadow, last.settings_shadow)) {
      ui.set_settings_shadow(UiBinding::toUiString(vm.settings_shadow));
      last.settings_shadow = vm.settings_shadow;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_dof, last.settings_dof)) {
      ui.set_settings_dof(vm.settings_dof);
      last.settings_dof = vm.settings_dof;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_ss_aa, last.settings_ss_aa)) {
      ui.set_settings_ss_aa(vm.settings_ss_aa);
      last.settings_ss_aa = vm.settings_ss_aa;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_bass_cut, last.settings_bass_cut)) {
      ui.set_settings_bass_cut(vm.settings_bass_cut);
      last.settings_bass_cut = vm.settings_bass_cut;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_bass_freq, last.settings_bass_freq)) {
      ui.set_settings_bass_freq(vm.settings_bass_freq);
      last.settings_bass_freq = vm.settings_bass_freq;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_mono, last.settings_mono)) {
      ui.set_settings_mono(vm.settings_mono);
      last.settings_mono = vm.settings_mono;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_mouse_sensitivity, last.settings_mouse_sensitivity)) {
      ui.set_settings_mouse_sensitivity(vm.settings_mouse_sensitivity);
      last.settings_mouse_sensitivity = vm.settings_mouse_sensitivity;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.hud_box_height, last.hud_box_height)) {
      ui.set_hud_box_height(vm.hud_box_height);
      last.hud_box_height = vm.hud_box_height;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(PlayerHudWindowViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
