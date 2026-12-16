// Generated from engine_open_progress_dialog.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct EngineOpenProgressDialogViewModel {
  static constexpr std::size_t k_property_count = 4;
  static constexpr std::size_t k_two_way_count = 0;
  bool show_dialog{false};
  int percent{70};
  std::string caption{"Opening scene"};
  int elapsed_seconds{0};

  bool operator==(const EngineOpenProgressDialogViewModel&) const = default;
};

struct EngineOpenProgressDialogBinding {
  EngineOpenProgressDialogViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, EngineOpenProgressDialogViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const EngineOpenProgressDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.show_dialog, last.show_dialog)) {
      ui.set_show_dialog(vm.show_dialog);
      last.show_dialog = vm.show_dialog;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.percent, last.percent)) {
      ui.set_percent(vm.percent);
      last.percent = vm.percent;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.caption, last.caption)) {
      ui.set_caption(UiBinding::toUiString(vm.caption));
      last.caption = vm.caption;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.elapsed_seconds, last.elapsed_seconds)) {
      ui.set_elapsed_seconds(vm.elapsed_seconds);
      last.elapsed_seconds = vm.elapsed_seconds;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(EngineOpenProgressDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
