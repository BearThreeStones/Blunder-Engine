// Generated from profiler_panel.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct ProfilerPanelViewModel {
  static constexpr std::size_t k_property_count = 3;
  static constexpr std::size_t k_two_way_count = 0;
  int selected_index{-1};
  std::string inspect_name{""};
  std::string inspect_detail{""};

  bool operator==(const ProfilerPanelViewModel&) const = default;
};

struct ProfilerPanelBinding {
  ProfilerPanelViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, ProfilerPanelViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const ProfilerPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.selected_index, last.selected_index)) {
      ui.set_selected_index(vm.selected_index);
      last.selected_index = vm.selected_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspect_name, last.inspect_name)) {
      ui.set_inspect_name(UiBinding::toUiString(vm.inspect_name));
      last.inspect_name = vm.inspect_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspect_detail, last.inspect_detail)) {
      ui.set_inspect_detail(UiBinding::toUiString(vm.inspect_detail));
      last.inspect_detail = vm.inspect_detail;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(ProfilerPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
