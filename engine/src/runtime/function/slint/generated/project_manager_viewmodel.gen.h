// Generated from project_manager.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct ProjectManagerWindowViewModel {
  static constexpr std::size_t k_property_count = 10;
  static constexpr std::size_t k_two_way_count = 7;
  int selected_index{-1};
  std::string status_text{""};
  bool window_hot_has_image{false};
  std::string window_hot_error{""};
  bool create_dialog_visible{false};
  std::string create_name{"New Project"};
  std::string create_path{""};
  bool create_folder{true};
  bool import_dialog_visible{false};
  std::string import_path{""};

  bool operator==(const ProjectManagerWindowViewModel&) const = default;
};

struct ProjectManagerWindowBinding {
  ProjectManagerWindowViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, ProjectManagerWindowViewModel& vm) {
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
      const bool cur = ui.get_create_dialog_visible();
      if (!UiBinding::sameScalar(cur, last.create_dialog_visible)) {
        vm.create_dialog_visible = cur;
        last.create_dialog_visible = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_create_name());
      if (!UiBinding::sameScalar(cur, last.create_name)) {
        vm.create_name = cur;
        last.create_name = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_create_path());
      if (!UiBinding::sameScalar(cur, last.create_path)) {
        vm.create_path = cur;
        last.create_path = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_create_folder();
      if (!UiBinding::sameScalar(cur, last.create_folder)) {
        vm.create_folder = cur;
        last.create_folder = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_import_dialog_visible();
      if (!UiBinding::sameScalar(cur, last.import_dialog_visible)) {
        vm.import_dialog_visible = cur;
        last.import_dialog_visible = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_import_path());
      if (!UiBinding::sameScalar(cur, last.import_path)) {
        vm.import_path = cur;
        last.import_path = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const ProjectManagerWindowViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.selected_index, last.selected_index)) {
      ui.set_selected_index(vm.selected_index);
      last.selected_index = vm.selected_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.status_text, last.status_text)) {
      ui.set_status_text(UiBinding::toUiString(vm.status_text));
      last.status_text = vm.status_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.window_hot_has_image, last.window_hot_has_image)) {
      ui.set_window_hot_has_image(vm.window_hot_has_image);
      last.window_hot_has_image = vm.window_hot_has_image;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.window_hot_error, last.window_hot_error)) {
      ui.set_window_hot_error(UiBinding::toUiString(vm.window_hot_error));
      last.window_hot_error = vm.window_hot_error;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.create_dialog_visible, last.create_dialog_visible)) {
      ui.set_create_dialog_visible(vm.create_dialog_visible);
      last.create_dialog_visible = vm.create_dialog_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.create_name, last.create_name)) {
      ui.set_create_name(UiBinding::toUiString(vm.create_name));
      last.create_name = vm.create_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.create_path, last.create_path)) {
      ui.set_create_path(UiBinding::toUiString(vm.create_path));
      last.create_path = vm.create_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.create_folder, last.create_folder)) {
      ui.set_create_folder(vm.create_folder);
      last.create_folder = vm.create_folder;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.import_dialog_visible, last.import_dialog_visible)) {
      ui.set_import_dialog_visible(vm.import_dialog_visible);
      last.import_dialog_visible = vm.import_dialog_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.import_path, last.import_path)) {
      ui.set_import_path(UiBinding::toUiString(vm.import_path));
      last.import_path = vm.import_path;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(ProjectManagerWindowViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
