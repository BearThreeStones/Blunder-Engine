// Generated from animation_window_panel.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct AnimationWindowPanelViewModel {
  static constexpr std::size_t k_property_count = 41;
  static constexpr std::size_t k_two_way_count = 10;
  bool bound{false};
  bool playing{false};
  bool paused{false};
  bool pause_enabled{false};
  bool stop_enabled{false};
  bool looping{false};
  float time_scale{1.0f};
  float playhead{0.0f};
  float clip_length{1.0f};
  std::string clip_name{""};
  std::string clock_text{""};
  std::string fire_target{""};
  bool in_cine{false};
  bool input_suppressed{false};
  std::string time_scale_text{"1.00"};
  std::string anatomy_filter{""};
  bool clip_open{false};
  bool clip_read_only{false};
  std::string clip_read_only_reason{""};
  bool clip_dirty{false};
  bool clip_can_undo{false};
  bool clip_can_redo{false};
  bool clip_can_save{false};
  bool clip_can_duplicate{false};
  std::string clip_undo_label{""};
  std::string clip_redo_label{""};
  bool clip_snap_enabled{true};
  int clip_snap_fps{30};
  int inspector_kind{0};
  std::string inspector_header{""};
  int inspector_channel{0};
  int inspector_interp{1};
  std::string inspector_time_text{""};
  std::string inspector_x_text{""};
  std::string inspector_y_text{""};
  std::string inspector_z_text{""};
  std::string inspector_w_text{""};
  bool inspector_rot_euler{true};
  std::string inspector_method_name{""};
  std::string inspector_method_args{""};
  bool inspector_method_args_over_cap{false};

  bool operator==(const AnimationWindowPanelViewModel&) const = default;
};

