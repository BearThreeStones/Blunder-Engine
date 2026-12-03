// Generated from slint_preview_panel.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct SlintPreviewPanelViewModel {
  static constexpr std::size_t k_property_count = 29;
  static constexpr std::size_t k_two_way_count = 14;
  int selected_index{-1};
  bool has_preview{false};
  std::string error_text{""};
  std::string status_text{""};
  int node{-1};
  std::string node_label{""};
  bool dirty{false};
  bool switch_ask{false};
  std::string designer_node_label{""};
  bool designer_has_selection{false};
  bool designer_has_property{false};
  int designer_property_count{0};
  std::string designer_property_name{""};
  std::string designer_property_type{""};
  std::string designer_status_text{""};
  std::string designer_control_name{""};
  std::string designer_control_type{""};
  int designer_property_index{0};
  bool designer_prop_in_out{false};
  std::string designer_prop_default{""};
  std::string designer_layout_width{""};
  std::string designer_layout_height{""};
  std::string designer_layout_x{""};
  std::string designer_layout_y{""};
  std::string designer_control_text{""};
  std::string designer_new_prop_name{""};
  std::string designer_new_prop_type{"string"};
  bool designer_new_prop_in_out{false};
  std::string designer_new_prop_default{""};

  bool operator==(const SlintPreviewPanelViewModel&) const = default;
};

