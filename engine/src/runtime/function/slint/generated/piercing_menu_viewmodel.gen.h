// Generated from piercing_menu.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct PiercingMenuViewModel {
  static constexpr std::size_t k_property_count = 3;
  static constexpr std::size_t k_two_way_count = 0;
  bool show_menu{false};
  float anchor_x{0.0f};
  float anchor_y{0.0f};

  bool operator==(const PiercingMenuViewModel&) const = default;
};

struct PiercingMenuBinding {
  PiercingMenuViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, PiercingMenuViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const PiercingMenuViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.show_menu, last.show_menu)) {
      ui.set_show_menu(vm.show_menu);
      last.show_menu = vm.show_menu;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anchor_x, last.anchor_x)) {
      ui.set_anchor_x(vm.anchor_x);
      last.anchor_x = vm.anchor_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anchor_y, last.anchor_y)) {
      ui.set_anchor_y(vm.anchor_y);
      last.anchor_y = vm.anchor_y;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(PiercingMenuViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
