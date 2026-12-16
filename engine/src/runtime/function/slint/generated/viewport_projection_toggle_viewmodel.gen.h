// Generated from viewport_projection_toggle.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct ViewportProjectionToggleViewModel {
  static constexpr std::size_t k_property_count = 7;
  static constexpr std::size_t k_two_way_count = 1;
  float viewport_origin_x{0.0f};
  float viewport_origin_y{0.0f};
  float viewport_width{0.0f};
  float viewport_height{0.0f};
  bool is_perspective{true};
  bool layout_drag_active{false};
  bool dialog_active{false};

  bool operator==(const ViewportProjectionToggleViewModel&) const = default;
};

struct ViewportProjectionToggleBinding {
  ViewportProjectionToggleViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, ViewportProjectionToggleViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const bool cur = ui.get_is_perspective();
      if (!UiBinding::sameScalar(cur, last.is_perspective)) {
        vm.is_perspective = cur;
        last.is_perspective = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const ViewportProjectionToggleViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.viewport_origin_x, last.viewport_origin_x)) {
      ui.set_viewport_origin_x(vm.viewport_origin_x);
      last.viewport_origin_x = vm.viewport_origin_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.viewport_origin_y, last.viewport_origin_y)) {
      ui.set_viewport_origin_y(vm.viewport_origin_y);
      last.viewport_origin_y = vm.viewport_origin_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.viewport_width, last.viewport_width)) {
      ui.set_viewport_width(vm.viewport_width);
      last.viewport_width = vm.viewport_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.viewport_height, last.viewport_height)) {
      ui.set_viewport_height(vm.viewport_height);
      last.viewport_height = vm.viewport_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.is_perspective, last.is_perspective)) {
      ui.set_is_perspective(vm.is_perspective);
      last.is_perspective = vm.is_perspective;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.layout_drag_active, last.layout_drag_active)) {
      ui.set_layout_drag_active(vm.layout_drag_active);
      last.layout_drag_active = vm.layout_drag_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.dialog_active, last.dialog_active)) {
      ui.set_dialog_active(vm.dialog_active);
      last.dialog_active = vm.dialog_active;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(ViewportProjectionToggleViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
