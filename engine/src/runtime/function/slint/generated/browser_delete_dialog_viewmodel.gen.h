// Generated from browser_delete_dialog.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct BrowserDeleteDialogViewModel {
  static constexpr std::size_t k_property_count = 3;
  static constexpr std::size_t k_two_way_count = 0;
  bool show_dialog{false};
  std::string folder_name{""};
  int asset_count{0};

  bool operator==(const BrowserDeleteDialogViewModel&) const = default;
};

struct BrowserDeleteDialogBinding {
  BrowserDeleteDialogViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, BrowserDeleteDialogViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const BrowserDeleteDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.show_dialog, last.show_dialog)) {
      ui.set_show_dialog(vm.show_dialog);
      last.show_dialog = vm.show_dialog;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.folder_name, last.folder_name)) {
      ui.set_folder_name(UiBinding::toUiString(vm.folder_name));
      last.folder_name = vm.folder_name;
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
  bool sync(BrowserDeleteDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
