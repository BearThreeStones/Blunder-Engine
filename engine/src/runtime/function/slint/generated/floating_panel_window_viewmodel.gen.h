// Generated from floating_panel_window.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct FloatingPanelWindowViewModel {
  static constexpr std::size_t k_property_count = 319;
  static constexpr std::size_t k_two_way_count = 208;
  int node_id{0};
  int panel_kind{0};
  std::string title_text{""};
  bool extension_hot_has_image{false};
  std::string extension_hot_error{""};
  bool window_hot_has_image{false};
  std::string window_hot_error{""};
  bool external_panel_has_image{false};
  std::string external_panel_error{""};
  int slint_preview_selected_index{-1};
  bool slint_preview_has_image{false};
  std::string slint_preview_error{""};
  std::string slint_preview_status{""};
  int slint_preview_node{-1};
  std::string slint_preview_node_label{""};
  bool slint_preview_dirty{false};
  bool slint_preview_switch_ask{false};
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
  int hierarchy_selected_entity_id{0};
  std::string hierarchy_scene_display_name{"(No Scene)"};
  bool inspector_has_selection{false};
  std::string inspector_entity_name{""};
  bool inspector_object_active{true};
  bool inspector_object_active_mixed{false};
  float inspector_pos_x{0.0f};
  float inspector_pos_y{0.0f};
  float inspector_pos_z{0.0f};
  float inspector_rot_x{0.0f};
  float inspector_rot_y{0.0f};
  float inspector_rot_z{0.0f};
  float inspector_scale_x{1.0f};
  float inspector_scale_y{1.0f};
  float inspector_scale_z{1.0f};
  float inspector_quat_x{0.0f};
  float inspector_quat_y{0.0f};
  float inspector_quat_z{0.0f};
  float inspector_quat_w{1.0f};
  bool inspector_pos_x_mixed{false};
  bool inspector_pos_y_mixed{false};
  bool inspector_pos_z_mixed{false};
  bool inspector_rot_x_mixed{false};
  bool inspector_rot_y_mixed{false};
  bool inspector_rot_z_mixed{false};
  bool inspector_scale_x_mixed{false};
  bool inspector_scale_y_mixed{false};
  bool inspector_scale_z_mixed{false};
  bool inspector_transform_expanded{true};
  bool inspector_rotation_edit_mode_euler{true};
  bool inspector_scale_link_enabled{true};
  bool inspector_multi_edit_visible{false};
  bool inspector_multi_edit_absolute{true};
  int inspector_behaviour_clip_name_picker_id{-1};
  std::string inspector_behaviour_clip_name_picker_key{""};
  bool inspector_behaviours_expanded{true};
  bool inspector_skeleton_modifiers_expanded{true};
  bool inspector_has_camera{false};
  float inspector_camera_fov{45.0f};
  float inspector_camera_near{0.1f};
  float inspector_camera_far{1000.0f};
  bool inspector_camera_is_main{false};
  bool inspector_camera_dof_enabled{false};
  float inspector_camera_dof_near{5.25f};
  float inspector_camera_dof_transition{2.0f};
  float inspector_camera_dof_amount{0.55f};
  bool inspector_camera_expanded{true};
  bool inspector_has_camera_follow{false};
  bool inspector_follow_enabled{true};
  std::string inspector_follow_mode{"follow"};
  float inspector_follow_hybrid_blend{1.0f};
  float inspector_follow_smoothing{3.0f};
  float inspector_follow_near_arm{8.625f};
  float inspector_follow_far_arm{12.9375f};
  float inspector_follow_near_pitch{40.0f};
  float inspector_follow_far_pitch{52.0f};
  float inspector_follow_near_fov{42.0f};
  float inspector_follow_far_fov{38.0f};
  float inspector_follow_look_height{0.55f};
  float inspector_follow_zoom_threshold{2.0f};
  float inspector_follow_max_tether{6.0f};
  float inspector_follow_close_share{0.4f};
  float inspector_follow_far_share{1.2f};
  float inspector_follow_pan_limit{2.0f};
  bool inspector_follow_dof_enabled{true};
  float inspector_follow_dof_transition{2.0f};
  float inspector_follow_dof_amount{0.55f};
  std::string inspector_follow_primary_group{""};
  std::string inspector_follow_secondary_group{""};
  bool inspector_camera_follow_expanded{true};
  bool inspector_has_tether{false};
  bool inspector_tether_enabled{true};
  std::string inspector_tether_primary_group{""};
  std::string inspector_tether_handler_group{""};
  std::string inspector_tether_pivot_group{""};
  std::string inspector_tether_secured_anchor{""};
  float inspector_tether_max_length{6.0f};
  float inspector_tether_locking_threshold{4.5f};
  float inspector_tether_ribbon_width{0.03f};
  float inspector_tether_color_r{1.0f};
  float inspector_tether_color_g{0.341333f};
  float inspector_tether_color_b{0.24f};
  float inspector_tether_fixed_height{0.35f};
  bool inspector_tether_start_secured{false};
  bool inspector_tether_expanded{true};
  bool inspector_has_light{false};
  int inspector_light_type{0};
  float inspector_light_color_r{1.0f};
  float inspector_light_color_g{1.0f};
  float inspector_light_color_b{1.0f};
  float inspector_light_intensity{1.0f};
  bool inspector_light_enabled{true};
  bool inspector_light_negative{false};
  int inspector_light_contribution{0};
  float inspector_light_range{10.0f};
  float inspector_light_inner_cone{0.0f};
  float inspector_light_outer_cone{45.0f};
  float inspector_light_width{1.0f};
  float inspector_light_height{1.0f};
  float inspector_light_volumetric_fog_energy{1.0f};
  std::string inspector_light_linking_text{""};
  bool inspector_light_expanded{true};
  bool inspector_has_fog{false};
  bool inspector_fog_enabled{true};
  bool inspector_fog_volumetric_enabled{true};
  float inspector_fog_density{0.02f};
  float inspector_fog_height_falloff{0.2f};
  float inspector_fog_view_distance{60.0f};
  float inspector_fog_albedo_r{1.0f};
  float inspector_fog_albedo_g{1.0f};
  float inspector_fog_albedo_b{1.0f};
  float inspector_fog_g{0.2f};
  float inspector_fog_emission_r{0.0f};
  float inspector_fog_emission_g{0.0f};
  float inspector_fog_emission_b{0.0f};
  float inspector_fog_emission_energy{0.0f};
  float inspector_fog_ambient_inject{0.0f};
  bool inspector_fog_expanded{true};
  bool inspector_has_environment{false};
  bool inspector_env_enabled{true};
  bool inspector_env_sky_enabled{true};
  bool inspector_env_ssao_enabled{true};
  bool inspector_env_sdfgi_enabled{true};
  bool inspector_env_glow_enabled{true};
  bool inspector_env_lut_enabled{true};
  int inspector_env_tonemap_mode{1};
  float inspector_env_sky_top_r{0.4042f};
  float inspector_env_sky_top_g{0.502957f};
  float inspector_env_sky_top_b{0.86f};
  float inspector_env_sky_horizon_r{0.605372f};
  float inspector_env_sky_horizon_g{0.847798f};
  float inspector_env_sky_horizon_b{1.0f};
  float inspector_env_sky_curve{0.166435f};
  float inspector_env_sky_energy{5.0f};
  float inspector_env_bg_color_r{0.28f};
  float inspector_env_bg_color_g{0.484f};
  float inspector_env_bg_color_b{1.0f};
  float inspector_env_bg_energy{0.5f};
  float inspector_env_ssao_radius{1.78f};
  float inspector_env_ssao_intensity{2.09f};
  float inspector_env_ssao_power{3.32871f};
  float inspector_env_ssao_strength{0.77f};
  float inspector_env_glow_strength{0.71f};
  float inspector_env_glow_bloom{0.09f};
  float inspector_env_glow_level3{1.43f};
  std::string inspector_env_color_lut_path{""};
  bool inspector_environment_expanded{true};
  bool inspector_has_collider{false};
  int inspector_collider_shape{0};
  int inspector_collider_body{0};
  float inspector_collider_layer{1.0f};
  float inspector_collider_mask{-1.0f};
  float inspector_collider_box_x{1.0f};
  float inspector_collider_box_y{1.0f};
  float inspector_collider_box_z{1.0f};
  float inspector_collider_sphere_radius{0.5f};
  float inspector_collider_capsule_radius{0.5f};
  float inspector_collider_capsule_height{2.0f};
  bool inspector_collider_expanded{true};
  bool inspector_has_character_controller{false};
  float inspector_cct_radius{0.4f};
  float inspector_cct_height{1.8f};
  float inspector_cct_slope_limit{45.0f};
  float inspector_cct_step_height{0.3f};
  float inspector_cct_snap{0.2f};
  float inspector_cct_skin{0.04f};
  float inspector_cct_mask{-1.0f};
  bool inspector_character_controller_expanded{true};
  std::string inspector_groups_text{""};
  bool inspector_has_animation_player{false};
  bool inspector_clip_picker_open{false};
  int inspector_clip_picker_target_index{-1};
  int inspector_clip_drop_highlight_index{-2};
  bool inspector_animation_player_expanded{true};
  bool inspector_add_menu_enabled{false};
  bool inspector_has_skeleton{false};
  bool inspector_has_animation_tree{false};
  bool inspector_remove_skeleton_enabled{true};
  bool inspector_asset_mode{false};
  std::string inspector_asset_display_name{""};
  std::string inspector_asset_guid{""};
  std::string inspector_asset_type{""};
  std::string inspector_asset_intermediate_path{""};
  bool mesh_material_section_visible{false};
  bool mesh_expand_hierarchy{false};
  bool mesh_material_unlit{false};
  bool mesh_material_double_sided{false};
  float mesh_base_color_r{1.0f};
  float mesh_base_color_g{1.0f};
  float mesh_base_color_b{1.0f};
  float mesh_base_color_a{1.0f};
  float mesh_metallic{0.0f};
  float mesh_roughness{1.0f};
  float mesh_ambient_r{0.0f};
  float mesh_ambient_g{0.0f};
  float mesh_ambient_b{0.0f};
  float mesh_diffuse_r{1.0f};
  float mesh_diffuse_g{1.0f};
  float mesh_diffuse_b{1.0f};
  float mesh_specular_r{0.4f};
  float mesh_specular_g{0.4f};
  float mesh_specular_b{0.4f};
  float mesh_shininess{32.0f};
  std::string mesh_slot_base_color_name{""};
  bool mesh_slot_base_color_assigned{false};
  std::string mesh_slot_metallic_name{""};
  bool mesh_slot_metallic_assigned{false};
  std::string mesh_slot_normal_name{""};
  bool mesh_slot_normal_assigned{false};
  std::string mesh_slot_occlusion_name{""};
  bool mesh_slot_occlusion_assigned{false};
  bool browser_drag_active{false};
  std::string browser_drag_source_path{""};
  std::string browser_drop_highlight_path{""};
  bool browser_viewport_drop_active{false};
  std::string browser_status_text{"0 items"};
  std::string browser_selected_folder_path{""};
  std::string browser_selected_grid_path{""};
  float browser_thumb_size{64.0f};
  bool browser_details_view{false};
  int browser_sort_column{0};
  bool browser_sort_ascending{true};
  bool history_filter_scene{true};
  bool history_filter_global{true};
  int filesystem_history_subtab{0};
  int console_selected_index{-1};
  std::string console_detail_text{""};
  std::string console_detail_stack{""};
  bool console_collapse{false};
  bool console_clear_on_play{true};
  bool console_error_pause{false};
  bool console_filter_log{true};
  bool console_filter_warning{true};
  bool console_filter_error{true};
  int console_count_log{0};
  int console_count_warning{0};
  int console_count_error{0};
  std::string console_search_text{""};
  std::string browser_inline_rename_path{""};
  std::string browser_inline_rename_buffer{""};
  bool anim_preview_enabled{false};
  bool anim_preview_playing{false};
  bool anim_preview_pause_enabled{false};
  bool anim_preview_stop_enabled{false};
  bool anim_preview_paused{false};
  bool anim_preview_looping{false};
  float anim_preview_time_scale{1.0f};
  std::string anim_preview_time_scale_text{"1.00"};
  float anim_preview_playhead{0.0f};
  float anim_preview_clip_length{1.0f};
  std::string anim_preview_clip_name{""};
  std::string anim_preview_clock_text{""};
  std::string anim_preview_fire_target{""};
  bool anim_preview_in_cine{false};
  bool anim_preview_input_suppressed{false};
  std::string anim_preview_anatomy_filter{""};
  bool anim_clip_open{false};
  bool anim_clip_read_only{false};
  std::string anim_clip_read_only_reason{""};
  bool anim_clip_dirty{false};
  bool anim_clip_can_undo{false};
  bool anim_clip_can_redo{false};
  bool anim_clip_can_save{false};
  bool anim_clip_can_duplicate{false};
  std::string anim_clip_undo_label{""};
  std::string anim_clip_redo_label{""};
  bool anim_clip_snap_enabled{true};
  int anim_clip_snap_fps{30};
  int anim_clip_inspector_kind{0};
  std::string anim_clip_inspector_header{""};
  int anim_clip_inspector_channel{0};
  int anim_clip_inspector_interp{1};
  std::string anim_clip_inspector_time_text{""};
  std::string anim_clip_inspector_x_text{""};
  std::string anim_clip_inspector_y_text{""};
  std::string anim_clip_inspector_z_text{""};
  std::string anim_clip_inspector_w_text{""};
  bool anim_clip_inspector_rot_euler{true};
  std::string anim_clip_inspector_method_name{""};
  std::string anim_clip_inspector_method_args{""};
  bool anim_clip_inspector_method_args_over_cap{false};

  bool operator==(const FloatingPanelWindowViewModel&) const = default;
};

