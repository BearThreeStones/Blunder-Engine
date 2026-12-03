// Generated from animation_window_panel.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct AnimationWindowPanelViewModel {
  static constexpr std::size_t k_property_count = 16;
  static constexpr std::size_t k_two_way_count = 3;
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
