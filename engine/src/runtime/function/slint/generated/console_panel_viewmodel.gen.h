// Generated from console_panel.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct ConsolePanelViewModel {
  static constexpr std::size_t k_property_count = 13;
  static constexpr std::size_t k_two_way_count = 10;
  int selected_index{-1};
  bool collapse{false};
  bool clear_on_play{true};
  bool error_pause{false};
  bool filter_log{true};
  bool filter_warning{true};
  bool filter_error{true};
  std::string search_text{""};
  int count_log{0};
  int count_warning{0};
  int count_error{0};
  std::string detail_text{""};
  std::string detail_stack{""};

  bool operator==(const ConsolePanelViewModel&) const = default;
};

struct ConsolePanelBinding {
  ConsolePanelViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, ConsolePanelViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const int cur = ui.get_selected_index();
      if (!UiBinding::sameScalar(cur, last.selected_index)) {
        vm.selected_index = cur;
        last.selected_index = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_collapse();
      if (!UiBinding::sameScalar(cur, last.collapse)) {
        vm.collapse = cur;
        last.collapse = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_clear_on_play();
      if (!UiBinding::sameScalar(cur, last.clear_on_play)) {
        vm.clear_on_play = cur;
        last.clear_on_play = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_error_pause();
      if (!UiBinding::sameScalar(cur, last.error_pause)) {
        vm.error_pause = cur;
        last.error_pause = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_filter_log();
      if (!UiBinding::sameScalar(cur, last.filter_log)) {
        vm.filter_log = cur;
        last.filter_log = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_filter_warning();
      if (!UiBinding::sameScalar(cur, last.filter_warning)) {
        vm.filter_warning = cur;
        last.filter_warning = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_filter_error();
      if (!UiBinding::sameScalar(cur, last.filter_error)) {
        vm.filter_error = cur;
        last.filter_error = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_search_text());
      if (!UiBinding::sameScalar(cur, last.search_text)) {
        vm.search_text = cur;
        last.search_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_detail_text());
      if (!UiBinding::sameScalar(cur, last.detail_text)) {
        vm.detail_text = cur;
        last.detail_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_detail_stack());
      if (!UiBinding::sameScalar(cur, last.detail_stack)) {
        vm.detail_stack = cur;
        last.detail_stack = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const ConsolePanelViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.selected_index, last.selected_index)) {
      ui.set_selected_index(vm.selected_index);
      last.selected_index = vm.selected_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collapse, last.collapse)) {
      ui.set_collapse(vm.collapse);
      last.collapse = vm.collapse;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clear_on_play, last.clear_on_play)) {
      ui.set_clear_on_play(vm.clear_on_play);
      last.clear_on_play = vm.clear_on_play;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.error_pause, last.error_pause)) {
      ui.set_error_pause(vm.error_pause);
      last.error_pause = vm.error_pause;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.filter_log, last.filter_log)) {
      ui.set_filter_log(vm.filter_log);
      last.filter_log = vm.filter_log;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.filter_warning, last.filter_warning)) {
      ui.set_filter_warning(vm.filter_warning);
      last.filter_warning = vm.filter_warning;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.filter_error, last.filter_error)) {
      ui.set_filter_error(vm.filter_error);
      last.filter_error = vm.filter_error;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.search_text, last.search_text)) {
      ui.set_search_text(UiBinding::toUiString(vm.search_text));
      last.search_text = vm.search_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.count_log, last.count_log)) {
      ui.set_count_log(vm.count_log);
      last.count_log = vm.count_log;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.count_warning, last.count_warning)) {
      ui.set_count_warning(vm.count_warning);
      last.count_warning = vm.count_warning;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.count_error, last.count_error)) {
      ui.set_count_error(vm.count_error);
      last.count_error = vm.count_error;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.detail_text, last.detail_text)) {
      ui.set_detail_text(UiBinding::toUiString(vm.detail_text));
      last.detail_text = vm.detail_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.detail_stack, last.detail_stack)) {
      ui.set_detail_stack(UiBinding::toUiString(vm.detail_stack));
      last.detail_stack = vm.detail_stack;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(ConsolePanelViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
