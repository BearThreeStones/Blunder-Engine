// Generated from animation_tree_canvas_panel.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct AnimationTreeCanvasPanelViewModel {
  static constexpr std::size_t k_property_count = 3;
  static constexpr std::size_t k_two_way_count = 0;
  bool canvas_open{false};
  std::string asset_guid{""};
  bool dirty{false};

  bool operator==(const AnimationTreeCanvasPanelViewModel&) const = default;
};

struct AnimationTreeCanvasPanelBinding {
  AnimationTreeCanvasPanelViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, AnimationTreeCanvasPanelViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const AnimationTreeCanvasPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.canvas_open, last.canvas_open)) {
      ui.set_canvas_open(vm.canvas_open);
      last.canvas_open = vm.canvas_open;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.asset_guid, last.asset_guid)) {
      ui.set_asset_guid(UiBinding::toUiString(vm.asset_guid));
      last.asset_guid = vm.asset_guid;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.dirty, last.dirty)) {
      ui.set_dirty(vm.dirty);
      last.dirty = vm.dirty;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(AnimationTreeCanvasPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