struct SlintPreviewPanelBinding {
  SlintPreviewPanelViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, SlintPreviewPanelViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_control_name());
      if (!UiBinding::sameScalar(cur, last.designer_control_name)) {
        vm.designer_control_name = cur;
        last.designer_control_name = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_control_type());
      if (!UiBinding::sameScalar(cur, last.designer_control_type)) {
        vm.designer_control_type = cur;
        last.designer_control_type = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_designer_property_index();
      if (!UiBinding::sameScalar(cur, last.designer_property_index)) {
        vm.designer_property_index = cur;
        last.designer_property_index = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_designer_prop_in_out();
      if (!UiBinding::sameScalar(cur, last.designer_prop_in_out)) {
        vm.designer_prop_in_out = cur;
        last.designer_prop_in_out = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_prop_default());
      if (!UiBinding::sameScalar(cur, last.designer_prop_default)) {
        vm.designer_prop_default = cur;
        last.designer_prop_default = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_layout_width());
      if (!UiBinding::sameScalar(cur, last.designer_layout_width)) {
        vm.designer_layout_width = cur;
        last.designer_layout_width = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_layout_height());
      if (!UiBinding::sameScalar(cur, last.designer_layout_height)) {
        vm.designer_layout_height = cur;
        last.designer_layout_height = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_layout_x());
      if (!UiBinding::sameScalar(cur, last.designer_layout_x)) {
        vm.designer_layout_x = cur;
        last.designer_layout_x = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_layout_y());
      if (!UiBinding::sameScalar(cur, last.designer_layout_y)) {
        vm.designer_layout_y = cur;
        last.designer_layout_y = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_control_text());
      if (!UiBinding::sameScalar(cur, last.designer_control_text)) {
        vm.designer_control_text = cur;
        last.designer_control_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_new_prop_name());
      if (!UiBinding::sameScalar(cur, last.designer_new_prop_name)) {
        vm.designer_new_prop_name = cur;
        last.designer_new_prop_name = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_new_prop_type());
      if (!UiBinding::sameScalar(cur, last.designer_new_prop_type)) {
        vm.designer_new_prop_type = cur;
        last.designer_new_prop_type = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_designer_new_prop_in_out();
      if (!UiBinding::sameScalar(cur, last.designer_new_prop_in_out)) {
        vm.designer_new_prop_in_out = cur;
        last.designer_new_prop_in_out = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_designer_new_prop_default());
      if (!UiBinding::sameScalar(cur, last.designer_new_prop_default)) {
        vm.designer_new_prop_default = cur;
        last.designer_new_prop_default = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const SlintPreviewPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.selected_index, last.selected_index)) {
      ui.set_selected_index(vm.selected_index);
      last.selected_index = vm.selected_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_preview, last.has_preview)) {
      ui.set_has_preview(vm.has_preview);
      last.has_preview = vm.has_preview;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.error_text, last.error_text)) {
      ui.set_error_text(UiBinding::toUiString(vm.error_text));
      last.error_text = vm.error_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.status_text, last.status_text)) {
      ui.set_status_text(UiBinding::toUiString(vm.status_text));
      last.status_text = vm.status_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.node, last.node)) {
      ui.set_node(vm.node);
      last.node = vm.node;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.node_label, last.node_label)) {
      ui.set_node_label(UiBinding::toUiString(vm.node_label));
      last.node_label = vm.node_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.dirty, last.dirty)) {
      ui.set_dirty(vm.dirty);
      last.dirty = vm.dirty;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.switch_ask, last.switch_ask)) {
      ui.set_switch_ask(vm.switch_ask);
      last.switch_ask = vm.switch_ask;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_node_label, last.designer_node_label)) {
      ui.set_designer_node_label(UiBinding::toUiString(vm.designer_node_label));
      last.designer_node_label = vm.designer_node_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_has_selection, last.designer_has_selection)) {
      ui.set_designer_has_selection(vm.designer_has_selection);
      last.designer_has_selection = vm.designer_has_selection;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_has_property, last.designer_has_property)) {
      ui.set_designer_has_property(vm.designer_has_property);
      last.designer_has_property = vm.designer_has_property;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_property_count, last.designer_property_count)) {
      ui.set_designer_property_count(vm.designer_property_count);
      last.designer_property_count = vm.designer_property_count;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_property_name, last.designer_property_name)) {
      ui.set_designer_property_name(UiBinding::toUiString(vm.designer_property_name));
      last.designer_property_name = vm.designer_property_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_property_type, last.designer_property_type)) {
      ui.set_designer_property_type(UiBinding::toUiString(vm.designer_property_type));
      last.designer_property_type = vm.designer_property_type;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_status_text, last.designer_status_text)) {
      ui.set_designer_status_text(UiBinding::toUiString(vm.designer_status_text));
      last.designer_status_text = vm.designer_status_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_control_name, last.designer_control_name)) {
      ui.set_designer_control_name(UiBinding::toUiString(vm.designer_control_name));
      last.designer_control_name = vm.designer_control_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_control_type, last.designer_control_type)) {
      ui.set_designer_control_type(UiBinding::toUiString(vm.designer_control_type));
      last.designer_control_type = vm.designer_control_type;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_property_index, last.designer_property_index)) {
      ui.set_designer_property_index(vm.designer_property_index);
      last.designer_property_index = vm.designer_property_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_prop_in_out, last.designer_prop_in_out)) {
      ui.set_designer_prop_in_out(vm.designer_prop_in_out);
      last.designer_prop_in_out = vm.designer_prop_in_out;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_prop_default, last.designer_prop_default)) {
      ui.set_designer_prop_default(UiBinding::toUiString(vm.designer_prop_default));
      last.designer_prop_default = vm.designer_prop_default;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_layout_width, last.designer_layout_width)) {
      ui.set_designer_layout_width(UiBinding::toUiString(vm.designer_layout_width));
      last.designer_layout_width = vm.designer_layout_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_layout_height, last.designer_layout_height)) {
      ui.set_designer_layout_height(UiBinding::toUiString(vm.designer_layout_height));
      last.designer_layout_height = vm.designer_layout_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_layout_x, last.designer_layout_x)) {
      ui.set_designer_layout_x(UiBinding::toUiString(vm.designer_layout_x));
      last.designer_layout_x = vm.designer_layout_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_layout_y, last.designer_layout_y)) {
      ui.set_designer_layout_y(UiBinding::toUiString(vm.designer_layout_y));
      last.designer_layout_y = vm.designer_layout_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_control_text, last.designer_control_text)) {
      ui.set_designer_control_text(UiBinding::toUiString(vm.designer_control_text));
      last.designer_control_text = vm.designer_control_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_new_prop_name, last.designer_new_prop_name)) {
      ui.set_designer_new_prop_name(UiBinding::toUiString(vm.designer_new_prop_name));
      last.designer_new_prop_name = vm.designer_new_prop_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_new_prop_type, last.designer_new_prop_type)) {
      ui.set_designer_new_prop_type(UiBinding::toUiString(vm.designer_new_prop_type));
      last.designer_new_prop_type = vm.designer_new_prop_type;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_new_prop_in_out, last.designer_new_prop_in_out)) {
      ui.set_designer_new_prop_in_out(vm.designer_new_prop_in_out);
      last.designer_new_prop_in_out = vm.designer_new_prop_in_out;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.designer_new_prop_default, last.designer_new_prop_default)) {
      ui.set_designer_new_prop_default(UiBinding::toUiString(vm.designer_new_prop_default));
      last.designer_new_prop_default = vm.designer_new_prop_default;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(SlintPreviewPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
