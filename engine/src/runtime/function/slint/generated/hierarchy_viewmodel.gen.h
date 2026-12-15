// Generated from hierarchy.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct HierarchyPanelViewModel {
  static constexpr std::size_t k_property_count = 4;
  static constexpr std::size_t k_two_way_count = 1;
  int selected_entity_id{0};
  bool show_title{false};
  std::string scene_display_name{"(No Scene)"};
  float tree_origin_y{0.0f};

  bool operator==(const HierarchyPanelViewModel&) const = default;
};

struct HierarchyPanelBinding {
  HierarchyPanelViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, HierarchyPanelViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const float cur = ui.get_tree_origin_y();
      if (!UiBinding::sameScalar(cur, last.tree_origin_y)) {
        vm.tree_origin_y = cur;
        last.tree_origin_y = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const HierarchyPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.selected_entity_id, last.selected_entity_id)) {
      ui.set_selected_entity_id(vm.selected_entity_id);
      last.selected_entity_id = vm.selected_entity_id;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.show_title, last.show_title)) {
      ui.set_show_title(vm.show_title);
      last.show_title = vm.show_title;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.scene_display_name, last.scene_display_name)) {
      ui.set_scene_display_name(UiBinding::toUiString(vm.scene_display_name));
      last.scene_display_name = vm.scene_display_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tree_origin_y, last.tree_origin_y)) {
      ui.set_tree_origin_y(vm.tree_origin_y);
      last.tree_origin_y = vm.tree_origin_y;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(HierarchyPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
