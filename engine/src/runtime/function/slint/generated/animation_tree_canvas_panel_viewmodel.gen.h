// Generated from animation_tree_canvas_panel.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct AnimationTreeCanvasPanelViewModel {
  static constexpr std::size_t k_property_count = 78;
  static constexpr std::size_t k_two_way_count = 1;
  bool canvas_open{false};
  std::string asset_guid{""};
  std::string doc_label{"No document"};
  bool dirty{false};
  bool can_save{false};
  bool can_undo{false};
  bool can_redo{false};
  std::string undo_label{""};
  std::string redo_label{""};
  bool open_from_selection_enabled{false};
  std::string zoom_percent_text{"100%"};
  int sub_graph_kind{0};
  std::string grid_minor_commands{""};
  std::string grid_major_commands{""};
  bool bs_overlay_visible{false};
  bool bs_overlay_is_2d{false};
  std::string bs_axis_x_label{""};
  std::string bs_axis_y_label{""};
  float bs_domain_x{0.0f};
  float bs_domain_y{0.0f};
  float bs_domain_w{1.0f};
  float bs_domain_h{1.0f};
  bool bs_has_live_cursor{false};
  float bs_cursor_x{0.0f};
  float bs_cursor_y{0.0f};
  bool wire_active{false};
  float wire_x{0.0f};
  float wire_y{0.0f};
  float wire_w{1.0f};
  float wire_h{1.0f};
  std::string wire_commands{""};
  int right_tab{0};
  int selection_kind{0};
  std::string inspector_title{"No Document"};
  std::string inspector_subtitle{""};
  bool inspector_renamable{false};
  bool inspector_deletable{false};
  std::string inspector_rename_value{""};
  std::string inspector_start_state{""};
  std::string inspector_base_summary{""};
  bool inspector_time_seek_explicit{false};
  std::string inspector_state_kind{"clip"};
  std::string inspector_state_target{""};
  bool inspector_state_is_start{false};
  int inspector_edge_index{-1};
  std::string inspector_edge_from{""};
  std::string inspector_edge_to{""};
  std::string inspector_edge_fade_text{"0.00"};
  std::string inspector_edge_priority_text{"0"};
  bool inspector_edge_at_end{false};
  std::string inspector_bs_min_x_text{"0"};
  std::string inspector_bs_max_x_text{"1"};
  std::string inspector_bs_min_y_text{"-1"};
  std::string inspector_bs_max_y_text{"1"};
  std::string inspector_bs_default_x_text{"0"};
  std::string inspector_bs_default_y_text{"0"};
  std::string inspector_clip_a{""};
  std::string inspector_clip_b{""};
  float inspector_blend2_amount{0.0f};
  std::string inspector_clip_name{""};
  bool inspector_bone_filter_enabled{false};
  std::string inspector_bone_filter_csv{""};
  bool live_online{false};
  bool live_pinned{false};
  std::string live_entity_name{""};
  bool live_playing{false};
  std::string live_active_state{""};
  float live_state_progress{0.0f};
  std::string live_state_time_text{""};
  bool live_in_crossfade{false};
  std::string live_crossfade_text{""};
  float live_crossfade_progress{0.0f};
  bool live_crossfade_captured{false};
  bool live_oneshot_active{false};
  std::string live_oneshot_text{""};
  float live_oneshot_progress{0.0f};
  float live_add2_weight{0.0f};
  std::string live_hot_apply_status{""};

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
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const int cur = ui.get_right_tab();
      if (!UiBinding::sameScalar(cur, last.right_tab)) {
        vm.right_tab = cur;
        last.right_tab = cur;
        changed = true;
      }
    }
    return changed;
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
    if (!initialized || !UiBinding::sameScalar(vm.doc_label, last.doc_label)) {
      ui.set_doc_label(UiBinding::toUiString(vm.doc_label));
      last.doc_label = vm.doc_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.dirty, last.dirty)) {
      ui.set_dirty(vm.dirty);
      last.dirty = vm.dirty;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.can_save, last.can_save)) {
      ui.set_can_save(vm.can_save);
      last.can_save = vm.can_save;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.can_undo, last.can_undo)) {
      ui.set_can_undo(vm.can_undo);
      last.can_undo = vm.can_undo;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.can_redo, last.can_redo)) {
      ui.set_can_redo(vm.can_redo);
      last.can_redo = vm.can_redo;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.undo_label, last.undo_label)) {
      ui.set_undo_label(UiBinding::toUiString(vm.undo_label));
      last.undo_label = vm.undo_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.redo_label, last.redo_label)) {
      ui.set_redo_label(UiBinding::toUiString(vm.redo_label));
      last.redo_label = vm.redo_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.open_from_selection_enabled, last.open_from_selection_enabled)) {
      ui.set_open_from_selection_enabled(vm.open_from_selection_enabled);
      last.open_from_selection_enabled = vm.open_from_selection_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.zoom_percent_text, last.zoom_percent_text)) {
      ui.set_zoom_percent_text(UiBinding::toUiString(vm.zoom_percent_text));
      last.zoom_percent_text = vm.zoom_percent_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.sub_graph_kind, last.sub_graph_kind)) {
      ui.set_sub_graph_kind(vm.sub_graph_kind);
      last.sub_graph_kind = vm.sub_graph_kind;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.grid_minor_commands, last.grid_minor_commands)) {
      ui.set_grid_minor_commands(UiBinding::toUiString(vm.grid_minor_commands));
      last.grid_minor_commands = vm.grid_minor_commands;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.grid_major_commands, last.grid_major_commands)) {
      ui.set_grid_major_commands(UiBinding::toUiString(vm.grid_major_commands));
      last.grid_major_commands = vm.grid_major_commands;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_overlay_visible, last.bs_overlay_visible)) {
      ui.set_bs_overlay_visible(vm.bs_overlay_visible);
      last.bs_overlay_visible = vm.bs_overlay_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_overlay_is_2d, last.bs_overlay_is_2d)) {
      ui.set_bs_overlay_is_2d(vm.bs_overlay_is_2d);
      last.bs_overlay_is_2d = vm.bs_overlay_is_2d;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_axis_x_label, last.bs_axis_x_label)) {
      ui.set_bs_axis_x_label(UiBinding::toUiString(vm.bs_axis_x_label));
      last.bs_axis_x_label = vm.bs_axis_x_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_axis_y_label, last.bs_axis_y_label)) {
      ui.set_bs_axis_y_label(UiBinding::toUiString(vm.bs_axis_y_label));
      last.bs_axis_y_label = vm.bs_axis_y_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_domain_x, last.bs_domain_x)) {
      ui.set_bs_domain_x(vm.bs_domain_x);
      last.bs_domain_x = vm.bs_domain_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_domain_y, last.bs_domain_y)) {
      ui.set_bs_domain_y(vm.bs_domain_y);
      last.bs_domain_y = vm.bs_domain_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_domain_w, last.bs_domain_w)) {
      ui.set_bs_domain_w(vm.bs_domain_w);
      last.bs_domain_w = vm.bs_domain_w;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_domain_h, last.bs_domain_h)) {
      ui.set_bs_domain_h(vm.bs_domain_h);
      last.bs_domain_h = vm.bs_domain_h;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_has_live_cursor, last.bs_has_live_cursor)) {
      ui.set_bs_has_live_cursor(vm.bs_has_live_cursor);
      last.bs_has_live_cursor = vm.bs_has_live_cursor;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_cursor_x, last.bs_cursor_x)) {
      ui.set_bs_cursor_x(vm.bs_cursor_x);
      last.bs_cursor_x = vm.bs_cursor_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.bs_cursor_y, last.bs_cursor_y)) {
      ui.set_bs_cursor_y(vm.bs_cursor_y);
      last.bs_cursor_y = vm.bs_cursor_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.wire_active, last.wire_active)) {
      ui.set_wire_active(vm.wire_active);
      last.wire_active = vm.wire_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.wire_x, last.wire_x)) {
      ui.set_wire_x(vm.wire_x);
      last.wire_x = vm.wire_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.wire_y, last.wire_y)) {
      ui.set_wire_y(vm.wire_y);
      last.wire_y = vm.wire_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.wire_w, last.wire_w)) {
      ui.set_wire_w(vm.wire_w);
      last.wire_w = vm.wire_w;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.wire_h, last.wire_h)) {
      ui.set_wire_h(vm.wire_h);
      last.wire_h = vm.wire_h;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.wire_commands, last.wire_commands)) {
      ui.set_wire_commands(UiBinding::toUiString(vm.wire_commands));
      last.wire_commands = vm.wire_commands;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.right_tab, last.right_tab)) {
      ui.set_right_tab(vm.right_tab);
      last.right_tab = vm.right_tab;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.selection_kind, last.selection_kind)) {
      ui.set_selection_kind(vm.selection_kind);
      last.selection_kind = vm.selection_kind;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_title, last.inspector_title)) {
      ui.set_inspector_title(UiBinding::toUiString(vm.inspector_title));
      last.inspector_title = vm.inspector_title;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_subtitle, last.inspector_subtitle)) {
      ui.set_inspector_subtitle(UiBinding::toUiString(vm.inspector_subtitle));
      last.inspector_subtitle = vm.inspector_subtitle;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_renamable, last.inspector_renamable)) {
      ui.set_inspector_renamable(vm.inspector_renamable);
      last.inspector_renamable = vm.inspector_renamable;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_deletable, last.inspector_deletable)) {
      ui.set_inspector_deletable(vm.inspector_deletable);
      last.inspector_deletable = vm.inspector_deletable;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_rename_value, last.inspector_rename_value)) {
      ui.set_inspector_rename_value(UiBinding::toUiString(vm.inspector_rename_value));
      last.inspector_rename_value = vm.inspector_rename_value;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_start_state, last.inspector_start_state)) {
      ui.set_inspector_start_state(UiBinding::toUiString(vm.inspector_start_state));
      last.inspector_start_state = vm.inspector_start_state;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_base_summary, last.inspector_base_summary)) {
      ui.set_inspector_base_summary(UiBinding::toUiString(vm.inspector_base_summary));
      last.inspector_base_summary = vm.inspector_base_summary;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_time_seek_explicit, last.inspector_time_seek_explicit)) {
      ui.set_inspector_time_seek_explicit(vm.inspector_time_seek_explicit);
      last.inspector_time_seek_explicit = vm.inspector_time_seek_explicit;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_state_kind, last.inspector_state_kind)) {
      ui.set_inspector_state_kind(UiBinding::toUiString(vm.inspector_state_kind));
      last.inspector_state_kind = vm.inspector_state_kind;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_state_target, last.inspector_state_target)) {
      ui.set_inspector_state_target(UiBinding::toUiString(vm.inspector_state_target));
      last.inspector_state_target = vm.inspector_state_target;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_state_is_start, last.inspector_state_is_start)) {
      ui.set_inspector_state_is_start(vm.inspector_state_is_start);
      last.inspector_state_is_start = vm.inspector_state_is_start;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_edge_index, last.inspector_edge_index)) {
      ui.set_inspector_edge_index(vm.inspector_edge_index);
      last.inspector_edge_index = vm.inspector_edge_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_edge_from, last.inspector_edge_from)) {
      ui.set_inspector_edge_from(UiBinding::toUiString(vm.inspector_edge_from));
      last.inspector_edge_from = vm.inspector_edge_from;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_edge_to, last.inspector_edge_to)) {
      ui.set_inspector_edge_to(UiBinding::toUiString(vm.inspector_edge_to));
      last.inspector_edge_to = vm.inspector_edge_to;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_edge_fade_text, last.inspector_edge_fade_text)) {
      ui.set_inspector_edge_fade_text(UiBinding::toUiString(vm.inspector_edge_fade_text));
      last.inspector_edge_fade_text = vm.inspector_edge_fade_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_edge_priority_text, last.inspector_edge_priority_text)) {
      ui.set_inspector_edge_priority_text(UiBinding::toUiString(vm.inspector_edge_priority_text));
      last.inspector_edge_priority_text = vm.inspector_edge_priority_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_edge_at_end, last.inspector_edge_at_end)) {
      ui.set_inspector_edge_at_end(vm.inspector_edge_at_end);
      last.inspector_edge_at_end = vm.inspector_edge_at_end;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_bs_min_x_text, last.inspector_bs_min_x_text)) {
      ui.set_inspector_bs_min_x_text(UiBinding::toUiString(vm.inspector_bs_min_x_text));
      last.inspector_bs_min_x_text = vm.inspector_bs_min_x_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_bs_max_x_text, last.inspector_bs_max_x_text)) {
      ui.set_inspector_bs_max_x_text(UiBinding::toUiString(vm.inspector_bs_max_x_text));
      last.inspector_bs_max_x_text = vm.inspector_bs_max_x_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_bs_min_y_text, last.inspector_bs_min_y_text)) {
      ui.set_inspector_bs_min_y_text(UiBinding::toUiString(vm.inspector_bs_min_y_text));
      last.inspector_bs_min_y_text = vm.inspector_bs_min_y_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_bs_max_y_text, last.inspector_bs_max_y_text)) {
      ui.set_inspector_bs_max_y_text(UiBinding::toUiString(vm.inspector_bs_max_y_text));
      last.inspector_bs_max_y_text = vm.inspector_bs_max_y_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_bs_default_x_text, last.inspector_bs_default_x_text)) {
      ui.set_inspector_bs_default_x_text(UiBinding::toUiString(vm.inspector_bs_default_x_text));
      last.inspector_bs_default_x_text = vm.inspector_bs_default_x_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_bs_default_y_text, last.inspector_bs_default_y_text)) {
      ui.set_inspector_bs_default_y_text(UiBinding::toUiString(vm.inspector_bs_default_y_text));
      last.inspector_bs_default_y_text = vm.inspector_bs_default_y_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_clip_a, last.inspector_clip_a)) {
      ui.set_inspector_clip_a(UiBinding::toUiString(vm.inspector_clip_a));
      last.inspector_clip_a = vm.inspector_clip_a;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_clip_b, last.inspector_clip_b)) {
      ui.set_inspector_clip_b(UiBinding::toUiString(vm.inspector_clip_b));
      last.inspector_clip_b = vm.inspector_clip_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_blend2_amount, last.inspector_blend2_amount)) {
      ui.set_inspector_blend2_amount(vm.inspector_blend2_amount);
      last.inspector_blend2_amount = vm.inspector_blend2_amount;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_clip_name, last.inspector_clip_name)) {
      ui.set_inspector_clip_name(UiBinding::toUiString(vm.inspector_clip_name));
      last.inspector_clip_name = vm.inspector_clip_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_bone_filter_enabled, last.inspector_bone_filter_enabled)) {
      ui.set_inspector_bone_filter_enabled(vm.inspector_bone_filter_enabled);
      last.inspector_bone_filter_enabled = vm.inspector_bone_filter_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_bone_filter_csv, last.inspector_bone_filter_csv)) {
      ui.set_inspector_bone_filter_csv(UiBinding::toUiString(vm.inspector_bone_filter_csv));
      last.inspector_bone_filter_csv = vm.inspector_bone_filter_csv;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_online, last.live_online)) {
      ui.set_live_online(vm.live_online);
      last.live_online = vm.live_online;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_pinned, last.live_pinned)) {
      ui.set_live_pinned(vm.live_pinned);
      last.live_pinned = vm.live_pinned;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_entity_name, last.live_entity_name)) {
      ui.set_live_entity_name(UiBinding::toUiString(vm.live_entity_name));
      last.live_entity_name = vm.live_entity_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_playing, last.live_playing)) {
      ui.set_live_playing(vm.live_playing);
      last.live_playing = vm.live_playing;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_active_state, last.live_active_state)) {
      ui.set_live_active_state(UiBinding::toUiString(vm.live_active_state));
      last.live_active_state = vm.live_active_state;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_state_progress, last.live_state_progress)) {
      ui.set_live_state_progress(vm.live_state_progress);
      last.live_state_progress = vm.live_state_progress;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_state_time_text, last.live_state_time_text)) {
      ui.set_live_state_time_text(UiBinding::toUiString(vm.live_state_time_text));
      last.live_state_time_text = vm.live_state_time_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_in_crossfade, last.live_in_crossfade)) {
      ui.set_live_in_crossfade(vm.live_in_crossfade);
      last.live_in_crossfade = vm.live_in_crossfade;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_crossfade_text, last.live_crossfade_text)) {
      ui.set_live_crossfade_text(UiBinding::toUiString(vm.live_crossfade_text));
      last.live_crossfade_text = vm.live_crossfade_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_crossfade_progress, last.live_crossfade_progress)) {
      ui.set_live_crossfade_progress(vm.live_crossfade_progress);
      last.live_crossfade_progress = vm.live_crossfade_progress;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_crossfade_captured, last.live_crossfade_captured)) {
      ui.set_live_crossfade_captured(vm.live_crossfade_captured);
      last.live_crossfade_captured = vm.live_crossfade_captured;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_oneshot_active, last.live_oneshot_active)) {
      ui.set_live_oneshot_active(vm.live_oneshot_active);
      last.live_oneshot_active = vm.live_oneshot_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_oneshot_text, last.live_oneshot_text)) {
      ui.set_live_oneshot_text(UiBinding::toUiString(vm.live_oneshot_text));
      last.live_oneshot_text = vm.live_oneshot_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_oneshot_progress, last.live_oneshot_progress)) {
      ui.set_live_oneshot_progress(vm.live_oneshot_progress);
      last.live_oneshot_progress = vm.live_oneshot_progress;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_add2_weight, last.live_add2_weight)) {
      ui.set_live_add2_weight(vm.live_add2_weight);
      last.live_add2_weight = vm.live_add2_weight;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.live_hot_apply_status, last.live_hot_apply_status)) {
      ui.set_live_hot_apply_status(UiBinding::toUiString(vm.live_hot_apply_status));
      last.live_hot_apply_status = vm.live_hot_apply_status;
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
