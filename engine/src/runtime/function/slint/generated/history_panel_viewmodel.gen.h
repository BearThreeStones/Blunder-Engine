// Generated from history_panel.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct HistoryPanelViewModel {
  static constexpr std::size_t k_property_count = 2;
  static constexpr std::size_t k_two_way_count = 2;
  bool filter_scene{true};
  bool filter_global{true};

  bool operator==(const HistoryPanelViewModel&) const = default;
};

struct HistoryPanelBinding {
  HistoryPanelViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, HistoryPanelViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const bool cur = ui.get_filter_scene();
      if (!UiBinding::sameScalar(cur, last.filter_scene)) {
        vm.filter_scene = cur;
        last.filter_scene = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_filter_global();
      if (!UiBinding::sameScalar(cur, last.filter_global)) {
        vm.filter_global = cur;
        last.filter_global = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const HistoryPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.filter_scene, last.filter_scene)) {
      ui.set_filter_scene(vm.filter_scene);
      last.filter_scene = vm.filter_scene;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.filter_global, last.filter_global)) {
      ui.set_filter_global(vm.filter_global);
      last.filter_global = vm.filter_global;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(HistoryPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

struct FilesystemHistoryHostViewModel {
  static constexpr std::size_t k_property_count = 25;
  static constexpr std::size_t k_two_way_count = 16;
  bool drag_active{false};
  std::string drag_source_path{""};
  std::string drop_highlight_path{""};
  bool viewport_drop_active{false};
  std::string status_text{"0 items"};
  std::string selected_folder_path{""};
  std::string selected_grid_path{""};
  float thumb_size{80.0f};
  bool details_view{false};
  int sort_column{0};
  bool sort_ascending{true};
  float tree_pane_width{200.0f};
  bool layout_drag_active{false};
  bool history_filter_scene{true};
  bool history_filter_global{true};
  int active_subtab{0};
  std::string inline_rename_path{""};
  std::string inline_rename_buffer{""};
  float tree_origin_y{0.0f};
  float tree_panel_height{0.0f};
  float grid_origin_x{0.0f};
  float grid_origin_y{0.0f};
  float grid_area_width{0.0f};
  float grid_viewport_y{0.0f};
  int grid_column_count{0};

  bool operator==(const FilesystemHistoryHostViewModel&) const = default;
};

struct FilesystemHistoryHostBinding {
  FilesystemHistoryHostViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, FilesystemHistoryHostViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const std::string cur = UiBinding::fromUiString(ui.get_selected_grid_path());
      if (!UiBinding::sameScalar(cur, last.selected_grid_path)) {
        vm.selected_grid_path = cur;
        last.selected_grid_path = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_thumb_size();
      if (!UiBinding::sameScalar(cur, last.thumb_size)) {
        vm.thumb_size = cur;
        last.thumb_size = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_details_view();
      if (!UiBinding::sameScalar(cur, last.details_view)) {
        vm.details_view = cur;
        last.details_view = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_tree_pane_width();
      if (!UiBinding::sameScalar(cur, last.tree_pane_width)) {
        vm.tree_pane_width = cur;
        last.tree_pane_width = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_history_filter_scene();
      if (!UiBinding::sameScalar(cur, last.history_filter_scene)) {
        vm.history_filter_scene = cur;
        last.history_filter_scene = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_history_filter_global();
      if (!UiBinding::sameScalar(cur, last.history_filter_global)) {
        vm.history_filter_global = cur;
        last.history_filter_global = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_active_subtab();
      if (!UiBinding::sameScalar(cur, last.active_subtab)) {
        vm.active_subtab = cur;
        last.active_subtab = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inline_rename_path());
      if (!UiBinding::sameScalar(cur, last.inline_rename_path)) {
        vm.inline_rename_path = cur;
        last.inline_rename_path = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inline_rename_buffer());
      if (!UiBinding::sameScalar(cur, last.inline_rename_buffer)) {
        vm.inline_rename_buffer = cur;
        last.inline_rename_buffer = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_tree_origin_y();
      if (!UiBinding::sameScalar(cur, last.tree_origin_y)) {
        vm.tree_origin_y = cur;
        last.tree_origin_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_tree_panel_height();
      if (!UiBinding::sameScalar(cur, last.tree_panel_height)) {
        vm.tree_panel_height = cur;
        last.tree_panel_height = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_grid_origin_x();
      if (!UiBinding::sameScalar(cur, last.grid_origin_x)) {
        vm.grid_origin_x = cur;
        last.grid_origin_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_grid_origin_y();
      if (!UiBinding::sameScalar(cur, last.grid_origin_y)) {
        vm.grid_origin_y = cur;
        last.grid_origin_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_grid_area_width();
      if (!UiBinding::sameScalar(cur, last.grid_area_width)) {
        vm.grid_area_width = cur;
        last.grid_area_width = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_grid_viewport_y();
      if (!UiBinding::sameScalar(cur, last.grid_viewport_y)) {
        vm.grid_viewport_y = cur;
        last.grid_viewport_y = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_grid_column_count();
      if (!UiBinding::sameScalar(cur, last.grid_column_count)) {
        vm.grid_column_count = cur;
        last.grid_column_count = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const FilesystemHistoryHostViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.drag_active, last.drag_active)) {
      ui.set_drag_active(vm.drag_active);
      last.drag_active = vm.drag_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.drag_source_path, last.drag_source_path)) {
      ui.set_drag_source_path(UiBinding::toUiString(vm.drag_source_path));
      last.drag_source_path = vm.drag_source_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.drop_highlight_path, last.drop_highlight_path)) {
      ui.set_drop_highlight_path(UiBinding::toUiString(vm.drop_highlight_path));
      last.drop_highlight_path = vm.drop_highlight_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.viewport_drop_active, last.viewport_drop_active)) {
      ui.set_viewport_drop_active(vm.viewport_drop_active);
      last.viewport_drop_active = vm.viewport_drop_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.status_text, last.status_text)) {
      ui.set_status_text(UiBinding::toUiString(vm.status_text));
      last.status_text = vm.status_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.selected_folder_path, last.selected_folder_path)) {
      ui.set_selected_folder_path(UiBinding::toUiString(vm.selected_folder_path));
      last.selected_folder_path = vm.selected_folder_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.selected_grid_path, last.selected_grid_path)) {
      ui.set_selected_grid_path(UiBinding::toUiString(vm.selected_grid_path));
      last.selected_grid_path = vm.selected_grid_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.thumb_size, last.thumb_size)) {
      ui.set_thumb_size(vm.thumb_size);
      last.thumb_size = vm.thumb_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.details_view, last.details_view)) {
      ui.set_details_view(vm.details_view);
      last.details_view = vm.details_view;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.sort_column, last.sort_column)) {
      ui.set_sort_column(vm.sort_column);
      last.sort_column = vm.sort_column;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.sort_ascending, last.sort_ascending)) {
      ui.set_sort_ascending(vm.sort_ascending);
      last.sort_ascending = vm.sort_ascending;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tree_pane_width, last.tree_pane_width)) {
      ui.set_tree_pane_width(vm.tree_pane_width);
      last.tree_pane_width = vm.tree_pane_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.layout_drag_active, last.layout_drag_active)) {
      ui.set_layout_drag_active(vm.layout_drag_active);
      last.layout_drag_active = vm.layout_drag_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.history_filter_scene, last.history_filter_scene)) {
      ui.set_history_filter_scene(vm.history_filter_scene);
      last.history_filter_scene = vm.history_filter_scene;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.history_filter_global, last.history_filter_global)) {
      ui.set_history_filter_global(vm.history_filter_global);
      last.history_filter_global = vm.history_filter_global;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.active_subtab, last.active_subtab)) {
      ui.set_active_subtab(vm.active_subtab);
      last.active_subtab = vm.active_subtab;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inline_rename_path, last.inline_rename_path)) {
      ui.set_inline_rename_path(UiBinding::toUiString(vm.inline_rename_path));
      last.inline_rename_path = vm.inline_rename_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inline_rename_buffer, last.inline_rename_buffer)) {
      ui.set_inline_rename_buffer(UiBinding::toUiString(vm.inline_rename_buffer));
      last.inline_rename_buffer = vm.inline_rename_buffer;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tree_origin_y, last.tree_origin_y)) {
      ui.set_tree_origin_y(vm.tree_origin_y);
      last.tree_origin_y = vm.tree_origin_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tree_panel_height, last.tree_panel_height)) {
      ui.set_tree_panel_height(vm.tree_panel_height);
      last.tree_panel_height = vm.tree_panel_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.grid_origin_x, last.grid_origin_x)) {
      ui.set_grid_origin_x(vm.grid_origin_x);
      last.grid_origin_x = vm.grid_origin_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.grid_origin_y, last.grid_origin_y)) {
      ui.set_grid_origin_y(vm.grid_origin_y);
      last.grid_origin_y = vm.grid_origin_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.grid_area_width, last.grid_area_width)) {
      ui.set_grid_area_width(vm.grid_area_width);
      last.grid_area_width = vm.grid_area_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.grid_viewport_y, last.grid_viewport_y)) {
      ui.set_grid_viewport_y(vm.grid_viewport_y);
      last.grid_viewport_y = vm.grid_viewport_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.grid_column_count, last.grid_column_count)) {
      ui.set_grid_column_count(vm.grid_column_count);
      last.grid_column_count = vm.grid_column_count;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(FilesystemHistoryHostViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
