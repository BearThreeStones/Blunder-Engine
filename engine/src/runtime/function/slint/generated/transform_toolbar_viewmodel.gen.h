// Generated from transform_toolbar.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct TransformToolbarViewModel {
  static constexpr std::size_t k_property_count = 3;
  static constexpr std::size_t k_two_way_count = 0;
  int transform_mode{0};
  bool gizmo_space_global{true};
  bool scene_gizmos_visible{true};

  bool operator==(const TransformToolbarViewModel&) const = default;
};

struct TransformToolbarBinding {
  TransformToolbarViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, TransformToolbarViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const TransformToolbarViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.transform_mode, last.transform_mode)) {
      ui.set_transform_mode(vm.transform_mode);
      last.transform_mode = vm.transform_mode;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.gizmo_space_global, last.gizmo_space_global)) {
      ui.set_gizmo_space_global(vm.gizmo_space_global);
      last.gizmo_space_global = vm.gizmo_space_global;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.scene_gizmos_visible, last.scene_gizmos_visible)) {
      ui.set_scene_gizmos_visible(vm.scene_gizmos_visible);
      last.scene_gizmos_visible = vm.scene_gizmos_visible;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(TransformToolbarViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