struct AnimationWindowPanelBinding {
  AnimationWindowPanelViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, AnimationWindowPanelViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const float cur = ui.get_time_scale();
      if (!UiBinding::sameScalar(cur, last.time_scale)) {
        vm.time_scale = cur;
        last.time_scale = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_fire_target());
      if (!UiBinding::sameScalar(cur, last.fire_target)) {
        vm.fire_target = cur;
        last.fire_target = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_anatomy_filter());
      if (!UiBinding::sameScalar(cur, last.anatomy_filter)) {
        vm.anatomy_filter = cur;
        last.anatomy_filter = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_time_text());
      if (!UiBinding::sameScalar(cur, last.inspector_time_text)) {
        vm.inspector_time_text = cur;
        last.inspector_time_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_x_text());
      if (!UiBinding::sameScalar(cur, last.inspector_x_text)) {
        vm.inspector_x_text = cur;
        last.inspector_x_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_y_text());
      if (!UiBinding::sameScalar(cur, last.inspector_y_text)) {
        vm.inspector_y_text = cur;
        last.inspector_y_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_z_text());
      if (!UiBinding::sameScalar(cur, last.inspector_z_text)) {
        vm.inspector_z_text = cur;
        last.inspector_z_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_w_text());
      if (!UiBinding::sameScalar(cur, last.inspector_w_text)) {
        vm.inspector_w_text = cur;
        last.inspector_w_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_method_name());
      if (!UiBinding::sameScalar(cur, last.inspector_method_name)) {
        vm.inspector_method_name = cur;
        last.inspector_method_name = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_method_args());
      if (!UiBinding::sameScalar(cur, last.inspector_method_args)) {
        vm.inspector_method_args = cur;
        last.inspector_method_args = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const AnimationWindowPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.bound, last.bound)) {
      ui.set_bound(vm.bound);
      last.bound = vm.bound;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.playing, last.playing)) {
      ui.set_playing(vm.playing);
      last.playing = vm.playing;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.paused, last.paused)) {
      ui.set_paused(vm.paused);
      last.paused = vm.paused;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.pause_enabled, last.pause_enabled)) {
      ui.set_pause_enabled(vm.pause_enabled);
      last.pause_enabled = vm.pause_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.stop_enabled, last.stop_enabled)) {
      ui.set_stop_enabled(vm.stop_enabled);
      last.stop_enabled = vm.stop_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.looping, last.looping)) {
      ui.set_looping(vm.looping);
      last.looping = vm.looping;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.time_scale, last.time_scale)) {
      ui.set_time_scale(vm.time_scale);
      last.time_scale = vm.time_scale;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.playhead, last.playhead)) {
      ui.set_playhead(vm.playhead);
      last.playhead = vm.playhead;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_length, last.clip_length)) {
      ui.set_clip_length(vm.clip_length);
      last.clip_length = vm.clip_length;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_name, last.clip_name)) {
      ui.set_clip_name(UiBinding::toUiString(vm.clip_name));
      last.clip_name = vm.clip_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clock_text, last.clock_text)) {
      ui.set_clock_text(UiBinding::toUiString(vm.clock_text));
      last.clock_text = vm.clock_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fire_target, last.fire_target)) {
      ui.set_fire_target(UiBinding::toUiString(vm.fire_target));
      last.fire_target = vm.fire_target;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.in_cine, last.in_cine)) {
      ui.set_in_cine(vm.in_cine);
      last.in_cine = vm.in_cine;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.input_suppressed, last.input_suppressed)) {
      ui.set_input_suppressed(vm.input_suppressed);
      last.input_suppressed = vm.input_suppressed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.time_scale_text, last.time_scale_text)) {
      ui.set_time_scale_text(UiBinding::toUiString(vm.time_scale_text));
      last.time_scale_text = vm.time_scale_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anatomy_filter, last.anatomy_filter)) {
      ui.set_anatomy_filter(UiBinding::toUiString(vm.anatomy_filter));
      last.anatomy_filter = vm.anatomy_filter;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_open, last.clip_open)) {
      ui.set_clip_open(vm.clip_open);
      last.clip_open = vm.clip_open;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_read_only, last.clip_read_only)) {
      ui.set_clip_read_only(vm.clip_read_only);
      last.clip_read_only = vm.clip_read_only;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_read_only_reason, last.clip_read_only_reason)) {
      ui.set_clip_read_only_reason(UiBinding::toUiString(vm.clip_read_only_reason));
      last.clip_read_only_reason = vm.clip_read_only_reason;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_dirty, last.clip_dirty)) {
      ui.set_clip_dirty(vm.clip_dirty);
      last.clip_dirty = vm.clip_dirty;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_can_undo, last.clip_can_undo)) {
      ui.set_clip_can_undo(vm.clip_can_undo);
      last.clip_can_undo = vm.clip_can_undo;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_can_redo, last.clip_can_redo)) {
      ui.set_clip_can_redo(vm.clip_can_redo);
      last.clip_can_redo = vm.clip_can_redo;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_can_save, last.clip_can_save)) {
      ui.set_clip_can_save(vm.clip_can_save);
      last.clip_can_save = vm.clip_can_save;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_can_duplicate, last.clip_can_duplicate)) {
      ui.set_clip_can_duplicate(vm.clip_can_duplicate);
      last.clip_can_duplicate = vm.clip_can_duplicate;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_undo_label, last.clip_undo_label)) {
      ui.set_clip_undo_label(UiBinding::toUiString(vm.clip_undo_label));
      last.clip_undo_label = vm.clip_undo_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_redo_label, last.clip_redo_label)) {
      ui.set_clip_redo_label(UiBinding::toUiString(vm.clip_redo_label));
      last.clip_redo_label = vm.clip_redo_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_snap_enabled, last.clip_snap_enabled)) {
      ui.set_clip_snap_enabled(vm.clip_snap_enabled);
      last.clip_snap_enabled = vm.clip_snap_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_snap_fps, last.clip_snap_fps)) {
      ui.set_clip_snap_fps(vm.clip_snap_fps);
      last.clip_snap_fps = vm.clip_snap_fps;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_kind, last.inspector_kind)) {
      ui.set_inspector_kind(vm.inspector_kind);
      last.inspector_kind = vm.inspector_kind;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_header, last.inspector_header)) {
      ui.set_inspector_header(UiBinding::toUiString(vm.inspector_header));
      last.inspector_header = vm.inspector_header;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_channel, last.inspector_channel)) {
      ui.set_inspector_channel(vm.inspector_channel);
      last.inspector_channel = vm.inspector_channel;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_interp, last.inspector_interp)) {
      ui.set_inspector_interp(vm.inspector_interp);
      last.inspector_interp = vm.inspector_interp;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_time_text, last.inspector_time_text)) {
      ui.set_inspector_time_text(UiBinding::toUiString(vm.inspector_time_text));
      last.inspector_time_text = vm.inspector_time_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_x_text, last.inspector_x_text)) {
      ui.set_inspector_x_text(UiBinding::toUiString(vm.inspector_x_text));
      last.inspector_x_text = vm.inspector_x_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_y_text, last.inspector_y_text)) {
      ui.set_inspector_y_text(UiBinding::toUiString(vm.inspector_y_text));
      last.inspector_y_text = vm.inspector_y_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_z_text, last.inspector_z_text)) {
      ui.set_inspector_z_text(UiBinding::toUiString(vm.inspector_z_text));
      last.inspector_z_text = vm.inspector_z_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_w_text, last.inspector_w_text)) {
      ui.set_inspector_w_text(UiBinding::toUiString(vm.inspector_w_text));
      last.inspector_w_text = vm.inspector_w_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_rot_euler, last.inspector_rot_euler)) {
      ui.set_inspector_rot_euler(vm.inspector_rot_euler);
      last.inspector_rot_euler = vm.inspector_rot_euler;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_method_name, last.inspector_method_name)) {
      ui.set_inspector_method_name(UiBinding::toUiString(vm.inspector_method_name));
      last.inspector_method_name = vm.inspector_method_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_method_args, last.inspector_method_args)) {
      ui.set_inspector_method_args(UiBinding::toUiString(vm.inspector_method_args));
      last.inspector_method_args = vm.inspector_method_args;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_method_args_over_cap, last.inspector_method_args_over_cap)) {
      ui.set_inspector_method_args_over_cap(vm.inspector_method_args_over_cap);
      last.inspector_method_args_over_cap = vm.inspector_method_args_over_cap;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(AnimationWindowPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
