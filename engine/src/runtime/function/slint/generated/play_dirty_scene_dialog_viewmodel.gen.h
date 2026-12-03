// Generated from play_dirty_scene_dialog.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct PlayDirtySceneDialogViewModel {
  static constexpr std::size_t k_property_count = 4;
  static constexpr std::size_t k_two_way_count = 0;
  bool show_dialog{false};
  std::string body_text{"Save before Play, play the last saved asset, or cancel."};
  std::string save_button_text{"Save and Play"};
  std::string last_saved_button_text{"Play Last Saved"};

  bool operator==(const PlayDirtySceneDialogViewModel&) const = default;
};

struct PlayDirtySceneDialogBinding {
  PlayDirtySceneDialogViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, PlayDirtySceneDialogViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const PlayDirtySceneDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.show_dialog, last.show_dialog)) {
      ui.set_show_dialog(vm.show_dialog);
      last.show_dialog = vm.show_dialog;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.body_text, last.body_text)) {
      ui.set_body_text(UiBinding::toUiString(vm.body_text));
      last.body_text = vm.body_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.save_button_text, last.save_button_text)) {
      ui.set_save_button_text(UiBinding::toUiString(vm.save_button_text));
      last.save_button_text = vm.save_button_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.last_saved_button_text, last.last_saved_button_text)) {
      ui.set_last_saved_button_text(UiBinding::toUiString(vm.last_saved_button_text));
      last.last_saved_button_text = vm.last_saved_button_text;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(PlayDirtySceneDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
