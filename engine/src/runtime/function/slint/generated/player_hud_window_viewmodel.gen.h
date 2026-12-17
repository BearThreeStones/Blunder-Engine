// Generated from player_hud_window.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct PlayerHudWindowViewModel {
  static constexpr std::size_t k_property_count = 55;
  static constexpr std::size_t k_two_way_count = 11;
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
  std::string shell_subtitle{""};
  bool shell_subtitle_visible{false};
  float shell_cursor_x{0.0f};
  float shell_cursor_y{0.0f};
  int shell_cursor_frame{0};
  std::string tr_title{"Dog Walk"};
  std::string tr_new_game{"New Game"};
  std::string tr_continue{"Continue"};
  std::string tr_settings{"Settings"};
  std::string tr_quit{"Quit"};
  std::string tr_paused{"Paused"};
  std::string tr_resume{"Resume"};
  std::string tr_save{"Save"};
  std::string tr_load{"Load"};
  std::string tr_quit_to_menu{"Quit to Menu"};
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
  std::string settings_window_mode{"WINDOWED"};
  int settings_resolution_x{1920};
  int settings_resolution_y{1080};
  bool settings_auto_save{true};
  bool settings_dof_enabled{true};
  float settings_master_volume{1.0f};
  float settings_music_volume{1.0f};
  float settings_ambience_volume{1.0f};
  float settings_sfx_volume{1.0f};
  float settings_ui_volume{1.0f};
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
      const bool cur = ui.get_settings_auto_save();
      if (!UiBinding::sameScalar(cur, last.settings_auto_save)) {
        vm.settings_auto_save = cur;
        last.settings_auto_save = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_settings_dof_enabled();
      if (!UiBinding::sameScalar(cur, last.settings_dof_enabled)) {
        vm.settings_dof_enabled = cur;
        last.settings_dof_enabled = cur;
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
    return changed;
  }

  template <typename Ui>
  bool push(const PlayerHudWindowViewModel& vm, Ui& ui) {
    bool changed = false;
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
    if (!initialized || !UiBinding::sameScalar(vm.settings_auto_save, last.settings_auto_save)) {
      ui.set_settings_auto_save(vm.settings_auto_save);
      last.settings_auto_save = vm.settings_auto_save;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.settings_dof_enabled, last.settings_dof_enabled)) {
      ui.set_settings_dof_enabled(vm.settings_dof_enabled);
      last.settings_dof_enabled = vm.settings_dof_enabled;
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
