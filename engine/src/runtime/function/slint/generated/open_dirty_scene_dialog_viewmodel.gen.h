// Generated from open_dirty_scene_dialog.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct OpenDirtySceneDialogViewModel {
  static constexpr std::size_t k_property_count = 1;
  static constexpr std::size_t k_two_way_count = 0;
  bool show_dialog{false};

  bool operator==(const OpenDirtySceneDialogViewModel&) const = default;
};

struct OpenDirtySceneDialogBinding {
  OpenDirtySceneDialogViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, OpenDirtySceneDialogViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const OpenDirtySceneDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.show_dialog, last.show_dialog)) {
      ui.set_show_dialog(vm.show_dialog);
      last.show_dialog = vm.show_dialog;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(OpenDirtySceneDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
