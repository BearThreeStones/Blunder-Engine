// Generated from color_picker.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct ColorPickerViewModel {
  static constexpr std::size_t k_property_count = 5;
  static constexpr std::size_t k_two_way_count = 4;
  float r{1.0f};
  float g{1.0f};
  float b{1.0f};
  float a{1.0f};
  bool show_alpha{false};

  bool operator==(const ColorPickerViewModel&) const = default;
};

struct ColorPickerBinding {
  ColorPickerViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, ColorPickerViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const float cur = ui.get_r();
      if (!UiBinding::sameScalar(cur, last.r)) {
        vm.r = cur;
        last.r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_g();
      if (!UiBinding::sameScalar(cur, last.g)) {
        vm.g = cur;
        last.g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_b();
      if (!UiBinding::sameScalar(cur, last.b)) {
        vm.b = cur;
        last.b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_a();
      if (!UiBinding::sameScalar(cur, last.a)) {
        vm.a = cur;
        last.a = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const ColorPickerViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.r, last.r)) {
      ui.set_r(vm.r);
      last.r = vm.r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.g, last.g)) {
      ui.set_g(vm.g);
      last.g = vm.g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.b, last.b)) {
      ui.set_b(vm.b);
      last.b = vm.b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.a, last.a)) {
      ui.set_a(vm.a);
      last.a = vm.a;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.show_alpha, last.show_alpha)) {
      ui.set_show_alpha(vm.show_alpha);
      last.show_alpha = vm.show_alpha;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(ColorPickerViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