struct FloatingPanelWindowBinding {
  FloatingPanelWindowViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, FloatingPanelWindowViewModel& vm) {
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
    {
      const float cur = ui.get_inspector_pos_x();
      if (!UiBinding::sameScalar(cur, last.inspector_pos_x)) {
        vm.inspector_pos_x = cur;
        last.inspector_pos_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_pos_y();
      if (!UiBinding::sameScalar(cur, last.inspector_pos_y)) {
        vm.inspector_pos_y = cur;
        last.inspector_pos_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_pos_z();
      if (!UiBinding::sameScalar(cur, last.inspector_pos_z)) {
        vm.inspector_pos_z = cur;
        last.inspector_pos_z = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_rot_x();
      if (!UiBinding::sameScalar(cur, last.inspector_rot_x)) {
        vm.inspector_rot_x = cur;
        last.inspector_rot_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_rot_y();
      if (!UiBinding::sameScalar(cur, last.inspector_rot_y)) {
        vm.inspector_rot_y = cur;
        last.inspector_rot_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_rot_z();
      if (!UiBinding::sameScalar(cur, last.inspector_rot_z)) {
        vm.inspector_rot_z = cur;
        last.inspector_rot_z = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_scale_x();
      if (!UiBinding::sameScalar(cur, last.inspector_scale_x)) {
        vm.inspector_scale_x = cur;
        last.inspector_scale_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_scale_y();
      if (!UiBinding::sameScalar(cur, last.inspector_scale_y)) {
        vm.inspector_scale_y = cur;
        last.inspector_scale_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_scale_z();
      if (!UiBinding::sameScalar(cur, last.inspector_scale_z)) {
        vm.inspector_scale_z = cur;
        last.inspector_scale_z = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_quat_x();
      if (!UiBinding::sameScalar(cur, last.inspector_quat_x)) {
        vm.inspector_quat_x = cur;
        last.inspector_quat_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_quat_y();
      if (!UiBinding::sameScalar(cur, last.inspector_quat_y)) {
        vm.inspector_quat_y = cur;
        last.inspector_quat_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_quat_z();
      if (!UiBinding::sameScalar(cur, last.inspector_quat_z)) {
        vm.inspector_quat_z = cur;
        last.inspector_quat_z = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_quat_w();
      if (!UiBinding::sameScalar(cur, last.inspector_quat_w)) {
        vm.inspector_quat_w = cur;
        last.inspector_quat_w = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_transform_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_transform_expanded)) {
        vm.inspector_transform_expanded = cur;
        last.inspector_transform_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_rotation_edit_mode_euler();
      if (!UiBinding::sameScalar(cur, last.inspector_rotation_edit_mode_euler)) {
        vm.inspector_rotation_edit_mode_euler = cur;
        last.inspector_rotation_edit_mode_euler = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_scale_link_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_scale_link_enabled)) {
        vm.inspector_scale_link_enabled = cur;
        last.inspector_scale_link_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_multi_edit_absolute();
      if (!UiBinding::sameScalar(cur, last.inspector_multi_edit_absolute)) {
        vm.inspector_multi_edit_absolute = cur;
        last.inspector_multi_edit_absolute = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_inspector_behaviour_clip_name_picker_id();
      if (!UiBinding::sameScalar(cur, last.inspector_behaviour_clip_name_picker_id)) {
        vm.inspector_behaviour_clip_name_picker_id = cur;
        last.inspector_behaviour_clip_name_picker_id = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_behaviour_clip_name_picker_key());
      if (!UiBinding::sameScalar(cur, last.inspector_behaviour_clip_name_picker_key)) {
        vm.inspector_behaviour_clip_name_picker_key = cur;
        last.inspector_behaviour_clip_name_picker_key = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_behaviours_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_behaviours_expanded)) {
        vm.inspector_behaviours_expanded = cur;
        last.inspector_behaviours_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_skeleton_modifiers_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_skeleton_modifiers_expanded)) {
        vm.inspector_skeleton_modifiers_expanded = cur;
        last.inspector_skeleton_modifiers_expanded = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_camera_fov();
      if (!UiBinding::sameScalar(cur, last.inspector_camera_fov)) {
        vm.inspector_camera_fov = cur;
        last.inspector_camera_fov = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_camera_near();
      if (!UiBinding::sameScalar(cur, last.inspector_camera_near)) {
        vm.inspector_camera_near = cur;
        last.inspector_camera_near = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_camera_far();
      if (!UiBinding::sameScalar(cur, last.inspector_camera_far)) {
        vm.inspector_camera_far = cur;
        last.inspector_camera_far = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_camera_is_main();
      if (!UiBinding::sameScalar(cur, last.inspector_camera_is_main)) {
        vm.inspector_camera_is_main = cur;
        last.inspector_camera_is_main = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_camera_dof_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_camera_dof_enabled)) {
        vm.inspector_camera_dof_enabled = cur;
        last.inspector_camera_dof_enabled = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_camera_dof_near();
      if (!UiBinding::sameScalar(cur, last.inspector_camera_dof_near)) {
        vm.inspector_camera_dof_near = cur;
        last.inspector_camera_dof_near = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_camera_dof_transition();
      if (!UiBinding::sameScalar(cur, last.inspector_camera_dof_transition)) {
        vm.inspector_camera_dof_transition = cur;
        last.inspector_camera_dof_transition = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_camera_dof_amount();
      if (!UiBinding::sameScalar(cur, last.inspector_camera_dof_amount)) {
        vm.inspector_camera_dof_amount = cur;
        last.inspector_camera_dof_amount = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_camera_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_camera_expanded)) {
        vm.inspector_camera_expanded = cur;
        last.inspector_camera_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_follow_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_enabled)) {
        vm.inspector_follow_enabled = cur;
        last.inspector_follow_enabled = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_follow_mode());
      if (!UiBinding::sameScalar(cur, last.inspector_follow_mode)) {
        vm.inspector_follow_mode = cur;
        last.inspector_follow_mode = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_hybrid_blend();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_hybrid_blend)) {
        vm.inspector_follow_hybrid_blend = cur;
        last.inspector_follow_hybrid_blend = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_smoothing();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_smoothing)) {
        vm.inspector_follow_smoothing = cur;
        last.inspector_follow_smoothing = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_near_arm();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_near_arm)) {
        vm.inspector_follow_near_arm = cur;
        last.inspector_follow_near_arm = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_far_arm();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_far_arm)) {
        vm.inspector_follow_far_arm = cur;
        last.inspector_follow_far_arm = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_near_pitch();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_near_pitch)) {
        vm.inspector_follow_near_pitch = cur;
        last.inspector_follow_near_pitch = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_far_pitch();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_far_pitch)) {
        vm.inspector_follow_far_pitch = cur;
        last.inspector_follow_far_pitch = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_near_fov();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_near_fov)) {
        vm.inspector_follow_near_fov = cur;
        last.inspector_follow_near_fov = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_far_fov();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_far_fov)) {
        vm.inspector_follow_far_fov = cur;
        last.inspector_follow_far_fov = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_look_height();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_look_height)) {
        vm.inspector_follow_look_height = cur;
        last.inspector_follow_look_height = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_zoom_threshold();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_zoom_threshold)) {
        vm.inspector_follow_zoom_threshold = cur;
        last.inspector_follow_zoom_threshold = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_max_tether();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_max_tether)) {
        vm.inspector_follow_max_tether = cur;
        last.inspector_follow_max_tether = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_close_share();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_close_share)) {
        vm.inspector_follow_close_share = cur;
        last.inspector_follow_close_share = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_far_share();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_far_share)) {
        vm.inspector_follow_far_share = cur;
        last.inspector_follow_far_share = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_pan_limit();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_pan_limit)) {
        vm.inspector_follow_pan_limit = cur;
        last.inspector_follow_pan_limit = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_follow_dof_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_dof_enabled)) {
        vm.inspector_follow_dof_enabled = cur;
        last.inspector_follow_dof_enabled = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_dof_transition();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_dof_transition)) {
        vm.inspector_follow_dof_transition = cur;
        last.inspector_follow_dof_transition = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_follow_dof_amount();
      if (!UiBinding::sameScalar(cur, last.inspector_follow_dof_amount)) {
        vm.inspector_follow_dof_amount = cur;
        last.inspector_follow_dof_amount = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_follow_primary_group());
      if (!UiBinding::sameScalar(cur, last.inspector_follow_primary_group)) {
        vm.inspector_follow_primary_group = cur;
        last.inspector_follow_primary_group = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_follow_secondary_group());
      if (!UiBinding::sameScalar(cur, last.inspector_follow_secondary_group)) {
        vm.inspector_follow_secondary_group = cur;
        last.inspector_follow_secondary_group = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_camera_follow_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_camera_follow_expanded)) {
        vm.inspector_camera_follow_expanded = cur;
        last.inspector_camera_follow_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_tether_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_tether_enabled)) {
        vm.inspector_tether_enabled = cur;
        last.inspector_tether_enabled = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_tether_primary_group());
      if (!UiBinding::sameScalar(cur, last.inspector_tether_primary_group)) {
        vm.inspector_tether_primary_group = cur;
        last.inspector_tether_primary_group = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_tether_handler_group());
      if (!UiBinding::sameScalar(cur, last.inspector_tether_handler_group)) {
        vm.inspector_tether_handler_group = cur;
        last.inspector_tether_handler_group = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_tether_pivot_group());
      if (!UiBinding::sameScalar(cur, last.inspector_tether_pivot_group)) {
        vm.inspector_tether_pivot_group = cur;
        last.inspector_tether_pivot_group = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_tether_secured_anchor());
      if (!UiBinding::sameScalar(cur, last.inspector_tether_secured_anchor)) {
        vm.inspector_tether_secured_anchor = cur;
        last.inspector_tether_secured_anchor = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_tether_max_length();
      if (!UiBinding::sameScalar(cur, last.inspector_tether_max_length)) {
        vm.inspector_tether_max_length = cur;
        last.inspector_tether_max_length = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_tether_locking_threshold();
      if (!UiBinding::sameScalar(cur, last.inspector_tether_locking_threshold)) {
        vm.inspector_tether_locking_threshold = cur;
        last.inspector_tether_locking_threshold = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_tether_ribbon_width();
      if (!UiBinding::sameScalar(cur, last.inspector_tether_ribbon_width)) {
        vm.inspector_tether_ribbon_width = cur;
        last.inspector_tether_ribbon_width = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_tether_color_r();
      if (!UiBinding::sameScalar(cur, last.inspector_tether_color_r)) {
        vm.inspector_tether_color_r = cur;
        last.inspector_tether_color_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_tether_color_g();
      if (!UiBinding::sameScalar(cur, last.inspector_tether_color_g)) {
        vm.inspector_tether_color_g = cur;
        last.inspector_tether_color_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_tether_color_b();
      if (!UiBinding::sameScalar(cur, last.inspector_tether_color_b)) {
        vm.inspector_tether_color_b = cur;
        last.inspector_tether_color_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_tether_fixed_height();
      if (!UiBinding::sameScalar(cur, last.inspector_tether_fixed_height)) {
        vm.inspector_tether_fixed_height = cur;
        last.inspector_tether_fixed_height = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_tether_start_secured();
      if (!UiBinding::sameScalar(cur, last.inspector_tether_start_secured)) {
        vm.inspector_tether_start_secured = cur;
        last.inspector_tether_start_secured = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_tether_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_tether_expanded)) {
        vm.inspector_tether_expanded = cur;
        last.inspector_tether_expanded = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_inspector_light_type();
      if (!UiBinding::sameScalar(cur, last.inspector_light_type)) {
        vm.inspector_light_type = cur;
        last.inspector_light_type = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_light_color_r();
      if (!UiBinding::sameScalar(cur, last.inspector_light_color_r)) {
        vm.inspector_light_color_r = cur;
        last.inspector_light_color_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_light_color_g();
      if (!UiBinding::sameScalar(cur, last.inspector_light_color_g)) {
        vm.inspector_light_color_g = cur;
        last.inspector_light_color_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_light_color_b();
      if (!UiBinding::sameScalar(cur, last.inspector_light_color_b)) {
        vm.inspector_light_color_b = cur;
        last.inspector_light_color_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_light_intensity();
      if (!UiBinding::sameScalar(cur, last.inspector_light_intensity)) {
        vm.inspector_light_intensity = cur;
        last.inspector_light_intensity = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_light_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_light_enabled)) {
        vm.inspector_light_enabled = cur;
        last.inspector_light_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_light_negative();
      if (!UiBinding::sameScalar(cur, last.inspector_light_negative)) {
        vm.inspector_light_negative = cur;
        last.inspector_light_negative = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_inspector_light_contribution();
      if (!UiBinding::sameScalar(cur, last.inspector_light_contribution)) {
        vm.inspector_light_contribution = cur;
        last.inspector_light_contribution = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_light_range();
      if (!UiBinding::sameScalar(cur, last.inspector_light_range)) {
        vm.inspector_light_range = cur;
        last.inspector_light_range = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_light_inner_cone();
      if (!UiBinding::sameScalar(cur, last.inspector_light_inner_cone)) {
        vm.inspector_light_inner_cone = cur;
        last.inspector_light_inner_cone = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_light_outer_cone();
      if (!UiBinding::sameScalar(cur, last.inspector_light_outer_cone)) {
        vm.inspector_light_outer_cone = cur;
        last.inspector_light_outer_cone = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_light_width();
      if (!UiBinding::sameScalar(cur, last.inspector_light_width)) {
        vm.inspector_light_width = cur;
        last.inspector_light_width = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_light_height();
      if (!UiBinding::sameScalar(cur, last.inspector_light_height)) {
        vm.inspector_light_height = cur;
        last.inspector_light_height = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_light_volumetric_fog_energy();
      if (!UiBinding::sameScalar(cur, last.inspector_light_volumetric_fog_energy)) {
        vm.inspector_light_volumetric_fog_energy = cur;
        last.inspector_light_volumetric_fog_energy = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_light_linking_text());
      if (!UiBinding::sameScalar(cur, last.inspector_light_linking_text)) {
        vm.inspector_light_linking_text = cur;
        last.inspector_light_linking_text = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_light_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_light_expanded)) {
        vm.inspector_light_expanded = cur;
        last.inspector_light_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_fog_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_enabled)) {
        vm.inspector_fog_enabled = cur;
        last.inspector_fog_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_fog_volumetric_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_volumetric_enabled)) {
        vm.inspector_fog_volumetric_enabled = cur;
        last.inspector_fog_volumetric_enabled = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_density();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_density)) {
        vm.inspector_fog_density = cur;
        last.inspector_fog_density = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_height_falloff();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_height_falloff)) {
        vm.inspector_fog_height_falloff = cur;
        last.inspector_fog_height_falloff = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_view_distance();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_view_distance)) {
        vm.inspector_fog_view_distance = cur;
        last.inspector_fog_view_distance = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_albedo_r();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_albedo_r)) {
        vm.inspector_fog_albedo_r = cur;
        last.inspector_fog_albedo_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_albedo_g();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_albedo_g)) {
        vm.inspector_fog_albedo_g = cur;
        last.inspector_fog_albedo_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_albedo_b();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_albedo_b)) {
        vm.inspector_fog_albedo_b = cur;
        last.inspector_fog_albedo_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_g();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_g)) {
        vm.inspector_fog_g = cur;
        last.inspector_fog_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_emission_r();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_emission_r)) {
        vm.inspector_fog_emission_r = cur;
        last.inspector_fog_emission_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_emission_g();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_emission_g)) {
        vm.inspector_fog_emission_g = cur;
        last.inspector_fog_emission_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_emission_b();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_emission_b)) {
        vm.inspector_fog_emission_b = cur;
        last.inspector_fog_emission_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_emission_energy();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_emission_energy)) {
        vm.inspector_fog_emission_energy = cur;
        last.inspector_fog_emission_energy = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_fog_ambient_inject();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_ambient_inject)) {
        vm.inspector_fog_ambient_inject = cur;
        last.inspector_fog_ambient_inject = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_fog_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_fog_expanded)) {
        vm.inspector_fog_expanded = cur;
        last.inspector_fog_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_env_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_env_enabled)) {
        vm.inspector_env_enabled = cur;
        last.inspector_env_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_env_sky_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_env_sky_enabled)) {
        vm.inspector_env_sky_enabled = cur;
        last.inspector_env_sky_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_env_ssao_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_env_ssao_enabled)) {
        vm.inspector_env_ssao_enabled = cur;
        last.inspector_env_ssao_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_env_sdfgi_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_env_sdfgi_enabled)) {
        vm.inspector_env_sdfgi_enabled = cur;
        last.inspector_env_sdfgi_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_env_glow_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_env_glow_enabled)) {
        vm.inspector_env_glow_enabled = cur;
        last.inspector_env_glow_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_env_lut_enabled();
      if (!UiBinding::sameScalar(cur, last.inspector_env_lut_enabled)) {
        vm.inspector_env_lut_enabled = cur;
        last.inspector_env_lut_enabled = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_inspector_env_tonemap_mode();
      if (!UiBinding::sameScalar(cur, last.inspector_env_tonemap_mode)) {
        vm.inspector_env_tonemap_mode = cur;
        last.inspector_env_tonemap_mode = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_sky_top_r();
      if (!UiBinding::sameScalar(cur, last.inspector_env_sky_top_r)) {
        vm.inspector_env_sky_top_r = cur;
        last.inspector_env_sky_top_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_sky_top_g();
      if (!UiBinding::sameScalar(cur, last.inspector_env_sky_top_g)) {
        vm.inspector_env_sky_top_g = cur;
        last.inspector_env_sky_top_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_sky_top_b();
      if (!UiBinding::sameScalar(cur, last.inspector_env_sky_top_b)) {
        vm.inspector_env_sky_top_b = cur;
        last.inspector_env_sky_top_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_sky_horizon_r();
      if (!UiBinding::sameScalar(cur, last.inspector_env_sky_horizon_r)) {
        vm.inspector_env_sky_horizon_r = cur;
        last.inspector_env_sky_horizon_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_sky_horizon_g();
      if (!UiBinding::sameScalar(cur, last.inspector_env_sky_horizon_g)) {
        vm.inspector_env_sky_horizon_g = cur;
        last.inspector_env_sky_horizon_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_sky_horizon_b();
      if (!UiBinding::sameScalar(cur, last.inspector_env_sky_horizon_b)) {
        vm.inspector_env_sky_horizon_b = cur;
        last.inspector_env_sky_horizon_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_sky_curve();
      if (!UiBinding::sameScalar(cur, last.inspector_env_sky_curve)) {
        vm.inspector_env_sky_curve = cur;
        last.inspector_env_sky_curve = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_sky_energy();
      if (!UiBinding::sameScalar(cur, last.inspector_env_sky_energy)) {
        vm.inspector_env_sky_energy = cur;
        last.inspector_env_sky_energy = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_bg_color_r();
      if (!UiBinding::sameScalar(cur, last.inspector_env_bg_color_r)) {
        vm.inspector_env_bg_color_r = cur;
        last.inspector_env_bg_color_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_bg_color_g();
      if (!UiBinding::sameScalar(cur, last.inspector_env_bg_color_g)) {
        vm.inspector_env_bg_color_g = cur;
        last.inspector_env_bg_color_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_bg_color_b();
      if (!UiBinding::sameScalar(cur, last.inspector_env_bg_color_b)) {
        vm.inspector_env_bg_color_b = cur;
        last.inspector_env_bg_color_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_bg_energy();
      if (!UiBinding::sameScalar(cur, last.inspector_env_bg_energy)) {
        vm.inspector_env_bg_energy = cur;
        last.inspector_env_bg_energy = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_ssao_radius();
      if (!UiBinding::sameScalar(cur, last.inspector_env_ssao_radius)) {
        vm.inspector_env_ssao_radius = cur;
        last.inspector_env_ssao_radius = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_ssao_intensity();
      if (!UiBinding::sameScalar(cur, last.inspector_env_ssao_intensity)) {
        vm.inspector_env_ssao_intensity = cur;
        last.inspector_env_ssao_intensity = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_ssao_power();
      if (!UiBinding::sameScalar(cur, last.inspector_env_ssao_power)) {
        vm.inspector_env_ssao_power = cur;
        last.inspector_env_ssao_power = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_ssao_strength();
      if (!UiBinding::sameScalar(cur, last.inspector_env_ssao_strength)) {
        vm.inspector_env_ssao_strength = cur;
        last.inspector_env_ssao_strength = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_glow_strength();
      if (!UiBinding::sameScalar(cur, last.inspector_env_glow_strength)) {
        vm.inspector_env_glow_strength = cur;
        last.inspector_env_glow_strength = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_glow_bloom();
      if (!UiBinding::sameScalar(cur, last.inspector_env_glow_bloom)) {
        vm.inspector_env_glow_bloom = cur;
        last.inspector_env_glow_bloom = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_env_glow_level3();
      if (!UiBinding::sameScalar(cur, last.inspector_env_glow_level3)) {
        vm.inspector_env_glow_level3 = cur;
        last.inspector_env_glow_level3 = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_env_color_lut_path());
      if (!UiBinding::sameScalar(cur, last.inspector_env_color_lut_path)) {
        vm.inspector_env_color_lut_path = cur;
        last.inspector_env_color_lut_path = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_environment_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_environment_expanded)) {
        vm.inspector_environment_expanded = cur;
        last.inspector_environment_expanded = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_inspector_collider_shape();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_shape)) {
        vm.inspector_collider_shape = cur;
        last.inspector_collider_shape = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_inspector_collider_body();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_body)) {
        vm.inspector_collider_body = cur;
        last.inspector_collider_body = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_collider_layer();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_layer)) {
        vm.inspector_collider_layer = cur;
        last.inspector_collider_layer = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_collider_mask();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_mask)) {
        vm.inspector_collider_mask = cur;
        last.inspector_collider_mask = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_collider_box_x();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_box_x)) {
        vm.inspector_collider_box_x = cur;
        last.inspector_collider_box_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_collider_box_y();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_box_y)) {
        vm.inspector_collider_box_y = cur;
        last.inspector_collider_box_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_collider_box_z();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_box_z)) {
        vm.inspector_collider_box_z = cur;
        last.inspector_collider_box_z = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_collider_sphere_radius();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_sphere_radius)) {
        vm.inspector_collider_sphere_radius = cur;
        last.inspector_collider_sphere_radius = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_collider_capsule_radius();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_capsule_radius)) {
        vm.inspector_collider_capsule_radius = cur;
        last.inspector_collider_capsule_radius = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_collider_capsule_height();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_capsule_height)) {
        vm.inspector_collider_capsule_height = cur;
        last.inspector_collider_capsule_height = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_collider_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_collider_expanded)) {
        vm.inspector_collider_expanded = cur;
        last.inspector_collider_expanded = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_cct_radius();
      if (!UiBinding::sameScalar(cur, last.inspector_cct_radius)) {
        vm.inspector_cct_radius = cur;
        last.inspector_cct_radius = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_cct_height();
      if (!UiBinding::sameScalar(cur, last.inspector_cct_height)) {
        vm.inspector_cct_height = cur;
        last.inspector_cct_height = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_cct_slope_limit();
      if (!UiBinding::sameScalar(cur, last.inspector_cct_slope_limit)) {
        vm.inspector_cct_slope_limit = cur;
        last.inspector_cct_slope_limit = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_cct_step_height();
      if (!UiBinding::sameScalar(cur, last.inspector_cct_step_height)) {
        vm.inspector_cct_step_height = cur;
        last.inspector_cct_step_height = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_cct_snap();
      if (!UiBinding::sameScalar(cur, last.inspector_cct_snap)) {
        vm.inspector_cct_snap = cur;
        last.inspector_cct_snap = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_cct_skin();
      if (!UiBinding::sameScalar(cur, last.inspector_cct_skin)) {
        vm.inspector_cct_skin = cur;
        last.inspector_cct_skin = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_inspector_cct_mask();
      if (!UiBinding::sameScalar(cur, last.inspector_cct_mask)) {
        vm.inspector_cct_mask = cur;
        last.inspector_cct_mask = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_character_controller_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_character_controller_expanded)) {
        vm.inspector_character_controller_expanded = cur;
        last.inspector_character_controller_expanded = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_inspector_groups_text());
      if (!UiBinding::sameScalar(cur, last.inspector_groups_text)) {
        vm.inspector_groups_text = cur;
        last.inspector_groups_text = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_clip_picker_open();
      if (!UiBinding::sameScalar(cur, last.inspector_clip_picker_open)) {
        vm.inspector_clip_picker_open = cur;
        last.inspector_clip_picker_open = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_inspector_animation_player_expanded();
      if (!UiBinding::sameScalar(cur, last.inspector_animation_player_expanded)) {
        vm.inspector_animation_player_expanded = cur;
        last.inspector_animation_player_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_mesh_expand_hierarchy();
      if (!UiBinding::sameScalar(cur, last.mesh_expand_hierarchy)) {
        vm.mesh_expand_hierarchy = cur;
        last.mesh_expand_hierarchy = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_mesh_material_unlit();
      if (!UiBinding::sameScalar(cur, last.mesh_material_unlit)) {
        vm.mesh_material_unlit = cur;
        last.mesh_material_unlit = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_mesh_material_double_sided();
      if (!UiBinding::sameScalar(cur, last.mesh_material_double_sided)) {
        vm.mesh_material_double_sided = cur;
        last.mesh_material_double_sided = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_base_color_r();
      if (!UiBinding::sameScalar(cur, last.mesh_base_color_r)) {
        vm.mesh_base_color_r = cur;
        last.mesh_base_color_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_base_color_g();
      if (!UiBinding::sameScalar(cur, last.mesh_base_color_g)) {
        vm.mesh_base_color_g = cur;
        last.mesh_base_color_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_base_color_b();
      if (!UiBinding::sameScalar(cur, last.mesh_base_color_b)) {
        vm.mesh_base_color_b = cur;
        last.mesh_base_color_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_base_color_a();
      if (!UiBinding::sameScalar(cur, last.mesh_base_color_a)) {
        vm.mesh_base_color_a = cur;
        last.mesh_base_color_a = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_metallic();
      if (!UiBinding::sameScalar(cur, last.mesh_metallic)) {
        vm.mesh_metallic = cur;
        last.mesh_metallic = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_roughness();
      if (!UiBinding::sameScalar(cur, last.mesh_roughness)) {
        vm.mesh_roughness = cur;
        last.mesh_roughness = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_ambient_r();
      if (!UiBinding::sameScalar(cur, last.mesh_ambient_r)) {
        vm.mesh_ambient_r = cur;
        last.mesh_ambient_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_ambient_g();
      if (!UiBinding::sameScalar(cur, last.mesh_ambient_g)) {
        vm.mesh_ambient_g = cur;
        last.mesh_ambient_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_ambient_b();
      if (!UiBinding::sameScalar(cur, last.mesh_ambient_b)) {
        vm.mesh_ambient_b = cur;
        last.mesh_ambient_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_diffuse_r();
      if (!UiBinding::sameScalar(cur, last.mesh_diffuse_r)) {
        vm.mesh_diffuse_r = cur;
        last.mesh_diffuse_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_diffuse_g();
      if (!UiBinding::sameScalar(cur, last.mesh_diffuse_g)) {
        vm.mesh_diffuse_g = cur;
        last.mesh_diffuse_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_diffuse_b();
      if (!UiBinding::sameScalar(cur, last.mesh_diffuse_b)) {
        vm.mesh_diffuse_b = cur;
        last.mesh_diffuse_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_specular_r();
      if (!UiBinding::sameScalar(cur, last.mesh_specular_r)) {
        vm.mesh_specular_r = cur;
        last.mesh_specular_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_specular_g();
      if (!UiBinding::sameScalar(cur, last.mesh_specular_g)) {
        vm.mesh_specular_g = cur;
        last.mesh_specular_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_specular_b();
      if (!UiBinding::sameScalar(cur, last.mesh_specular_b)) {
        vm.mesh_specular_b = cur;
        last.mesh_specular_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_mesh_shininess();
      if (!UiBinding::sameScalar(cur, last.mesh_shininess)) {
        vm.mesh_shininess = cur;
        last.mesh_shininess = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_browser_selected_grid_path());
      if (!UiBinding::sameScalar(cur, last.browser_selected_grid_path)) {
        vm.browser_selected_grid_path = cur;
        last.browser_selected_grid_path = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_browser_thumb_size();
      if (!UiBinding::sameScalar(cur, last.browser_thumb_size)) {
        vm.browser_thumb_size = cur;
        last.browser_thumb_size = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_browser_details_view();
      if (!UiBinding::sameScalar(cur, last.browser_details_view)) {
        vm.browser_details_view = cur;
        last.browser_details_view = cur;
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
      const int cur = ui.get_filesystem_history_subtab();
      if (!UiBinding::sameScalar(cur, last.filesystem_history_subtab)) {
        vm.filesystem_history_subtab = cur;
        last.filesystem_history_subtab = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_console_selected_index();
      if (!UiBinding::sameScalar(cur, last.console_selected_index)) {
        vm.console_selected_index = cur;
        last.console_selected_index = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_console_detail_text());
      if (!UiBinding::sameScalar(cur, last.console_detail_text)) {
        vm.console_detail_text = cur;
        last.console_detail_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_console_detail_stack());
      if (!UiBinding::sameScalar(cur, last.console_detail_stack)) {
        vm.console_detail_stack = cur;
        last.console_detail_stack = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_console_collapse();
      if (!UiBinding::sameScalar(cur, last.console_collapse)) {
        vm.console_collapse = cur;
        last.console_collapse = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_console_clear_on_play();
      if (!UiBinding::sameScalar(cur, last.console_clear_on_play)) {
        vm.console_clear_on_play = cur;
        last.console_clear_on_play = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_console_error_pause();
      if (!UiBinding::sameScalar(cur, last.console_error_pause)) {
        vm.console_error_pause = cur;
        last.console_error_pause = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_console_filter_log();
      if (!UiBinding::sameScalar(cur, last.console_filter_log)) {
        vm.console_filter_log = cur;
        last.console_filter_log = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_console_filter_warning();
      if (!UiBinding::sameScalar(cur, last.console_filter_warning)) {
        vm.console_filter_warning = cur;
        last.console_filter_warning = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_console_filter_error();
      if (!UiBinding::sameScalar(cur, last.console_filter_error)) {
        vm.console_filter_error = cur;
        last.console_filter_error = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_console_search_text());
      if (!UiBinding::sameScalar(cur, last.console_search_text)) {
        vm.console_search_text = cur;
        last.console_search_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_browser_inline_rename_path());
      if (!UiBinding::sameScalar(cur, last.browser_inline_rename_path)) {
        vm.browser_inline_rename_path = cur;
        last.browser_inline_rename_path = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_browser_inline_rename_buffer());
      if (!UiBinding::sameScalar(cur, last.browser_inline_rename_buffer)) {
        vm.browser_inline_rename_buffer = cur;
        last.browser_inline_rename_buffer = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_anim_preview_time_scale();
      if (!UiBinding::sameScalar(cur, last.anim_preview_time_scale)) {
        vm.anim_preview_time_scale = cur;
        last.anim_preview_time_scale = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_anim_preview_fire_target());
      if (!UiBinding::sameScalar(cur, last.anim_preview_fire_target)) {
        vm.anim_preview_fire_target = cur;
        last.anim_preview_fire_target = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_anim_preview_anatomy_filter());
      if (!UiBinding::sameScalar(cur, last.anim_preview_anatomy_filter)) {
        vm.anim_preview_anatomy_filter = cur;
        last.anim_preview_anatomy_filter = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_anim_clip_inspector_time_text());
      if (!UiBinding::sameScalar(cur, last.anim_clip_inspector_time_text)) {
        vm.anim_clip_inspector_time_text = cur;
        last.anim_clip_inspector_time_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_anim_clip_inspector_x_text());
      if (!UiBinding::sameScalar(cur, last.anim_clip_inspector_x_text)) {
        vm.anim_clip_inspector_x_text = cur;
        last.anim_clip_inspector_x_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_anim_clip_inspector_y_text());
      if (!UiBinding::sameScalar(cur, last.anim_clip_inspector_y_text)) {
        vm.anim_clip_inspector_y_text = cur;
        last.anim_clip_inspector_y_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_anim_clip_inspector_z_text());
      if (!UiBinding::sameScalar(cur, last.anim_clip_inspector_z_text)) {
        vm.anim_clip_inspector_z_text = cur;
        last.anim_clip_inspector_z_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_anim_clip_inspector_w_text());
      if (!UiBinding::sameScalar(cur, last.anim_clip_inspector_w_text)) {
        vm.anim_clip_inspector_w_text = cur;
        last.anim_clip_inspector_w_text = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_anim_clip_inspector_method_name());
      if (!UiBinding::sameScalar(cur, last.anim_clip_inspector_method_name)) {
        vm.anim_clip_inspector_method_name = cur;
        last.anim_clip_inspector_method_name = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_anim_clip_inspector_method_args());
      if (!UiBinding::sameScalar(cur, last.anim_clip_inspector_method_args)) {
        vm.anim_clip_inspector_method_args = cur;
        last.anim_clip_inspector_method_args = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const FloatingPanelWindowViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.node_id, last.node_id)) {
      ui.set_node_id(vm.node_id);
      last.node_id = vm.node_id;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.panel_kind, last.panel_kind)) {
      ui.set_panel_kind(vm.panel_kind);
      last.panel_kind = vm.panel_kind;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.title_text, last.title_text)) {
      ui.set_title_text(UiBinding::toUiString(vm.title_text));
      last.title_text = vm.title_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.extension_hot_has_image, last.extension_hot_has_image)) {
      ui.set_extension_hot_has_image(vm.extension_hot_has_image);
      last.extension_hot_has_image = vm.extension_hot_has_image;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.extension_hot_error, last.extension_hot_error)) {
      ui.set_extension_hot_error(UiBinding::toUiString(vm.extension_hot_error));
      last.extension_hot_error = vm.extension_hot_error;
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
    if (!initialized || !UiBinding::sameScalar(vm.external_panel_has_image, last.external_panel_has_image)) {
      ui.set_external_panel_has_image(vm.external_panel_has_image);
      last.external_panel_has_image = vm.external_panel_has_image;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.external_panel_error, last.external_panel_error)) {
      ui.set_external_panel_error(UiBinding::toUiString(vm.external_panel_error));
      last.external_panel_error = vm.external_panel_error;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.slint_preview_selected_index, last.slint_preview_selected_index)) {
      ui.set_slint_preview_selected_index(vm.slint_preview_selected_index);
      last.slint_preview_selected_index = vm.slint_preview_selected_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.slint_preview_has_image, last.slint_preview_has_image)) {
      ui.set_slint_preview_has_image(vm.slint_preview_has_image);
      last.slint_preview_has_image = vm.slint_preview_has_image;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.slint_preview_error, last.slint_preview_error)) {
      ui.set_slint_preview_error(UiBinding::toUiString(vm.slint_preview_error));
      last.slint_preview_error = vm.slint_preview_error;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.slint_preview_status, last.slint_preview_status)) {
      ui.set_slint_preview_status(UiBinding::toUiString(vm.slint_preview_status));
      last.slint_preview_status = vm.slint_preview_status;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.slint_preview_node, last.slint_preview_node)) {
      ui.set_slint_preview_node(vm.slint_preview_node);
      last.slint_preview_node = vm.slint_preview_node;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.slint_preview_node_label, last.slint_preview_node_label)) {
      ui.set_slint_preview_node_label(UiBinding::toUiString(vm.slint_preview_node_label));
      last.slint_preview_node_label = vm.slint_preview_node_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.slint_preview_dirty, last.slint_preview_dirty)) {
      ui.set_slint_preview_dirty(vm.slint_preview_dirty);
      last.slint_preview_dirty = vm.slint_preview_dirty;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.slint_preview_switch_ask, last.slint_preview_switch_ask)) {
      ui.set_slint_preview_switch_ask(vm.slint_preview_switch_ask);
      last.slint_preview_switch_ask = vm.slint_preview_switch_ask;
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
    if (!initialized || !UiBinding::sameScalar(vm.hierarchy_selected_entity_id, last.hierarchy_selected_entity_id)) {
      ui.set_hierarchy_selected_entity_id(vm.hierarchy_selected_entity_id);
      last.hierarchy_selected_entity_id = vm.hierarchy_selected_entity_id;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.hierarchy_scene_display_name, last.hierarchy_scene_display_name)) {
      ui.set_hierarchy_scene_display_name(UiBinding::toUiString(vm.hierarchy_scene_display_name));
      last.hierarchy_scene_display_name = vm.hierarchy_scene_display_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_selection, last.inspector_has_selection)) {
      ui.set_inspector_has_selection(vm.inspector_has_selection);
      last.inspector_has_selection = vm.inspector_has_selection;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_entity_name, last.inspector_entity_name)) {
      ui.set_inspector_entity_name(UiBinding::toUiString(vm.inspector_entity_name));
      last.inspector_entity_name = vm.inspector_entity_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_object_active, last.inspector_object_active)) {
      ui.set_inspector_object_active(vm.inspector_object_active);
      last.inspector_object_active = vm.inspector_object_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_object_active_mixed, last.inspector_object_active_mixed)) {
      ui.set_inspector_object_active_mixed(vm.inspector_object_active_mixed);
      last.inspector_object_active_mixed = vm.inspector_object_active_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_pos_x, last.inspector_pos_x)) {
      ui.set_inspector_pos_x(vm.inspector_pos_x);
      last.inspector_pos_x = vm.inspector_pos_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_pos_y, last.inspector_pos_y)) {
      ui.set_inspector_pos_y(vm.inspector_pos_y);
      last.inspector_pos_y = vm.inspector_pos_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_pos_z, last.inspector_pos_z)) {
      ui.set_inspector_pos_z(vm.inspector_pos_z);
      last.inspector_pos_z = vm.inspector_pos_z;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_rot_x, last.inspector_rot_x)) {
      ui.set_inspector_rot_x(vm.inspector_rot_x);
      last.inspector_rot_x = vm.inspector_rot_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_rot_y, last.inspector_rot_y)) {
      ui.set_inspector_rot_y(vm.inspector_rot_y);
      last.inspector_rot_y = vm.inspector_rot_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_rot_z, last.inspector_rot_z)) {
      ui.set_inspector_rot_z(vm.inspector_rot_z);
      last.inspector_rot_z = vm.inspector_rot_z;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_scale_x, last.inspector_scale_x)) {
      ui.set_inspector_scale_x(vm.inspector_scale_x);
      last.inspector_scale_x = vm.inspector_scale_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_scale_y, last.inspector_scale_y)) {
      ui.set_inspector_scale_y(vm.inspector_scale_y);
      last.inspector_scale_y = vm.inspector_scale_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_scale_z, last.inspector_scale_z)) {
      ui.set_inspector_scale_z(vm.inspector_scale_z);
      last.inspector_scale_z = vm.inspector_scale_z;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_quat_x, last.inspector_quat_x)) {
      ui.set_inspector_quat_x(vm.inspector_quat_x);
      last.inspector_quat_x = vm.inspector_quat_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_quat_y, last.inspector_quat_y)) {
      ui.set_inspector_quat_y(vm.inspector_quat_y);
      last.inspector_quat_y = vm.inspector_quat_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_quat_z, last.inspector_quat_z)) {
      ui.set_inspector_quat_z(vm.inspector_quat_z);
      last.inspector_quat_z = vm.inspector_quat_z;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_quat_w, last.inspector_quat_w)) {
      ui.set_inspector_quat_w(vm.inspector_quat_w);
      last.inspector_quat_w = vm.inspector_quat_w;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_pos_x_mixed, last.inspector_pos_x_mixed)) {
      ui.set_inspector_pos_x_mixed(vm.inspector_pos_x_mixed);
      last.inspector_pos_x_mixed = vm.inspector_pos_x_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_pos_y_mixed, last.inspector_pos_y_mixed)) {
      ui.set_inspector_pos_y_mixed(vm.inspector_pos_y_mixed);
      last.inspector_pos_y_mixed = vm.inspector_pos_y_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_pos_z_mixed, last.inspector_pos_z_mixed)) {
      ui.set_inspector_pos_z_mixed(vm.inspector_pos_z_mixed);
      last.inspector_pos_z_mixed = vm.inspector_pos_z_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_rot_x_mixed, last.inspector_rot_x_mixed)) {
      ui.set_inspector_rot_x_mixed(vm.inspector_rot_x_mixed);
      last.inspector_rot_x_mixed = vm.inspector_rot_x_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_rot_y_mixed, last.inspector_rot_y_mixed)) {
      ui.set_inspector_rot_y_mixed(vm.inspector_rot_y_mixed);
      last.inspector_rot_y_mixed = vm.inspector_rot_y_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_rot_z_mixed, last.inspector_rot_z_mixed)) {
      ui.set_inspector_rot_z_mixed(vm.inspector_rot_z_mixed);
      last.inspector_rot_z_mixed = vm.inspector_rot_z_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_scale_x_mixed, last.inspector_scale_x_mixed)) {
      ui.set_inspector_scale_x_mixed(vm.inspector_scale_x_mixed);
      last.inspector_scale_x_mixed = vm.inspector_scale_x_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_scale_y_mixed, last.inspector_scale_y_mixed)) {
      ui.set_inspector_scale_y_mixed(vm.inspector_scale_y_mixed);
      last.inspector_scale_y_mixed = vm.inspector_scale_y_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_scale_z_mixed, last.inspector_scale_z_mixed)) {
      ui.set_inspector_scale_z_mixed(vm.inspector_scale_z_mixed);
      last.inspector_scale_z_mixed = vm.inspector_scale_z_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_transform_expanded, last.inspector_transform_expanded)) {
      ui.set_inspector_transform_expanded(vm.inspector_transform_expanded);
      last.inspector_transform_expanded = vm.inspector_transform_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_rotation_edit_mode_euler, last.inspector_rotation_edit_mode_euler)) {
      ui.set_inspector_rotation_edit_mode_euler(vm.inspector_rotation_edit_mode_euler);
      last.inspector_rotation_edit_mode_euler = vm.inspector_rotation_edit_mode_euler;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_scale_link_enabled, last.inspector_scale_link_enabled)) {
      ui.set_inspector_scale_link_enabled(vm.inspector_scale_link_enabled);
      last.inspector_scale_link_enabled = vm.inspector_scale_link_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_multi_edit_visible, last.inspector_multi_edit_visible)) {
      ui.set_inspector_multi_edit_visible(vm.inspector_multi_edit_visible);
      last.inspector_multi_edit_visible = vm.inspector_multi_edit_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_multi_edit_absolute, last.inspector_multi_edit_absolute)) {
      ui.set_inspector_multi_edit_absolute(vm.inspector_multi_edit_absolute);
      last.inspector_multi_edit_absolute = vm.inspector_multi_edit_absolute;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_behaviour_clip_name_picker_id, last.inspector_behaviour_clip_name_picker_id)) {
      ui.set_inspector_behaviour_clip_name_picker_id(vm.inspector_behaviour_clip_name_picker_id);
      last.inspector_behaviour_clip_name_picker_id = vm.inspector_behaviour_clip_name_picker_id;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_behaviour_clip_name_picker_key, last.inspector_behaviour_clip_name_picker_key)) {
      ui.set_inspector_behaviour_clip_name_picker_key(UiBinding::toUiString(vm.inspector_behaviour_clip_name_picker_key));
      last.inspector_behaviour_clip_name_picker_key = vm.inspector_behaviour_clip_name_picker_key;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_behaviours_expanded, last.inspector_behaviours_expanded)) {
      ui.set_inspector_behaviours_expanded(vm.inspector_behaviours_expanded);
      last.inspector_behaviours_expanded = vm.inspector_behaviours_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_skeleton_modifiers_expanded, last.inspector_skeleton_modifiers_expanded)) {
      ui.set_inspector_skeleton_modifiers_expanded(vm.inspector_skeleton_modifiers_expanded);
      last.inspector_skeleton_modifiers_expanded = vm.inspector_skeleton_modifiers_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_camera, last.inspector_has_camera)) {
      ui.set_inspector_has_camera(vm.inspector_has_camera);
      last.inspector_has_camera = vm.inspector_has_camera;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_camera_fov, last.inspector_camera_fov)) {
      ui.set_inspector_camera_fov(vm.inspector_camera_fov);
      last.inspector_camera_fov = vm.inspector_camera_fov;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_camera_near, last.inspector_camera_near)) {
      ui.set_inspector_camera_near(vm.inspector_camera_near);
      last.inspector_camera_near = vm.inspector_camera_near;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_camera_far, last.inspector_camera_far)) {
      ui.set_inspector_camera_far(vm.inspector_camera_far);
      last.inspector_camera_far = vm.inspector_camera_far;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_camera_is_main, last.inspector_camera_is_main)) {
      ui.set_inspector_camera_is_main(vm.inspector_camera_is_main);
      last.inspector_camera_is_main = vm.inspector_camera_is_main;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_camera_dof_enabled, last.inspector_camera_dof_enabled)) {
      ui.set_inspector_camera_dof_enabled(vm.inspector_camera_dof_enabled);
      last.inspector_camera_dof_enabled = vm.inspector_camera_dof_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_camera_dof_near, last.inspector_camera_dof_near)) {
      ui.set_inspector_camera_dof_near(vm.inspector_camera_dof_near);
      last.inspector_camera_dof_near = vm.inspector_camera_dof_near;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_camera_dof_transition, last.inspector_camera_dof_transition)) {
      ui.set_inspector_camera_dof_transition(vm.inspector_camera_dof_transition);
      last.inspector_camera_dof_transition = vm.inspector_camera_dof_transition;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_camera_dof_amount, last.inspector_camera_dof_amount)) {
      ui.set_inspector_camera_dof_amount(vm.inspector_camera_dof_amount);
      last.inspector_camera_dof_amount = vm.inspector_camera_dof_amount;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_camera_expanded, last.inspector_camera_expanded)) {
      ui.set_inspector_camera_expanded(vm.inspector_camera_expanded);
      last.inspector_camera_expanded = vm.inspector_camera_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_camera_follow, last.inspector_has_camera_follow)) {
      ui.set_inspector_has_camera_follow(vm.inspector_has_camera_follow);
      last.inspector_has_camera_follow = vm.inspector_has_camera_follow;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_enabled, last.inspector_follow_enabled)) {
      ui.set_inspector_follow_enabled(vm.inspector_follow_enabled);
      last.inspector_follow_enabled = vm.inspector_follow_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_mode, last.inspector_follow_mode)) {
      ui.set_inspector_follow_mode(UiBinding::toUiString(vm.inspector_follow_mode));
      last.inspector_follow_mode = vm.inspector_follow_mode;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_hybrid_blend, last.inspector_follow_hybrid_blend)) {
      ui.set_inspector_follow_hybrid_blend(vm.inspector_follow_hybrid_blend);
      last.inspector_follow_hybrid_blend = vm.inspector_follow_hybrid_blend;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_smoothing, last.inspector_follow_smoothing)) {
      ui.set_inspector_follow_smoothing(vm.inspector_follow_smoothing);
      last.inspector_follow_smoothing = vm.inspector_follow_smoothing;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_near_arm, last.inspector_follow_near_arm)) {
      ui.set_inspector_follow_near_arm(vm.inspector_follow_near_arm);
      last.inspector_follow_near_arm = vm.inspector_follow_near_arm;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_far_arm, last.inspector_follow_far_arm)) {
      ui.set_inspector_follow_far_arm(vm.inspector_follow_far_arm);
      last.inspector_follow_far_arm = vm.inspector_follow_far_arm;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_near_pitch, last.inspector_follow_near_pitch)) {
      ui.set_inspector_follow_near_pitch(vm.inspector_follow_near_pitch);
      last.inspector_follow_near_pitch = vm.inspector_follow_near_pitch;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_far_pitch, last.inspector_follow_far_pitch)) {
      ui.set_inspector_follow_far_pitch(vm.inspector_follow_far_pitch);
      last.inspector_follow_far_pitch = vm.inspector_follow_far_pitch;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_near_fov, last.inspector_follow_near_fov)) {
      ui.set_inspector_follow_near_fov(vm.inspector_follow_near_fov);
      last.inspector_follow_near_fov = vm.inspector_follow_near_fov;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_far_fov, last.inspector_follow_far_fov)) {
      ui.set_inspector_follow_far_fov(vm.inspector_follow_far_fov);
      last.inspector_follow_far_fov = vm.inspector_follow_far_fov;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_look_height, last.inspector_follow_look_height)) {
      ui.set_inspector_follow_look_height(vm.inspector_follow_look_height);
      last.inspector_follow_look_height = vm.inspector_follow_look_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_zoom_threshold, last.inspector_follow_zoom_threshold)) {
      ui.set_inspector_follow_zoom_threshold(vm.inspector_follow_zoom_threshold);
      last.inspector_follow_zoom_threshold = vm.inspector_follow_zoom_threshold;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_max_tether, last.inspector_follow_max_tether)) {
      ui.set_inspector_follow_max_tether(vm.inspector_follow_max_tether);
      last.inspector_follow_max_tether = vm.inspector_follow_max_tether;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_close_share, last.inspector_follow_close_share)) {
      ui.set_inspector_follow_close_share(vm.inspector_follow_close_share);
      last.inspector_follow_close_share = vm.inspector_follow_close_share;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_far_share, last.inspector_follow_far_share)) {
      ui.set_inspector_follow_far_share(vm.inspector_follow_far_share);
      last.inspector_follow_far_share = vm.inspector_follow_far_share;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_pan_limit, last.inspector_follow_pan_limit)) {
      ui.set_inspector_follow_pan_limit(vm.inspector_follow_pan_limit);
      last.inspector_follow_pan_limit = vm.inspector_follow_pan_limit;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_dof_enabled, last.inspector_follow_dof_enabled)) {
      ui.set_inspector_follow_dof_enabled(vm.inspector_follow_dof_enabled);
      last.inspector_follow_dof_enabled = vm.inspector_follow_dof_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_dof_transition, last.inspector_follow_dof_transition)) {
      ui.set_inspector_follow_dof_transition(vm.inspector_follow_dof_transition);
      last.inspector_follow_dof_transition = vm.inspector_follow_dof_transition;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_dof_amount, last.inspector_follow_dof_amount)) {
      ui.set_inspector_follow_dof_amount(vm.inspector_follow_dof_amount);
      last.inspector_follow_dof_amount = vm.inspector_follow_dof_amount;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_primary_group, last.inspector_follow_primary_group)) {
      ui.set_inspector_follow_primary_group(UiBinding::toUiString(vm.inspector_follow_primary_group));
      last.inspector_follow_primary_group = vm.inspector_follow_primary_group;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_follow_secondary_group, last.inspector_follow_secondary_group)) {
      ui.set_inspector_follow_secondary_group(UiBinding::toUiString(vm.inspector_follow_secondary_group));
      last.inspector_follow_secondary_group = vm.inspector_follow_secondary_group;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_camera_follow_expanded, last.inspector_camera_follow_expanded)) {
      ui.set_inspector_camera_follow_expanded(vm.inspector_camera_follow_expanded);
      last.inspector_camera_follow_expanded = vm.inspector_camera_follow_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_tether, last.inspector_has_tether)) {
      ui.set_inspector_has_tether(vm.inspector_has_tether);
      last.inspector_has_tether = vm.inspector_has_tether;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_enabled, last.inspector_tether_enabled)) {
      ui.set_inspector_tether_enabled(vm.inspector_tether_enabled);
      last.inspector_tether_enabled = vm.inspector_tether_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_primary_group, last.inspector_tether_primary_group)) {
      ui.set_inspector_tether_primary_group(UiBinding::toUiString(vm.inspector_tether_primary_group));
      last.inspector_tether_primary_group = vm.inspector_tether_primary_group;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_handler_group, last.inspector_tether_handler_group)) {
      ui.set_inspector_tether_handler_group(UiBinding::toUiString(vm.inspector_tether_handler_group));
      last.inspector_tether_handler_group = vm.inspector_tether_handler_group;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_pivot_group, last.inspector_tether_pivot_group)) {
      ui.set_inspector_tether_pivot_group(UiBinding::toUiString(vm.inspector_tether_pivot_group));
      last.inspector_tether_pivot_group = vm.inspector_tether_pivot_group;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_secured_anchor, last.inspector_tether_secured_anchor)) {
      ui.set_inspector_tether_secured_anchor(UiBinding::toUiString(vm.inspector_tether_secured_anchor));
      last.inspector_tether_secured_anchor = vm.inspector_tether_secured_anchor;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_max_length, last.inspector_tether_max_length)) {
      ui.set_inspector_tether_max_length(vm.inspector_tether_max_length);
      last.inspector_tether_max_length = vm.inspector_tether_max_length;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_locking_threshold, last.inspector_tether_locking_threshold)) {
      ui.set_inspector_tether_locking_threshold(vm.inspector_tether_locking_threshold);
      last.inspector_tether_locking_threshold = vm.inspector_tether_locking_threshold;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_ribbon_width, last.inspector_tether_ribbon_width)) {
      ui.set_inspector_tether_ribbon_width(vm.inspector_tether_ribbon_width);
      last.inspector_tether_ribbon_width = vm.inspector_tether_ribbon_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_color_r, last.inspector_tether_color_r)) {
      ui.set_inspector_tether_color_r(vm.inspector_tether_color_r);
      last.inspector_tether_color_r = vm.inspector_tether_color_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_color_g, last.inspector_tether_color_g)) {
      ui.set_inspector_tether_color_g(vm.inspector_tether_color_g);
      last.inspector_tether_color_g = vm.inspector_tether_color_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_color_b, last.inspector_tether_color_b)) {
      ui.set_inspector_tether_color_b(vm.inspector_tether_color_b);
      last.inspector_tether_color_b = vm.inspector_tether_color_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_fixed_height, last.inspector_tether_fixed_height)) {
      ui.set_inspector_tether_fixed_height(vm.inspector_tether_fixed_height);
      last.inspector_tether_fixed_height = vm.inspector_tether_fixed_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_start_secured, last.inspector_tether_start_secured)) {
      ui.set_inspector_tether_start_secured(vm.inspector_tether_start_secured);
      last.inspector_tether_start_secured = vm.inspector_tether_start_secured;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_tether_expanded, last.inspector_tether_expanded)) {
      ui.set_inspector_tether_expanded(vm.inspector_tether_expanded);
      last.inspector_tether_expanded = vm.inspector_tether_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_light, last.inspector_has_light)) {
      ui.set_inspector_has_light(vm.inspector_has_light);
      last.inspector_has_light = vm.inspector_has_light;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_type, last.inspector_light_type)) {
      ui.set_inspector_light_type(vm.inspector_light_type);
      last.inspector_light_type = vm.inspector_light_type;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_color_r, last.inspector_light_color_r)) {
      ui.set_inspector_light_color_r(vm.inspector_light_color_r);
      last.inspector_light_color_r = vm.inspector_light_color_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_color_g, last.inspector_light_color_g)) {
      ui.set_inspector_light_color_g(vm.inspector_light_color_g);
      last.inspector_light_color_g = vm.inspector_light_color_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_color_b, last.inspector_light_color_b)) {
      ui.set_inspector_light_color_b(vm.inspector_light_color_b);
      last.inspector_light_color_b = vm.inspector_light_color_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_intensity, last.inspector_light_intensity)) {
      ui.set_inspector_light_intensity(vm.inspector_light_intensity);
      last.inspector_light_intensity = vm.inspector_light_intensity;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_enabled, last.inspector_light_enabled)) {
      ui.set_inspector_light_enabled(vm.inspector_light_enabled);
      last.inspector_light_enabled = vm.inspector_light_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_negative, last.inspector_light_negative)) {
      ui.set_inspector_light_negative(vm.inspector_light_negative);
      last.inspector_light_negative = vm.inspector_light_negative;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_contribution, last.inspector_light_contribution)) {
      ui.set_inspector_light_contribution(vm.inspector_light_contribution);
      last.inspector_light_contribution = vm.inspector_light_contribution;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_range, last.inspector_light_range)) {
      ui.set_inspector_light_range(vm.inspector_light_range);
      last.inspector_light_range = vm.inspector_light_range;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_inner_cone, last.inspector_light_inner_cone)) {
      ui.set_inspector_light_inner_cone(vm.inspector_light_inner_cone);
      last.inspector_light_inner_cone = vm.inspector_light_inner_cone;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_outer_cone, last.inspector_light_outer_cone)) {
      ui.set_inspector_light_outer_cone(vm.inspector_light_outer_cone);
      last.inspector_light_outer_cone = vm.inspector_light_outer_cone;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_width, last.inspector_light_width)) {
      ui.set_inspector_light_width(vm.inspector_light_width);
      last.inspector_light_width = vm.inspector_light_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_height, last.inspector_light_height)) {
      ui.set_inspector_light_height(vm.inspector_light_height);
      last.inspector_light_height = vm.inspector_light_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_volumetric_fog_energy, last.inspector_light_volumetric_fog_energy)) {
      ui.set_inspector_light_volumetric_fog_energy(vm.inspector_light_volumetric_fog_energy);
      last.inspector_light_volumetric_fog_energy = vm.inspector_light_volumetric_fog_energy;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_linking_text, last.inspector_light_linking_text)) {
      ui.set_inspector_light_linking_text(UiBinding::toUiString(vm.inspector_light_linking_text));
      last.inspector_light_linking_text = vm.inspector_light_linking_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_light_expanded, last.inspector_light_expanded)) {
      ui.set_inspector_light_expanded(vm.inspector_light_expanded);
      last.inspector_light_expanded = vm.inspector_light_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_fog, last.inspector_has_fog)) {
      ui.set_inspector_has_fog(vm.inspector_has_fog);
      last.inspector_has_fog = vm.inspector_has_fog;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_enabled, last.inspector_fog_enabled)) {
      ui.set_inspector_fog_enabled(vm.inspector_fog_enabled);
      last.inspector_fog_enabled = vm.inspector_fog_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_volumetric_enabled, last.inspector_fog_volumetric_enabled)) {
      ui.set_inspector_fog_volumetric_enabled(vm.inspector_fog_volumetric_enabled);
      last.inspector_fog_volumetric_enabled = vm.inspector_fog_volumetric_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_density, last.inspector_fog_density)) {
      ui.set_inspector_fog_density(vm.inspector_fog_density);
      last.inspector_fog_density = vm.inspector_fog_density;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_height_falloff, last.inspector_fog_height_falloff)) {
      ui.set_inspector_fog_height_falloff(vm.inspector_fog_height_falloff);
      last.inspector_fog_height_falloff = vm.inspector_fog_height_falloff;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_view_distance, last.inspector_fog_view_distance)) {
      ui.set_inspector_fog_view_distance(vm.inspector_fog_view_distance);
      last.inspector_fog_view_distance = vm.inspector_fog_view_distance;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_albedo_r, last.inspector_fog_albedo_r)) {
      ui.set_inspector_fog_albedo_r(vm.inspector_fog_albedo_r);
      last.inspector_fog_albedo_r = vm.inspector_fog_albedo_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_albedo_g, last.inspector_fog_albedo_g)) {
      ui.set_inspector_fog_albedo_g(vm.inspector_fog_albedo_g);
      last.inspector_fog_albedo_g = vm.inspector_fog_albedo_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_albedo_b, last.inspector_fog_albedo_b)) {
      ui.set_inspector_fog_albedo_b(vm.inspector_fog_albedo_b);
      last.inspector_fog_albedo_b = vm.inspector_fog_albedo_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_g, last.inspector_fog_g)) {
      ui.set_inspector_fog_g(vm.inspector_fog_g);
      last.inspector_fog_g = vm.inspector_fog_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_emission_r, last.inspector_fog_emission_r)) {
      ui.set_inspector_fog_emission_r(vm.inspector_fog_emission_r);
      last.inspector_fog_emission_r = vm.inspector_fog_emission_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_emission_g, last.inspector_fog_emission_g)) {
      ui.set_inspector_fog_emission_g(vm.inspector_fog_emission_g);
      last.inspector_fog_emission_g = vm.inspector_fog_emission_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_emission_b, last.inspector_fog_emission_b)) {
      ui.set_inspector_fog_emission_b(vm.inspector_fog_emission_b);
      last.inspector_fog_emission_b = vm.inspector_fog_emission_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_emission_energy, last.inspector_fog_emission_energy)) {
      ui.set_inspector_fog_emission_energy(vm.inspector_fog_emission_energy);
      last.inspector_fog_emission_energy = vm.inspector_fog_emission_energy;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_ambient_inject, last.inspector_fog_ambient_inject)) {
      ui.set_inspector_fog_ambient_inject(vm.inspector_fog_ambient_inject);
      last.inspector_fog_ambient_inject = vm.inspector_fog_ambient_inject;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_fog_expanded, last.inspector_fog_expanded)) {
      ui.set_inspector_fog_expanded(vm.inspector_fog_expanded);
      last.inspector_fog_expanded = vm.inspector_fog_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_environment, last.inspector_has_environment)) {
      ui.set_inspector_has_environment(vm.inspector_has_environment);
      last.inspector_has_environment = vm.inspector_has_environment;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_enabled, last.inspector_env_enabled)) {
      ui.set_inspector_env_enabled(vm.inspector_env_enabled);
      last.inspector_env_enabled = vm.inspector_env_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_sky_enabled, last.inspector_env_sky_enabled)) {
      ui.set_inspector_env_sky_enabled(vm.inspector_env_sky_enabled);
      last.inspector_env_sky_enabled = vm.inspector_env_sky_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_ssao_enabled, last.inspector_env_ssao_enabled)) {
      ui.set_inspector_env_ssao_enabled(vm.inspector_env_ssao_enabled);
      last.inspector_env_ssao_enabled = vm.inspector_env_ssao_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_sdfgi_enabled, last.inspector_env_sdfgi_enabled)) {
      ui.set_inspector_env_sdfgi_enabled(vm.inspector_env_sdfgi_enabled);
      last.inspector_env_sdfgi_enabled = vm.inspector_env_sdfgi_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_glow_enabled, last.inspector_env_glow_enabled)) {
      ui.set_inspector_env_glow_enabled(vm.inspector_env_glow_enabled);
      last.inspector_env_glow_enabled = vm.inspector_env_glow_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_lut_enabled, last.inspector_env_lut_enabled)) {
      ui.set_inspector_env_lut_enabled(vm.inspector_env_lut_enabled);
      last.inspector_env_lut_enabled = vm.inspector_env_lut_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_tonemap_mode, last.inspector_env_tonemap_mode)) {
      ui.set_inspector_env_tonemap_mode(vm.inspector_env_tonemap_mode);
      last.inspector_env_tonemap_mode = vm.inspector_env_tonemap_mode;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_sky_top_r, last.inspector_env_sky_top_r)) {
      ui.set_inspector_env_sky_top_r(vm.inspector_env_sky_top_r);
      last.inspector_env_sky_top_r = vm.inspector_env_sky_top_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_sky_top_g, last.inspector_env_sky_top_g)) {
      ui.set_inspector_env_sky_top_g(vm.inspector_env_sky_top_g);
      last.inspector_env_sky_top_g = vm.inspector_env_sky_top_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_sky_top_b, last.inspector_env_sky_top_b)) {
      ui.set_inspector_env_sky_top_b(vm.inspector_env_sky_top_b);
      last.inspector_env_sky_top_b = vm.inspector_env_sky_top_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_sky_horizon_r, last.inspector_env_sky_horizon_r)) {
      ui.set_inspector_env_sky_horizon_r(vm.inspector_env_sky_horizon_r);
      last.inspector_env_sky_horizon_r = vm.inspector_env_sky_horizon_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_sky_horizon_g, last.inspector_env_sky_horizon_g)) {
      ui.set_inspector_env_sky_horizon_g(vm.inspector_env_sky_horizon_g);
      last.inspector_env_sky_horizon_g = vm.inspector_env_sky_horizon_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_sky_horizon_b, last.inspector_env_sky_horizon_b)) {
      ui.set_inspector_env_sky_horizon_b(vm.inspector_env_sky_horizon_b);
      last.inspector_env_sky_horizon_b = vm.inspector_env_sky_horizon_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_sky_curve, last.inspector_env_sky_curve)) {
      ui.set_inspector_env_sky_curve(vm.inspector_env_sky_curve);
      last.inspector_env_sky_curve = vm.inspector_env_sky_curve;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_sky_energy, last.inspector_env_sky_energy)) {
      ui.set_inspector_env_sky_energy(vm.inspector_env_sky_energy);
      last.inspector_env_sky_energy = vm.inspector_env_sky_energy;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_bg_color_r, last.inspector_env_bg_color_r)) {
      ui.set_inspector_env_bg_color_r(vm.inspector_env_bg_color_r);
      last.inspector_env_bg_color_r = vm.inspector_env_bg_color_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_bg_color_g, last.inspector_env_bg_color_g)) {
      ui.set_inspector_env_bg_color_g(vm.inspector_env_bg_color_g);
      last.inspector_env_bg_color_g = vm.inspector_env_bg_color_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_bg_color_b, last.inspector_env_bg_color_b)) {
      ui.set_inspector_env_bg_color_b(vm.inspector_env_bg_color_b);
      last.inspector_env_bg_color_b = vm.inspector_env_bg_color_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_bg_energy, last.inspector_env_bg_energy)) {
      ui.set_inspector_env_bg_energy(vm.inspector_env_bg_energy);
      last.inspector_env_bg_energy = vm.inspector_env_bg_energy;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_ssao_radius, last.inspector_env_ssao_radius)) {
      ui.set_inspector_env_ssao_radius(vm.inspector_env_ssao_radius);
      last.inspector_env_ssao_radius = vm.inspector_env_ssao_radius;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_ssao_intensity, last.inspector_env_ssao_intensity)) {
      ui.set_inspector_env_ssao_intensity(vm.inspector_env_ssao_intensity);
      last.inspector_env_ssao_intensity = vm.inspector_env_ssao_intensity;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_ssao_power, last.inspector_env_ssao_power)) {
      ui.set_inspector_env_ssao_power(vm.inspector_env_ssao_power);
      last.inspector_env_ssao_power = vm.inspector_env_ssao_power;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_ssao_strength, last.inspector_env_ssao_strength)) {
      ui.set_inspector_env_ssao_strength(vm.inspector_env_ssao_strength);
      last.inspector_env_ssao_strength = vm.inspector_env_ssao_strength;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_glow_strength, last.inspector_env_glow_strength)) {
      ui.set_inspector_env_glow_strength(vm.inspector_env_glow_strength);
      last.inspector_env_glow_strength = vm.inspector_env_glow_strength;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_glow_bloom, last.inspector_env_glow_bloom)) {
      ui.set_inspector_env_glow_bloom(vm.inspector_env_glow_bloom);
      last.inspector_env_glow_bloom = vm.inspector_env_glow_bloom;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_glow_level3, last.inspector_env_glow_level3)) {
      ui.set_inspector_env_glow_level3(vm.inspector_env_glow_level3);
      last.inspector_env_glow_level3 = vm.inspector_env_glow_level3;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_env_color_lut_path, last.inspector_env_color_lut_path)) {
      ui.set_inspector_env_color_lut_path(UiBinding::toUiString(vm.inspector_env_color_lut_path));
      last.inspector_env_color_lut_path = vm.inspector_env_color_lut_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_environment_expanded, last.inspector_environment_expanded)) {
      ui.set_inspector_environment_expanded(vm.inspector_environment_expanded);
      last.inspector_environment_expanded = vm.inspector_environment_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_collider, last.inspector_has_collider)) {
      ui.set_inspector_has_collider(vm.inspector_has_collider);
      last.inspector_has_collider = vm.inspector_has_collider;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_shape, last.inspector_collider_shape)) {
      ui.set_inspector_collider_shape(vm.inspector_collider_shape);
      last.inspector_collider_shape = vm.inspector_collider_shape;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_body, last.inspector_collider_body)) {
      ui.set_inspector_collider_body(vm.inspector_collider_body);
      last.inspector_collider_body = vm.inspector_collider_body;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_layer, last.inspector_collider_layer)) {
      ui.set_inspector_collider_layer(vm.inspector_collider_layer);
      last.inspector_collider_layer = vm.inspector_collider_layer;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_mask, last.inspector_collider_mask)) {
      ui.set_inspector_collider_mask(vm.inspector_collider_mask);
      last.inspector_collider_mask = vm.inspector_collider_mask;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_box_x, last.inspector_collider_box_x)) {
      ui.set_inspector_collider_box_x(vm.inspector_collider_box_x);
      last.inspector_collider_box_x = vm.inspector_collider_box_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_box_y, last.inspector_collider_box_y)) {
      ui.set_inspector_collider_box_y(vm.inspector_collider_box_y);
      last.inspector_collider_box_y = vm.inspector_collider_box_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_box_z, last.inspector_collider_box_z)) {
      ui.set_inspector_collider_box_z(vm.inspector_collider_box_z);
      last.inspector_collider_box_z = vm.inspector_collider_box_z;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_sphere_radius, last.inspector_collider_sphere_radius)) {
      ui.set_inspector_collider_sphere_radius(vm.inspector_collider_sphere_radius);
      last.inspector_collider_sphere_radius = vm.inspector_collider_sphere_radius;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_capsule_radius, last.inspector_collider_capsule_radius)) {
      ui.set_inspector_collider_capsule_radius(vm.inspector_collider_capsule_radius);
      last.inspector_collider_capsule_radius = vm.inspector_collider_capsule_radius;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_capsule_height, last.inspector_collider_capsule_height)) {
      ui.set_inspector_collider_capsule_height(vm.inspector_collider_capsule_height);
      last.inspector_collider_capsule_height = vm.inspector_collider_capsule_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_collider_expanded, last.inspector_collider_expanded)) {
      ui.set_inspector_collider_expanded(vm.inspector_collider_expanded);
      last.inspector_collider_expanded = vm.inspector_collider_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_character_controller, last.inspector_has_character_controller)) {
      ui.set_inspector_has_character_controller(vm.inspector_has_character_controller);
      last.inspector_has_character_controller = vm.inspector_has_character_controller;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_cct_radius, last.inspector_cct_radius)) {
      ui.set_inspector_cct_radius(vm.inspector_cct_radius);
      last.inspector_cct_radius = vm.inspector_cct_radius;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_cct_height, last.inspector_cct_height)) {
      ui.set_inspector_cct_height(vm.inspector_cct_height);
      last.inspector_cct_height = vm.inspector_cct_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_cct_slope_limit, last.inspector_cct_slope_limit)) {
      ui.set_inspector_cct_slope_limit(vm.inspector_cct_slope_limit);
      last.inspector_cct_slope_limit = vm.inspector_cct_slope_limit;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_cct_step_height, last.inspector_cct_step_height)) {
      ui.set_inspector_cct_step_height(vm.inspector_cct_step_height);
      last.inspector_cct_step_height = vm.inspector_cct_step_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_cct_snap, last.inspector_cct_snap)) {
      ui.set_inspector_cct_snap(vm.inspector_cct_snap);
      last.inspector_cct_snap = vm.inspector_cct_snap;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_cct_skin, last.inspector_cct_skin)) {
      ui.set_inspector_cct_skin(vm.inspector_cct_skin);
      last.inspector_cct_skin = vm.inspector_cct_skin;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_cct_mask, last.inspector_cct_mask)) {
      ui.set_inspector_cct_mask(vm.inspector_cct_mask);
      last.inspector_cct_mask = vm.inspector_cct_mask;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_character_controller_expanded, last.inspector_character_controller_expanded)) {
      ui.set_inspector_character_controller_expanded(vm.inspector_character_controller_expanded);
      last.inspector_character_controller_expanded = vm.inspector_character_controller_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_groups_text, last.inspector_groups_text)) {
      ui.set_inspector_groups_text(UiBinding::toUiString(vm.inspector_groups_text));
      last.inspector_groups_text = vm.inspector_groups_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_animation_player, last.inspector_has_animation_player)) {
      ui.set_inspector_has_animation_player(vm.inspector_has_animation_player);
      last.inspector_has_animation_player = vm.inspector_has_animation_player;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_clip_picker_open, last.inspector_clip_picker_open)) {
      ui.set_inspector_clip_picker_open(vm.inspector_clip_picker_open);
      last.inspector_clip_picker_open = vm.inspector_clip_picker_open;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_clip_picker_target_index, last.inspector_clip_picker_target_index)) {
      ui.set_inspector_clip_picker_target_index(vm.inspector_clip_picker_target_index);
      last.inspector_clip_picker_target_index = vm.inspector_clip_picker_target_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_clip_drop_highlight_index, last.inspector_clip_drop_highlight_index)) {
      ui.set_inspector_clip_drop_highlight_index(vm.inspector_clip_drop_highlight_index);
      last.inspector_clip_drop_highlight_index = vm.inspector_clip_drop_highlight_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_animation_player_expanded, last.inspector_animation_player_expanded)) {
      ui.set_inspector_animation_player_expanded(vm.inspector_animation_player_expanded);
      last.inspector_animation_player_expanded = vm.inspector_animation_player_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_add_menu_enabled, last.inspector_add_menu_enabled)) {
      ui.set_inspector_add_menu_enabled(vm.inspector_add_menu_enabled);
      last.inspector_add_menu_enabled = vm.inspector_add_menu_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_skeleton, last.inspector_has_skeleton)) {
      ui.set_inspector_has_skeleton(vm.inspector_has_skeleton);
      last.inspector_has_skeleton = vm.inspector_has_skeleton;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_has_animation_tree, last.inspector_has_animation_tree)) {
      ui.set_inspector_has_animation_tree(vm.inspector_has_animation_tree);
      last.inspector_has_animation_tree = vm.inspector_has_animation_tree;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_remove_skeleton_enabled, last.inspector_remove_skeleton_enabled)) {
      ui.set_inspector_remove_skeleton_enabled(vm.inspector_remove_skeleton_enabled);
      last.inspector_remove_skeleton_enabled = vm.inspector_remove_skeleton_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_asset_mode, last.inspector_asset_mode)) {
      ui.set_inspector_asset_mode(vm.inspector_asset_mode);
      last.inspector_asset_mode = vm.inspector_asset_mode;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_asset_display_name, last.inspector_asset_display_name)) {
      ui.set_inspector_asset_display_name(UiBinding::toUiString(vm.inspector_asset_display_name));
      last.inspector_asset_display_name = vm.inspector_asset_display_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_asset_guid, last.inspector_asset_guid)) {
      ui.set_inspector_asset_guid(UiBinding::toUiString(vm.inspector_asset_guid));
      last.inspector_asset_guid = vm.inspector_asset_guid;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_asset_type, last.inspector_asset_type)) {
      ui.set_inspector_asset_type(UiBinding::toUiString(vm.inspector_asset_type));
      last.inspector_asset_type = vm.inspector_asset_type;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.inspector_asset_intermediate_path, last.inspector_asset_intermediate_path)) {
      ui.set_inspector_asset_intermediate_path(UiBinding::toUiString(vm.inspector_asset_intermediate_path));
      last.inspector_asset_intermediate_path = vm.inspector_asset_intermediate_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_material_section_visible, last.mesh_material_section_visible)) {
      ui.set_mesh_material_section_visible(vm.mesh_material_section_visible);
      last.mesh_material_section_visible = vm.mesh_material_section_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_expand_hierarchy, last.mesh_expand_hierarchy)) {
      ui.set_mesh_expand_hierarchy(vm.mesh_expand_hierarchy);
      last.mesh_expand_hierarchy = vm.mesh_expand_hierarchy;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_material_unlit, last.mesh_material_unlit)) {
      ui.set_mesh_material_unlit(vm.mesh_material_unlit);
      last.mesh_material_unlit = vm.mesh_material_unlit;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_material_double_sided, last.mesh_material_double_sided)) {
      ui.set_mesh_material_double_sided(vm.mesh_material_double_sided);
      last.mesh_material_double_sided = vm.mesh_material_double_sided;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_base_color_r, last.mesh_base_color_r)) {
      ui.set_mesh_base_color_r(vm.mesh_base_color_r);
      last.mesh_base_color_r = vm.mesh_base_color_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_base_color_g, last.mesh_base_color_g)) {
      ui.set_mesh_base_color_g(vm.mesh_base_color_g);
      last.mesh_base_color_g = vm.mesh_base_color_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_base_color_b, last.mesh_base_color_b)) {
      ui.set_mesh_base_color_b(vm.mesh_base_color_b);
      last.mesh_base_color_b = vm.mesh_base_color_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_base_color_a, last.mesh_base_color_a)) {
      ui.set_mesh_base_color_a(vm.mesh_base_color_a);
      last.mesh_base_color_a = vm.mesh_base_color_a;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_metallic, last.mesh_metallic)) {
      ui.set_mesh_metallic(vm.mesh_metallic);
      last.mesh_metallic = vm.mesh_metallic;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_roughness, last.mesh_roughness)) {
      ui.set_mesh_roughness(vm.mesh_roughness);
      last.mesh_roughness = vm.mesh_roughness;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_ambient_r, last.mesh_ambient_r)) {
      ui.set_mesh_ambient_r(vm.mesh_ambient_r);
      last.mesh_ambient_r = vm.mesh_ambient_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_ambient_g, last.mesh_ambient_g)) {
      ui.set_mesh_ambient_g(vm.mesh_ambient_g);
      last.mesh_ambient_g = vm.mesh_ambient_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_ambient_b, last.mesh_ambient_b)) {
      ui.set_mesh_ambient_b(vm.mesh_ambient_b);
      last.mesh_ambient_b = vm.mesh_ambient_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_diffuse_r, last.mesh_diffuse_r)) {
      ui.set_mesh_diffuse_r(vm.mesh_diffuse_r);
      last.mesh_diffuse_r = vm.mesh_diffuse_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_diffuse_g, last.mesh_diffuse_g)) {
      ui.set_mesh_diffuse_g(vm.mesh_diffuse_g);
      last.mesh_diffuse_g = vm.mesh_diffuse_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_diffuse_b, last.mesh_diffuse_b)) {
      ui.set_mesh_diffuse_b(vm.mesh_diffuse_b);
      last.mesh_diffuse_b = vm.mesh_diffuse_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_specular_r, last.mesh_specular_r)) {
      ui.set_mesh_specular_r(vm.mesh_specular_r);
      last.mesh_specular_r = vm.mesh_specular_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_specular_g, last.mesh_specular_g)) {
      ui.set_mesh_specular_g(vm.mesh_specular_g);
      last.mesh_specular_g = vm.mesh_specular_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_specular_b, last.mesh_specular_b)) {
      ui.set_mesh_specular_b(vm.mesh_specular_b);
      last.mesh_specular_b = vm.mesh_specular_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_shininess, last.mesh_shininess)) {
      ui.set_mesh_shininess(vm.mesh_shininess);
      last.mesh_shininess = vm.mesh_shininess;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_slot_base_color_name, last.mesh_slot_base_color_name)) {
      ui.set_mesh_slot_base_color_name(UiBinding::toUiString(vm.mesh_slot_base_color_name));
      last.mesh_slot_base_color_name = vm.mesh_slot_base_color_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_slot_base_color_assigned, last.mesh_slot_base_color_assigned)) {
      ui.set_mesh_slot_base_color_assigned(vm.mesh_slot_base_color_assigned);
      last.mesh_slot_base_color_assigned = vm.mesh_slot_base_color_assigned;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_slot_metallic_name, last.mesh_slot_metallic_name)) {
      ui.set_mesh_slot_metallic_name(UiBinding::toUiString(vm.mesh_slot_metallic_name));
      last.mesh_slot_metallic_name = vm.mesh_slot_metallic_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_slot_metallic_assigned, last.mesh_slot_metallic_assigned)) {
      ui.set_mesh_slot_metallic_assigned(vm.mesh_slot_metallic_assigned);
      last.mesh_slot_metallic_assigned = vm.mesh_slot_metallic_assigned;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_slot_normal_name, last.mesh_slot_normal_name)) {
      ui.set_mesh_slot_normal_name(UiBinding::toUiString(vm.mesh_slot_normal_name));
      last.mesh_slot_normal_name = vm.mesh_slot_normal_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_slot_normal_assigned, last.mesh_slot_normal_assigned)) {
      ui.set_mesh_slot_normal_assigned(vm.mesh_slot_normal_assigned);
      last.mesh_slot_normal_assigned = vm.mesh_slot_normal_assigned;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_slot_occlusion_name, last.mesh_slot_occlusion_name)) {
      ui.set_mesh_slot_occlusion_name(UiBinding::toUiString(vm.mesh_slot_occlusion_name));
      last.mesh_slot_occlusion_name = vm.mesh_slot_occlusion_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_slot_occlusion_assigned, last.mesh_slot_occlusion_assigned)) {
      ui.set_mesh_slot_occlusion_assigned(vm.mesh_slot_occlusion_assigned);
      last.mesh_slot_occlusion_assigned = vm.mesh_slot_occlusion_assigned;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_drag_active, last.browser_drag_active)) {
      ui.set_browser_drag_active(vm.browser_drag_active);
      last.browser_drag_active = vm.browser_drag_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_drag_source_path, last.browser_drag_source_path)) {
      ui.set_browser_drag_source_path(UiBinding::toUiString(vm.browser_drag_source_path));
      last.browser_drag_source_path = vm.browser_drag_source_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_drop_highlight_path, last.browser_drop_highlight_path)) {
      ui.set_browser_drop_highlight_path(UiBinding::toUiString(vm.browser_drop_highlight_path));
      last.browser_drop_highlight_path = vm.browser_drop_highlight_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_viewport_drop_active, last.browser_viewport_drop_active)) {
      ui.set_browser_viewport_drop_active(vm.browser_viewport_drop_active);
      last.browser_viewport_drop_active = vm.browser_viewport_drop_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_status_text, last.browser_status_text)) {
      ui.set_browser_status_text(UiBinding::toUiString(vm.browser_status_text));
      last.browser_status_text = vm.browser_status_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_selected_folder_path, last.browser_selected_folder_path)) {
      ui.set_browser_selected_folder_path(UiBinding::toUiString(vm.browser_selected_folder_path));
      last.browser_selected_folder_path = vm.browser_selected_folder_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_selected_grid_path, last.browser_selected_grid_path)) {
      ui.set_browser_selected_grid_path(UiBinding::toUiString(vm.browser_selected_grid_path));
      last.browser_selected_grid_path = vm.browser_selected_grid_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_thumb_size, last.browser_thumb_size)) {
      ui.set_browser_thumb_size(vm.browser_thumb_size);
      last.browser_thumb_size = vm.browser_thumb_size;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_details_view, last.browser_details_view)) {
      ui.set_browser_details_view(vm.browser_details_view);
      last.browser_details_view = vm.browser_details_view;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_sort_column, last.browser_sort_column)) {
      ui.set_browser_sort_column(vm.browser_sort_column);
      last.browser_sort_column = vm.browser_sort_column;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_sort_ascending, last.browser_sort_ascending)) {
      ui.set_browser_sort_ascending(vm.browser_sort_ascending);
      last.browser_sort_ascending = vm.browser_sort_ascending;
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
    if (!initialized || !UiBinding::sameScalar(vm.filesystem_history_subtab, last.filesystem_history_subtab)) {
      ui.set_filesystem_history_subtab(vm.filesystem_history_subtab);
      last.filesystem_history_subtab = vm.filesystem_history_subtab;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_selected_index, last.console_selected_index)) {
      ui.set_console_selected_index(vm.console_selected_index);
      last.console_selected_index = vm.console_selected_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_detail_text, last.console_detail_text)) {
      ui.set_console_detail_text(UiBinding::toUiString(vm.console_detail_text));
      last.console_detail_text = vm.console_detail_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_detail_stack, last.console_detail_stack)) {
      ui.set_console_detail_stack(UiBinding::toUiString(vm.console_detail_stack));
      last.console_detail_stack = vm.console_detail_stack;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_collapse, last.console_collapse)) {
      ui.set_console_collapse(vm.console_collapse);
      last.console_collapse = vm.console_collapse;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_clear_on_play, last.console_clear_on_play)) {
      ui.set_console_clear_on_play(vm.console_clear_on_play);
      last.console_clear_on_play = vm.console_clear_on_play;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_error_pause, last.console_error_pause)) {
      ui.set_console_error_pause(vm.console_error_pause);
      last.console_error_pause = vm.console_error_pause;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_filter_log, last.console_filter_log)) {
      ui.set_console_filter_log(vm.console_filter_log);
      last.console_filter_log = vm.console_filter_log;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_filter_warning, last.console_filter_warning)) {
      ui.set_console_filter_warning(vm.console_filter_warning);
      last.console_filter_warning = vm.console_filter_warning;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_filter_error, last.console_filter_error)) {
      ui.set_console_filter_error(vm.console_filter_error);
      last.console_filter_error = vm.console_filter_error;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_count_log, last.console_count_log)) {
      ui.set_console_count_log(vm.console_count_log);
      last.console_count_log = vm.console_count_log;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_count_warning, last.console_count_warning)) {
      ui.set_console_count_warning(vm.console_count_warning);
      last.console_count_warning = vm.console_count_warning;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_count_error, last.console_count_error)) {
      ui.set_console_count_error(vm.console_count_error);
      last.console_count_error = vm.console_count_error;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.console_search_text, last.console_search_text)) {
      ui.set_console_search_text(UiBinding::toUiString(vm.console_search_text));
      last.console_search_text = vm.console_search_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_inline_rename_path, last.browser_inline_rename_path)) {
      ui.set_browser_inline_rename_path(UiBinding::toUiString(vm.browser_inline_rename_path));
      last.browser_inline_rename_path = vm.browser_inline_rename_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_inline_rename_buffer, last.browser_inline_rename_buffer)) {
      ui.set_browser_inline_rename_buffer(UiBinding::toUiString(vm.browser_inline_rename_buffer));
      last.browser_inline_rename_buffer = vm.browser_inline_rename_buffer;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_enabled, last.anim_preview_enabled)) {
      ui.set_anim_preview_enabled(vm.anim_preview_enabled);
      last.anim_preview_enabled = vm.anim_preview_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_playing, last.anim_preview_playing)) {
      ui.set_anim_preview_playing(vm.anim_preview_playing);
      last.anim_preview_playing = vm.anim_preview_playing;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_pause_enabled, last.anim_preview_pause_enabled)) {
      ui.set_anim_preview_pause_enabled(vm.anim_preview_pause_enabled);
      last.anim_preview_pause_enabled = vm.anim_preview_pause_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_stop_enabled, last.anim_preview_stop_enabled)) {
      ui.set_anim_preview_stop_enabled(vm.anim_preview_stop_enabled);
      last.anim_preview_stop_enabled = vm.anim_preview_stop_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_paused, last.anim_preview_paused)) {
      ui.set_anim_preview_paused(vm.anim_preview_paused);
      last.anim_preview_paused = vm.anim_preview_paused;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_looping, last.anim_preview_looping)) {
      ui.set_anim_preview_looping(vm.anim_preview_looping);
      last.anim_preview_looping = vm.anim_preview_looping;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_time_scale, last.anim_preview_time_scale)) {
      ui.set_anim_preview_time_scale(vm.anim_preview_time_scale);
      last.anim_preview_time_scale = vm.anim_preview_time_scale;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_time_scale_text, last.anim_preview_time_scale_text)) {
      ui.set_anim_preview_time_scale_text(UiBinding::toUiString(vm.anim_preview_time_scale_text));
      last.anim_preview_time_scale_text = vm.anim_preview_time_scale_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_playhead, last.anim_preview_playhead)) {
      ui.set_anim_preview_playhead(vm.anim_preview_playhead);
      last.anim_preview_playhead = vm.anim_preview_playhead;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_clip_length, last.anim_preview_clip_length)) {
      ui.set_anim_preview_clip_length(vm.anim_preview_clip_length);
      last.anim_preview_clip_length = vm.anim_preview_clip_length;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_clip_name, last.anim_preview_clip_name)) {
      ui.set_anim_preview_clip_name(UiBinding::toUiString(vm.anim_preview_clip_name));
      last.anim_preview_clip_name = vm.anim_preview_clip_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_clock_text, last.anim_preview_clock_text)) {
      ui.set_anim_preview_clock_text(UiBinding::toUiString(vm.anim_preview_clock_text));
      last.anim_preview_clock_text = vm.anim_preview_clock_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_fire_target, last.anim_preview_fire_target)) {
      ui.set_anim_preview_fire_target(UiBinding::toUiString(vm.anim_preview_fire_target));
      last.anim_preview_fire_target = vm.anim_preview_fire_target;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_in_cine, last.anim_preview_in_cine)) {
      ui.set_anim_preview_in_cine(vm.anim_preview_in_cine);
      last.anim_preview_in_cine = vm.anim_preview_in_cine;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_input_suppressed, last.anim_preview_input_suppressed)) {
      ui.set_anim_preview_input_suppressed(vm.anim_preview_input_suppressed);
      last.anim_preview_input_suppressed = vm.anim_preview_input_suppressed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_preview_anatomy_filter, last.anim_preview_anatomy_filter)) {
      ui.set_anim_preview_anatomy_filter(UiBinding::toUiString(vm.anim_preview_anatomy_filter));
      last.anim_preview_anatomy_filter = vm.anim_preview_anatomy_filter;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_open, last.anim_clip_open)) {
      ui.set_anim_clip_open(vm.anim_clip_open);
      last.anim_clip_open = vm.anim_clip_open;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_read_only, last.anim_clip_read_only)) {
      ui.set_anim_clip_read_only(vm.anim_clip_read_only);
      last.anim_clip_read_only = vm.anim_clip_read_only;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_read_only_reason, last.anim_clip_read_only_reason)) {
      ui.set_anim_clip_read_only_reason(UiBinding::toUiString(vm.anim_clip_read_only_reason));
      last.anim_clip_read_only_reason = vm.anim_clip_read_only_reason;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_dirty, last.anim_clip_dirty)) {
      ui.set_anim_clip_dirty(vm.anim_clip_dirty);
      last.anim_clip_dirty = vm.anim_clip_dirty;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_can_undo, last.anim_clip_can_undo)) {
      ui.set_anim_clip_can_undo(vm.anim_clip_can_undo);
      last.anim_clip_can_undo = vm.anim_clip_can_undo;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_can_redo, last.anim_clip_can_redo)) {
      ui.set_anim_clip_can_redo(vm.anim_clip_can_redo);
      last.anim_clip_can_redo = vm.anim_clip_can_redo;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_can_save, last.anim_clip_can_save)) {
      ui.set_anim_clip_can_save(vm.anim_clip_can_save);
      last.anim_clip_can_save = vm.anim_clip_can_save;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_can_duplicate, last.anim_clip_can_duplicate)) {
      ui.set_anim_clip_can_duplicate(vm.anim_clip_can_duplicate);
      last.anim_clip_can_duplicate = vm.anim_clip_can_duplicate;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_undo_label, last.anim_clip_undo_label)) {
      ui.set_anim_clip_undo_label(UiBinding::toUiString(vm.anim_clip_undo_label));
      last.anim_clip_undo_label = vm.anim_clip_undo_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_redo_label, last.anim_clip_redo_label)) {
      ui.set_anim_clip_redo_label(UiBinding::toUiString(vm.anim_clip_redo_label));
      last.anim_clip_redo_label = vm.anim_clip_redo_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_snap_enabled, last.anim_clip_snap_enabled)) {
      ui.set_anim_clip_snap_enabled(vm.anim_clip_snap_enabled);
      last.anim_clip_snap_enabled = vm.anim_clip_snap_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_snap_fps, last.anim_clip_snap_fps)) {
      ui.set_anim_clip_snap_fps(vm.anim_clip_snap_fps);
      last.anim_clip_snap_fps = vm.anim_clip_snap_fps;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_kind, last.anim_clip_inspector_kind)) {
      ui.set_anim_clip_inspector_kind(vm.anim_clip_inspector_kind);
      last.anim_clip_inspector_kind = vm.anim_clip_inspector_kind;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_header, last.anim_clip_inspector_header)) {
      ui.set_anim_clip_inspector_header(UiBinding::toUiString(vm.anim_clip_inspector_header));
      last.anim_clip_inspector_header = vm.anim_clip_inspector_header;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_channel, last.anim_clip_inspector_channel)) {
      ui.set_anim_clip_inspector_channel(vm.anim_clip_inspector_channel);
      last.anim_clip_inspector_channel = vm.anim_clip_inspector_channel;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_interp, last.anim_clip_inspector_interp)) {
      ui.set_anim_clip_inspector_interp(vm.anim_clip_inspector_interp);
      last.anim_clip_inspector_interp = vm.anim_clip_inspector_interp;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_time_text, last.anim_clip_inspector_time_text)) {
      ui.set_anim_clip_inspector_time_text(UiBinding::toUiString(vm.anim_clip_inspector_time_text));
      last.anim_clip_inspector_time_text = vm.anim_clip_inspector_time_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_x_text, last.anim_clip_inspector_x_text)) {
      ui.set_anim_clip_inspector_x_text(UiBinding::toUiString(vm.anim_clip_inspector_x_text));
      last.anim_clip_inspector_x_text = vm.anim_clip_inspector_x_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_y_text, last.anim_clip_inspector_y_text)) {
      ui.set_anim_clip_inspector_y_text(UiBinding::toUiString(vm.anim_clip_inspector_y_text));
      last.anim_clip_inspector_y_text = vm.anim_clip_inspector_y_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_z_text, last.anim_clip_inspector_z_text)) {
      ui.set_anim_clip_inspector_z_text(UiBinding::toUiString(vm.anim_clip_inspector_z_text));
      last.anim_clip_inspector_z_text = vm.anim_clip_inspector_z_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_w_text, last.anim_clip_inspector_w_text)) {
      ui.set_anim_clip_inspector_w_text(UiBinding::toUiString(vm.anim_clip_inspector_w_text));
      last.anim_clip_inspector_w_text = vm.anim_clip_inspector_w_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_rot_euler, last.anim_clip_inspector_rot_euler)) {
      ui.set_anim_clip_inspector_rot_euler(vm.anim_clip_inspector_rot_euler);
      last.anim_clip_inspector_rot_euler = vm.anim_clip_inspector_rot_euler;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_method_name, last.anim_clip_inspector_method_name)) {
      ui.set_anim_clip_inspector_method_name(UiBinding::toUiString(vm.anim_clip_inspector_method_name));
      last.anim_clip_inspector_method_name = vm.anim_clip_inspector_method_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_method_args, last.anim_clip_inspector_method_args)) {
      ui.set_anim_clip_inspector_method_args(UiBinding::toUiString(vm.anim_clip_inspector_method_args));
      last.anim_clip_inspector_method_args = vm.anim_clip_inspector_method_args;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_clip_inspector_method_args_over_cap, last.anim_clip_inspector_method_args_over_cap)) {
      ui.set_anim_clip_inspector_method_args_over_cap(vm.anim_clip_inspector_method_args_over_cap);
      last.anim_clip_inspector_method_args_over_cap = vm.anim_clip_inspector_method_args_over_cap;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(FloatingPanelWindowViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
