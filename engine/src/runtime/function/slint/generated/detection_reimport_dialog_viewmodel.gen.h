// Generated from detection_reimport_dialog.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct DetectionReimportDialogViewModel {
  static constexpr std::size_t k_property_count = 2;
  static constexpr std::size_t k_two_way_count = 0;
  bool show_dialog{false};
  int asset_count{1};

  bool operator==(const DetectionReimportDialogViewModel&) const = default;
};

struct DetectionReimportDialogBinding {
  DetectionReimportDialogViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, DetectionReimportDialogViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const DetectionReimportDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.show_dialog, last.show_dialog)) {
      ui.set_show_dialog(vm.show_dialog);
      last.show_dialog = vm.show_dialog;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.asset_count, last.asset_count)) {
      ui.set_asset_count(vm.asset_count);
      last.asset_count = vm.asset_count;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(DetectionReimportDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
