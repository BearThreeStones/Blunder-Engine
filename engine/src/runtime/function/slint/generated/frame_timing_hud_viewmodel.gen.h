// Generated from frame_timing_hud.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct FrameTimingHudViewModel {
  static constexpr std::size_t k_property_count = 10;
  static constexpr std::size_t k_two_way_count = 0;
  bool hud_visible{false};
  int fps{0};
  std::string cpu_text{"0.00"};
  std::string gpu_text{"0.00"};
  int instance_count{0};
  int light_count{0};
  int batch_count{0};
  int draw_count{0};
  bool gpu_unreliable{false};
  float box_height{110.0f};

  bool operator==(const FrameTimingHudViewModel&) const = default;
};

struct FrameTimingHudBinding {
  FrameTimingHudViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, FrameTimingHudViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const FrameTimingHudViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.hud_visible, last.hud_visible)) {
      ui.set_hud_visible(vm.hud_visible);
      last.hud_visible = vm.hud_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fps, last.fps)) {
      ui.set_fps(vm.fps);
      last.fps = vm.fps;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.cpu_text, last.cpu_text)) {
      ui.set_cpu_text(UiBinding::toUiString(vm.cpu_text));
      last.cpu_text = vm.cpu_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.gpu_text, last.gpu_text)) {
      ui.set_gpu_text(UiBinding::toUiString(vm.gpu_text));
      last.gpu_text = vm.gpu_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.instance_count, last.instance_count)) {
      ui.set_instance_count(vm.instance_count);
      last.instance_count = vm.instance_count;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_count, last.light_count)) {
      ui.set_light_count(vm.light_count);
      last.light_count = vm.light_count;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.batch_count, last.batch_count)) {
      ui.set_batch_count(vm.batch_count);
      last.batch_count = vm.batch_count;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.draw_count, last.draw_count)) {
      ui.set_draw_count(vm.draw_count);
      last.draw_count = vm.draw_count;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.gpu_unreliable, last.gpu_unreliable)) {
      ui.set_gpu_unreliable(vm.gpu_unreliable);
      last.gpu_unreliable = vm.gpu_unreliable;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.box_height, last.box_height)) {
      ui.set_box_height(vm.box_height);
      last.box_height = vm.box_height;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(FrameTimingHudViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
