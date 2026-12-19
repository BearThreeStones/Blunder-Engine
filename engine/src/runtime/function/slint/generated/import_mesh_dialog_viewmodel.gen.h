// Generated from import_mesh_dialog.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct ImportMeshDialogViewModel {
  static constexpr std::size_t k_property_count = 5;
  static constexpr std::size_t k_two_way_count = 4;
  bool show_dialog{false};
  bool import_materials{true};
  bool import_animations{true};
  bool import_expand_hierarchy{false};
  float import_scale{1.0f};

  bool operator==(const ImportMeshDialogViewModel&) const = default;
};

struct ImportMeshDialogBinding {
  ImportMeshDialogViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, ImportMeshDialogViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const bool cur = ui.get_import_materials();
      if (!UiBinding::sameScalar(cur, last.import_materials)) {
        vm.import_materials = cur;
        last.import_materials = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_import_animations();
      if (!UiBinding::sameScalar(cur, last.import_animations)) {
        vm.import_animations = cur;
        last.import_animations = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_import_expand_hierarchy();
      if (!UiBinding::sameScalar(cur, last.import_expand_hierarchy)) {
        vm.import_expand_hierarchy = cur;
        last.import_expand_hierarchy = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_import_scale();
      if (!UiBinding::sameScalar(cur, last.import_scale)) {
        vm.import_scale = cur;
        last.import_scale = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const ImportMeshDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.show_dialog, last.show_dialog)) {
      ui.set_show_dialog(vm.show_dialog);
      last.show_dialog = vm.show_dialog;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.import_materials, last.import_materials)) {
      ui.set_import_materials(vm.import_materials);
      last.import_materials = vm.import_materials;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.import_animations, last.import_animations)) {
      ui.set_import_animations(vm.import_animations);
      last.import_animations = vm.import_animations;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.import_expand_hierarchy, last.import_expand_hierarchy)) {
      ui.set_import_expand_hierarchy(vm.import_expand_hierarchy);
      last.import_expand_hierarchy = vm.import_expand_hierarchy;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.import_scale, last.import_scale)) {
      ui.set_import_scale(vm.import_scale);
      last.import_scale = vm.import_scale;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(ImportMeshDialogViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
