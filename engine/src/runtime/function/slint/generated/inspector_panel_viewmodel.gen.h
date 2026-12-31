// Generated from inspector_panel.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct InspectorPanelViewModel {
  static constexpr std::size_t k_property_count = 229;
  static constexpr std::size_t k_two_way_count = 174;
  bool has_selection{false};
  std::string entity_name{""};
  bool object_active{true};
  bool object_active_mixed{false};
  float pos_x{0.0f};
  float pos_y{0.0f};
  float pos_z{0.0f};
  float rot_x{0.0f};
  float rot_y{0.0f};
  float rot_z{0.0f};
  float scale_x{0.0f};
  float scale_y{0.0f};
  float scale_z{0.0f};
  float quat_x{0.0f};
  float quat_y{0.0f};
  float quat_z{0.0f};
  float quat_w{1.0f};
  bool pos_x_mixed{false};
  bool pos_y_mixed{false};
  bool pos_z_mixed{false};
  bool rot_x_mixed{false};
  bool rot_y_mixed{false};
  bool rot_z_mixed{false};
  bool scale_x_mixed{false};
  bool scale_y_mixed{false};
  bool scale_z_mixed{false};
  bool transform_expanded{true};
  bool rotation_edit_mode_euler{true};
  bool scale_link_enabled{true};
  bool multi_edit_visible{false};
  bool multi_edit_absolute{true};
  bool layout_drag_active{false};
  bool browser_drag_active{false};
  int clip_drop_highlight_index{-2};
  float clip_list_origin_x{0.0f};
  float clip_list_origin_y{0.0f};
  float clip_list_width{0.0f};
  float clip_row_pitch{72.0f};
  float add_clip_origin_y{0.0f};
  float add_clip_height{24.0f};
  bool asset_mode{false};
  std::string asset_display_name{""};
  std::string asset_guid{""};
  std::string asset_type{""};
  std::string asset_intermediate_path{""};
  bool mesh_preview_has_image{false};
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
  int behaviour_clip_name_picker_id{-1};
  std::string behaviour_clip_name_picker_key{""};
  bool behaviours_expanded{true};
  bool skeleton_modifiers_expanded{true};
  bool has_camera{false};
  float camera_fov{45.0f};
  float camera_near{0.1f};
  float camera_far{1000.0f};
  bool camera_is_main{false};
  bool camera_dof_enabled{false};
  float camera_dof_near{5.25f};
  float camera_dof_transition{2.0f};
  float camera_dof_amount{0.55f};
  bool camera_expanded{true};
  bool has_camera_follow{false};
  bool follow_enabled{true};
  std::string follow_mode{"follow"};
  float follow_hybrid_blend{1.0f};
  float follow_smoothing{3.0f};
  float follow_near_arm{8.625f};
  float follow_far_arm{12.9375f};
  float follow_near_pitch{40.0f};
  float follow_far_pitch{52.0f};
  float follow_near_fov{42.0f};
  float follow_far_fov{38.0f};
  float follow_look_height{0.55f};
  float follow_zoom_threshold{2.0f};
  float follow_max_tether{6.0f};
  float follow_close_share{0.4f};
  float follow_far_share{1.2f};
  float follow_pan_limit{2.0f};
  bool follow_dof_enabled{true};
  float follow_dof_transition{2.0f};
  float follow_dof_amount{0.55f};
  std::string follow_primary_group{""};
  std::string follow_secondary_group{""};
  bool camera_follow_expanded{true};
  bool has_tether{false};
  bool tether_enabled{true};
  std::string tether_primary_group{""};
  std::string tether_handler_group{""};
  std::string tether_pivot_group{""};
  std::string tether_secured_anchor{""};
  float tether_max_length{6.0f};
  float tether_locking_threshold{4.5f};
  float tether_ribbon_width{0.03f};
  float tether_color_r{1.0f};
  float tether_color_g{0.341333f};
  float tether_color_b{0.24f};
  float tether_fixed_height{0.35f};
  bool tether_start_secured{false};
  bool tether_expanded{true};
  bool has_light{false};
  int light_type{0};
  float light_comp_color_r{1.0f};
  float light_comp_color_g{1.0f};
  float light_comp_color_b{1.0f};
  float light_intensity{1.0f};
  bool light_enabled{true};
  bool light_negative{false};
  int light_contribution{0};
  float light_range{10.0f};
  float light_inner_cone{0.0f};
  float light_outer_cone{45.0f};
  float light_width{1.0f};
  float light_height{1.0f};
  float light_volumetric_fog_energy{1.0f};
  std::string light_linking_text{""};
  bool light_expanded{true};
  bool has_fog{false};
  bool fog_enabled{true};
  bool fog_volumetric_enabled{true};
  float fog_density{0.02f};
  float fog_height_falloff{0.2f};
  float fog_view_distance{60.0f};
  float fog_albedo_r{1.0f};
  float fog_albedo_g{1.0f};
  float fog_albedo_b{1.0f};
  float fog_g{0.2f};
  float fog_emission_r{0.0f};
  float fog_emission_g{0.0f};
  float fog_emission_b{0.0f};
  float fog_emission_energy{0.0f};
  float fog_ambient_inject{0.0f};
  bool fog_expanded{true};
  bool has_environment{false};
  bool env_enabled{true};
  bool env_sky_enabled{true};
  bool env_ssao_enabled{true};
  bool env_sdfgi_enabled{true};
  bool env_glow_enabled{true};
  bool env_lut_enabled{true};
  int env_tonemap_mode{1};
  float env_sky_top_r{0.4042f};
  float env_sky_top_g{0.502957f};
  float env_sky_top_b{0.86f};
  float env_sky_horizon_r{0.605372f};
  float env_sky_horizon_g{0.847798f};
  float env_sky_horizon_b{1.0f};
  float env_sky_curve{0.166435f};
  float env_sky_energy{5.0f};
  float env_bg_color_r{0.28f};
  float env_bg_color_g{0.484f};
  float env_bg_color_b{1.0f};
  float env_bg_energy{0.5f};
  float env_ssao_radius{1.78f};
  float env_ssao_intensity{2.09f};
  float env_ssao_power{3.32871f};
  float env_ssao_strength{0.77f};
  float env_glow_strength{0.71f};
  float env_glow_bloom{0.09f};
  float env_glow_level3{1.43f};
  std::string env_color_lut_path{""};
  bool environment_expanded{true};
  bool has_collider{false};
  int collider_shape{0};
  int collider_body{0};
  float collider_layer{1.0f};
  float collider_mask{-1.0f};
  float collider_box_x{1.0f};
  float collider_box_y{1.0f};
  float collider_box_z{1.0f};
  float collider_sphere_radius{0.5f};
  float collider_capsule_radius{0.5f};
  float collider_capsule_height{2.0f};
  bool collider_expanded{true};
  bool has_character_controller{false};
  float cct_radius{0.4f};
  float cct_height{1.8f};
  float cct_slope_limit{45.0f};
  float cct_step_height{0.3f};
  float cct_snap{0.2f};
  float cct_skin{0.04f};
  float cct_mask{-1.0f};
  bool character_controller_expanded{true};
  std::string groups_text{""};
  bool add_menu_enabled{false};
  bool has_skeleton{false};
  bool has_animation_tree{false};
  bool remove_skeleton_enabled{true};
  bool skeleton_expanded{true};
  bool animation_tree_expanded{true};
  bool has_animation_player{false};
  bool animation_player_expanded{true};
  bool clip_picker_open{false};
  int clip_picker_target_index{-1};
  bool anim_tree_canvas_open_enabled{false};
  bool anim_tree_canvas_open{false};
  bool anim_tree_canvas_dirty{false};
  bool anim_tree_can_save{false};
  std::string anim_tree_selected_label{""};
  std::string anim_tree_selected_detail{""};
  std::string anim_tree_selected_edit_label{""};
  std::string anim_tree_selected_edit_value{""};
  std::string anim_tree_live_status{""};

  bool operator==(const InspectorPanelViewModel&) const = default;
};

struct InspectorPanelBinding {
  InspectorPanelViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, InspectorPanelViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const float cur = ui.get_pos_x();
      if (!UiBinding::sameScalar(cur, last.pos_x)) {
        vm.pos_x = cur;
        last.pos_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_pos_y();
      if (!UiBinding::sameScalar(cur, last.pos_y)) {
        vm.pos_y = cur;
        last.pos_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_pos_z();
      if (!UiBinding::sameScalar(cur, last.pos_z)) {
        vm.pos_z = cur;
        last.pos_z = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_rot_x();
      if (!UiBinding::sameScalar(cur, last.rot_x)) {
        vm.rot_x = cur;
        last.rot_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_rot_y();
      if (!UiBinding::sameScalar(cur, last.rot_y)) {
        vm.rot_y = cur;
        last.rot_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_rot_z();
      if (!UiBinding::sameScalar(cur, last.rot_z)) {
        vm.rot_z = cur;
        last.rot_z = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_scale_x();
      if (!UiBinding::sameScalar(cur, last.scale_x)) {
        vm.scale_x = cur;
        last.scale_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_scale_y();
      if (!UiBinding::sameScalar(cur, last.scale_y)) {
        vm.scale_y = cur;
        last.scale_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_scale_z();
      if (!UiBinding::sameScalar(cur, last.scale_z)) {
        vm.scale_z = cur;
        last.scale_z = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_quat_x();
      if (!UiBinding::sameScalar(cur, last.quat_x)) {
        vm.quat_x = cur;
        last.quat_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_quat_y();
      if (!UiBinding::sameScalar(cur, last.quat_y)) {
        vm.quat_y = cur;
        last.quat_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_quat_z();
      if (!UiBinding::sameScalar(cur, last.quat_z)) {
        vm.quat_z = cur;
        last.quat_z = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_quat_w();
      if (!UiBinding::sameScalar(cur, last.quat_w)) {
        vm.quat_w = cur;
        last.quat_w = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_transform_expanded();
      if (!UiBinding::sameScalar(cur, last.transform_expanded)) {
        vm.transform_expanded = cur;
        last.transform_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_rotation_edit_mode_euler();
      if (!UiBinding::sameScalar(cur, last.rotation_edit_mode_euler)) {
        vm.rotation_edit_mode_euler = cur;
        last.rotation_edit_mode_euler = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_scale_link_enabled();
      if (!UiBinding::sameScalar(cur, last.scale_link_enabled)) {
        vm.scale_link_enabled = cur;
        last.scale_link_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_multi_edit_absolute();
      if (!UiBinding::sameScalar(cur, last.multi_edit_absolute)) {
        vm.multi_edit_absolute = cur;
        last.multi_edit_absolute = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_clip_list_origin_x();
      if (!UiBinding::sameScalar(cur, last.clip_list_origin_x)) {
        vm.clip_list_origin_x = cur;
        last.clip_list_origin_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_clip_list_origin_y();
      if (!UiBinding::sameScalar(cur, last.clip_list_origin_y)) {
        vm.clip_list_origin_y = cur;
        last.clip_list_origin_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_clip_list_width();
      if (!UiBinding::sameScalar(cur, last.clip_list_width)) {
        vm.clip_list_width = cur;
        last.clip_list_width = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_clip_row_pitch();
      if (!UiBinding::sameScalar(cur, last.clip_row_pitch)) {
        vm.clip_row_pitch = cur;
        last.clip_row_pitch = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_add_clip_origin_y();
      if (!UiBinding::sameScalar(cur, last.add_clip_origin_y)) {
        vm.add_clip_origin_y = cur;
        last.add_clip_origin_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_add_clip_height();
      if (!UiBinding::sameScalar(cur, last.add_clip_height)) {
        vm.add_clip_height = cur;
        last.add_clip_height = cur;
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
      const int cur = ui.get_behaviour_clip_name_picker_id();
      if (!UiBinding::sameScalar(cur, last.behaviour_clip_name_picker_id)) {
        vm.behaviour_clip_name_picker_id = cur;
        last.behaviour_clip_name_picker_id = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_behaviour_clip_name_picker_key());
      if (!UiBinding::sameScalar(cur, last.behaviour_clip_name_picker_key)) {
        vm.behaviour_clip_name_picker_key = cur;
        last.behaviour_clip_name_picker_key = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_behaviours_expanded();
      if (!UiBinding::sameScalar(cur, last.behaviours_expanded)) {
        vm.behaviours_expanded = cur;
        last.behaviours_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_skeleton_modifiers_expanded();
      if (!UiBinding::sameScalar(cur, last.skeleton_modifiers_expanded)) {
        vm.skeleton_modifiers_expanded = cur;
        last.skeleton_modifiers_expanded = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_camera_fov();
      if (!UiBinding::sameScalar(cur, last.camera_fov)) {
        vm.camera_fov = cur;
        last.camera_fov = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_camera_near();
      if (!UiBinding::sameScalar(cur, last.camera_near)) {
        vm.camera_near = cur;
        last.camera_near = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_camera_far();
      if (!UiBinding::sameScalar(cur, last.camera_far)) {
        vm.camera_far = cur;
        last.camera_far = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_camera_is_main();
      if (!UiBinding::sameScalar(cur, last.camera_is_main)) {
        vm.camera_is_main = cur;
        last.camera_is_main = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_camera_dof_enabled();
      if (!UiBinding::sameScalar(cur, last.camera_dof_enabled)) {
        vm.camera_dof_enabled = cur;
        last.camera_dof_enabled = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_camera_dof_near();
      if (!UiBinding::sameScalar(cur, last.camera_dof_near)) {
        vm.camera_dof_near = cur;
        last.camera_dof_near = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_camera_dof_transition();
      if (!UiBinding::sameScalar(cur, last.camera_dof_transition)) {
        vm.camera_dof_transition = cur;
        last.camera_dof_transition = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_camera_dof_amount();
      if (!UiBinding::sameScalar(cur, last.camera_dof_amount)) {
        vm.camera_dof_amount = cur;
        last.camera_dof_amount = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_camera_expanded();
      if (!UiBinding::sameScalar(cur, last.camera_expanded)) {
        vm.camera_expanded = cur;
        last.camera_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_follow_enabled();
      if (!UiBinding::sameScalar(cur, last.follow_enabled)) {
        vm.follow_enabled = cur;
        last.follow_enabled = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_follow_mode());
      if (!UiBinding::sameScalar(cur, last.follow_mode)) {
        vm.follow_mode = cur;
        last.follow_mode = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_hybrid_blend();
      if (!UiBinding::sameScalar(cur, last.follow_hybrid_blend)) {
        vm.follow_hybrid_blend = cur;
        last.follow_hybrid_blend = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_smoothing();
      if (!UiBinding::sameScalar(cur, last.follow_smoothing)) {
        vm.follow_smoothing = cur;
        last.follow_smoothing = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_near_arm();
      if (!UiBinding::sameScalar(cur, last.follow_near_arm)) {
        vm.follow_near_arm = cur;
        last.follow_near_arm = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_far_arm();
      if (!UiBinding::sameScalar(cur, last.follow_far_arm)) {
        vm.follow_far_arm = cur;
        last.follow_far_arm = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_near_pitch();
      if (!UiBinding::sameScalar(cur, last.follow_near_pitch)) {
        vm.follow_near_pitch = cur;
        last.follow_near_pitch = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_far_pitch();
      if (!UiBinding::sameScalar(cur, last.follow_far_pitch)) {
        vm.follow_far_pitch = cur;
        last.follow_far_pitch = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_near_fov();
      if (!UiBinding::sameScalar(cur, last.follow_near_fov)) {
        vm.follow_near_fov = cur;
        last.follow_near_fov = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_far_fov();
      if (!UiBinding::sameScalar(cur, last.follow_far_fov)) {
        vm.follow_far_fov = cur;
        last.follow_far_fov = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_look_height();
      if (!UiBinding::sameScalar(cur, last.follow_look_height)) {
        vm.follow_look_height = cur;
        last.follow_look_height = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_zoom_threshold();
      if (!UiBinding::sameScalar(cur, last.follow_zoom_threshold)) {
        vm.follow_zoom_threshold = cur;
        last.follow_zoom_threshold = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_max_tether();
      if (!UiBinding::sameScalar(cur, last.follow_max_tether)) {
        vm.follow_max_tether = cur;
        last.follow_max_tether = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_close_share();
      if (!UiBinding::sameScalar(cur, last.follow_close_share)) {
        vm.follow_close_share = cur;
        last.follow_close_share = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_far_share();
      if (!UiBinding::sameScalar(cur, last.follow_far_share)) {
        vm.follow_far_share = cur;
        last.follow_far_share = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_pan_limit();
      if (!UiBinding::sameScalar(cur, last.follow_pan_limit)) {
        vm.follow_pan_limit = cur;
        last.follow_pan_limit = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_follow_dof_enabled();
      if (!UiBinding::sameScalar(cur, last.follow_dof_enabled)) {
        vm.follow_dof_enabled = cur;
        last.follow_dof_enabled = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_dof_transition();
      if (!UiBinding::sameScalar(cur, last.follow_dof_transition)) {
        vm.follow_dof_transition = cur;
        last.follow_dof_transition = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_follow_dof_amount();
      if (!UiBinding::sameScalar(cur, last.follow_dof_amount)) {
        vm.follow_dof_amount = cur;
        last.follow_dof_amount = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_follow_primary_group());
      if (!UiBinding::sameScalar(cur, last.follow_primary_group)) {
        vm.follow_primary_group = cur;
        last.follow_primary_group = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_follow_secondary_group());
      if (!UiBinding::sameScalar(cur, last.follow_secondary_group)) {
        vm.follow_secondary_group = cur;
        last.follow_secondary_group = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_camera_follow_expanded();
      if (!UiBinding::sameScalar(cur, last.camera_follow_expanded)) {
        vm.camera_follow_expanded = cur;
        last.camera_follow_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_tether_enabled();
      if (!UiBinding::sameScalar(cur, last.tether_enabled)) {
        vm.tether_enabled = cur;
        last.tether_enabled = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_tether_primary_group());
      if (!UiBinding::sameScalar(cur, last.tether_primary_group)) {
        vm.tether_primary_group = cur;
        last.tether_primary_group = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_tether_handler_group());
      if (!UiBinding::sameScalar(cur, last.tether_handler_group)) {
        vm.tether_handler_group = cur;
        last.tether_handler_group = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_tether_pivot_group());
      if (!UiBinding::sameScalar(cur, last.tether_pivot_group)) {
        vm.tether_pivot_group = cur;
        last.tether_pivot_group = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_tether_secured_anchor());
      if (!UiBinding::sameScalar(cur, last.tether_secured_anchor)) {
        vm.tether_secured_anchor = cur;
        last.tether_secured_anchor = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_tether_max_length();
      if (!UiBinding::sameScalar(cur, last.tether_max_length)) {
        vm.tether_max_length = cur;
        last.tether_max_length = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_tether_locking_threshold();
      if (!UiBinding::sameScalar(cur, last.tether_locking_threshold)) {
        vm.tether_locking_threshold = cur;
        last.tether_locking_threshold = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_tether_ribbon_width();
      if (!UiBinding::sameScalar(cur, last.tether_ribbon_width)) {
        vm.tether_ribbon_width = cur;
        last.tether_ribbon_width = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_tether_color_r();
      if (!UiBinding::sameScalar(cur, last.tether_color_r)) {
        vm.tether_color_r = cur;
        last.tether_color_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_tether_color_g();
      if (!UiBinding::sameScalar(cur, last.tether_color_g)) {
        vm.tether_color_g = cur;
        last.tether_color_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_tether_color_b();
      if (!UiBinding::sameScalar(cur, last.tether_color_b)) {
        vm.tether_color_b = cur;
        last.tether_color_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_tether_fixed_height();
      if (!UiBinding::sameScalar(cur, last.tether_fixed_height)) {
        vm.tether_fixed_height = cur;
        last.tether_fixed_height = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_tether_start_secured();
      if (!UiBinding::sameScalar(cur, last.tether_start_secured)) {
        vm.tether_start_secured = cur;
        last.tether_start_secured = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_tether_expanded();
      if (!UiBinding::sameScalar(cur, last.tether_expanded)) {
        vm.tether_expanded = cur;
        last.tether_expanded = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_light_type();
      if (!UiBinding::sameScalar(cur, last.light_type)) {
        vm.light_type = cur;
        last.light_type = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_light_comp_color_r();
      if (!UiBinding::sameScalar(cur, last.light_comp_color_r)) {
        vm.light_comp_color_r = cur;
        last.light_comp_color_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_light_comp_color_g();
      if (!UiBinding::sameScalar(cur, last.light_comp_color_g)) {
        vm.light_comp_color_g = cur;
        last.light_comp_color_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_light_comp_color_b();
      if (!UiBinding::sameScalar(cur, last.light_comp_color_b)) {
        vm.light_comp_color_b = cur;
        last.light_comp_color_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_light_intensity();
      if (!UiBinding::sameScalar(cur, last.light_intensity)) {
        vm.light_intensity = cur;
        last.light_intensity = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_light_enabled();
      if (!UiBinding::sameScalar(cur, last.light_enabled)) {
        vm.light_enabled = cur;
        last.light_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_light_negative();
      if (!UiBinding::sameScalar(cur, last.light_negative)) {
        vm.light_negative = cur;
        last.light_negative = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_light_contribution();
      if (!UiBinding::sameScalar(cur, last.light_contribution)) {
        vm.light_contribution = cur;
        last.light_contribution = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_light_range();
      if (!UiBinding::sameScalar(cur, last.light_range)) {
        vm.light_range = cur;
        last.light_range = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_light_inner_cone();
      if (!UiBinding::sameScalar(cur, last.light_inner_cone)) {
        vm.light_inner_cone = cur;
        last.light_inner_cone = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_light_outer_cone();
      if (!UiBinding::sameScalar(cur, last.light_outer_cone)) {
        vm.light_outer_cone = cur;
        last.light_outer_cone = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_light_width();
      if (!UiBinding::sameScalar(cur, last.light_width)) {
        vm.light_width = cur;
        last.light_width = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_light_height();
      if (!UiBinding::sameScalar(cur, last.light_height)) {
        vm.light_height = cur;
        last.light_height = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_light_volumetric_fog_energy();
      if (!UiBinding::sameScalar(cur, last.light_volumetric_fog_energy)) {
        vm.light_volumetric_fog_energy = cur;
        last.light_volumetric_fog_energy = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_light_linking_text());
      if (!UiBinding::sameScalar(cur, last.light_linking_text)) {
        vm.light_linking_text = cur;
        last.light_linking_text = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_light_expanded();
      if (!UiBinding::sameScalar(cur, last.light_expanded)) {
        vm.light_expanded = cur;
        last.light_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_fog_enabled();
      if (!UiBinding::sameScalar(cur, last.fog_enabled)) {
        vm.fog_enabled = cur;
        last.fog_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_fog_volumetric_enabled();
      if (!UiBinding::sameScalar(cur, last.fog_volumetric_enabled)) {
        vm.fog_volumetric_enabled = cur;
        last.fog_volumetric_enabled = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_density();
      if (!UiBinding::sameScalar(cur, last.fog_density)) {
        vm.fog_density = cur;
        last.fog_density = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_height_falloff();
      if (!UiBinding::sameScalar(cur, last.fog_height_falloff)) {
        vm.fog_height_falloff = cur;
        last.fog_height_falloff = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_view_distance();
      if (!UiBinding::sameScalar(cur, last.fog_view_distance)) {
        vm.fog_view_distance = cur;
        last.fog_view_distance = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_albedo_r();
      if (!UiBinding::sameScalar(cur, last.fog_albedo_r)) {
        vm.fog_albedo_r = cur;
        last.fog_albedo_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_albedo_g();
      if (!UiBinding::sameScalar(cur, last.fog_albedo_g)) {
        vm.fog_albedo_g = cur;
        last.fog_albedo_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_albedo_b();
      if (!UiBinding::sameScalar(cur, last.fog_albedo_b)) {
        vm.fog_albedo_b = cur;
        last.fog_albedo_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_g();
      if (!UiBinding::sameScalar(cur, last.fog_g)) {
        vm.fog_g = cur;
        last.fog_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_emission_r();
      if (!UiBinding::sameScalar(cur, last.fog_emission_r)) {
        vm.fog_emission_r = cur;
        last.fog_emission_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_emission_g();
      if (!UiBinding::sameScalar(cur, last.fog_emission_g)) {
        vm.fog_emission_g = cur;
        last.fog_emission_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_emission_b();
      if (!UiBinding::sameScalar(cur, last.fog_emission_b)) {
        vm.fog_emission_b = cur;
        last.fog_emission_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_emission_energy();
      if (!UiBinding::sameScalar(cur, last.fog_emission_energy)) {
        vm.fog_emission_energy = cur;
        last.fog_emission_energy = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_fog_ambient_inject();
      if (!UiBinding::sameScalar(cur, last.fog_ambient_inject)) {
        vm.fog_ambient_inject = cur;
        last.fog_ambient_inject = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_fog_expanded();
      if (!UiBinding::sameScalar(cur, last.fog_expanded)) {
        vm.fog_expanded = cur;
        last.fog_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_env_enabled();
      if (!UiBinding::sameScalar(cur, last.env_enabled)) {
        vm.env_enabled = cur;
        last.env_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_env_sky_enabled();
      if (!UiBinding::sameScalar(cur, last.env_sky_enabled)) {
        vm.env_sky_enabled = cur;
        last.env_sky_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_env_ssao_enabled();
      if (!UiBinding::sameScalar(cur, last.env_ssao_enabled)) {
        vm.env_ssao_enabled = cur;
        last.env_ssao_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_env_sdfgi_enabled();
      if (!UiBinding::sameScalar(cur, last.env_sdfgi_enabled)) {
        vm.env_sdfgi_enabled = cur;
        last.env_sdfgi_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_env_glow_enabled();
      if (!UiBinding::sameScalar(cur, last.env_glow_enabled)) {
        vm.env_glow_enabled = cur;
        last.env_glow_enabled = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_env_lut_enabled();
      if (!UiBinding::sameScalar(cur, last.env_lut_enabled)) {
        vm.env_lut_enabled = cur;
        last.env_lut_enabled = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_env_tonemap_mode();
      if (!UiBinding::sameScalar(cur, last.env_tonemap_mode)) {
        vm.env_tonemap_mode = cur;
        last.env_tonemap_mode = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_sky_top_r();
      if (!UiBinding::sameScalar(cur, last.env_sky_top_r)) {
        vm.env_sky_top_r = cur;
        last.env_sky_top_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_sky_top_g();
      if (!UiBinding::sameScalar(cur, last.env_sky_top_g)) {
        vm.env_sky_top_g = cur;
        last.env_sky_top_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_sky_top_b();
      if (!UiBinding::sameScalar(cur, last.env_sky_top_b)) {
        vm.env_sky_top_b = cur;
        last.env_sky_top_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_sky_horizon_r();
      if (!UiBinding::sameScalar(cur, last.env_sky_horizon_r)) {
        vm.env_sky_horizon_r = cur;
        last.env_sky_horizon_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_sky_horizon_g();
      if (!UiBinding::sameScalar(cur, last.env_sky_horizon_g)) {
        vm.env_sky_horizon_g = cur;
        last.env_sky_horizon_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_sky_horizon_b();
      if (!UiBinding::sameScalar(cur, last.env_sky_horizon_b)) {
        vm.env_sky_horizon_b = cur;
        last.env_sky_horizon_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_sky_curve();
      if (!UiBinding::sameScalar(cur, last.env_sky_curve)) {
        vm.env_sky_curve = cur;
        last.env_sky_curve = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_sky_energy();
      if (!UiBinding::sameScalar(cur, last.env_sky_energy)) {
        vm.env_sky_energy = cur;
        last.env_sky_energy = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_bg_color_r();
      if (!UiBinding::sameScalar(cur, last.env_bg_color_r)) {
        vm.env_bg_color_r = cur;
        last.env_bg_color_r = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_bg_color_g();
      if (!UiBinding::sameScalar(cur, last.env_bg_color_g)) {
        vm.env_bg_color_g = cur;
        last.env_bg_color_g = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_bg_color_b();
      if (!UiBinding::sameScalar(cur, last.env_bg_color_b)) {
        vm.env_bg_color_b = cur;
        last.env_bg_color_b = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_bg_energy();
      if (!UiBinding::sameScalar(cur, last.env_bg_energy)) {
        vm.env_bg_energy = cur;
        last.env_bg_energy = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_ssao_radius();
      if (!UiBinding::sameScalar(cur, last.env_ssao_radius)) {
        vm.env_ssao_radius = cur;
        last.env_ssao_radius = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_ssao_intensity();
      if (!UiBinding::sameScalar(cur, last.env_ssao_intensity)) {
        vm.env_ssao_intensity = cur;
        last.env_ssao_intensity = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_ssao_power();
      if (!UiBinding::sameScalar(cur, last.env_ssao_power)) {
        vm.env_ssao_power = cur;
        last.env_ssao_power = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_ssao_strength();
      if (!UiBinding::sameScalar(cur, last.env_ssao_strength)) {
        vm.env_ssao_strength = cur;
        last.env_ssao_strength = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_glow_strength();
      if (!UiBinding::sameScalar(cur, last.env_glow_strength)) {
        vm.env_glow_strength = cur;
        last.env_glow_strength = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_glow_bloom();
      if (!UiBinding::sameScalar(cur, last.env_glow_bloom)) {
        vm.env_glow_bloom = cur;
        last.env_glow_bloom = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_env_glow_level3();
      if (!UiBinding::sameScalar(cur, last.env_glow_level3)) {
        vm.env_glow_level3 = cur;
        last.env_glow_level3 = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_env_color_lut_path());
      if (!UiBinding::sameScalar(cur, last.env_color_lut_path)) {
        vm.env_color_lut_path = cur;
        last.env_color_lut_path = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_environment_expanded();
      if (!UiBinding::sameScalar(cur, last.environment_expanded)) {
        vm.environment_expanded = cur;
        last.environment_expanded = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_collider_shape();
      if (!UiBinding::sameScalar(cur, last.collider_shape)) {
        vm.collider_shape = cur;
        last.collider_shape = cur;
        changed = true;
      }
    }
    {
      const int cur = ui.get_collider_body();
      if (!UiBinding::sameScalar(cur, last.collider_body)) {
        vm.collider_body = cur;
        last.collider_body = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_collider_layer();
      if (!UiBinding::sameScalar(cur, last.collider_layer)) {
        vm.collider_layer = cur;
        last.collider_layer = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_collider_mask();
      if (!UiBinding::sameScalar(cur, last.collider_mask)) {
        vm.collider_mask = cur;
        last.collider_mask = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_collider_box_x();
      if (!UiBinding::sameScalar(cur, last.collider_box_x)) {
        vm.collider_box_x = cur;
        last.collider_box_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_collider_box_y();
      if (!UiBinding::sameScalar(cur, last.collider_box_y)) {
        vm.collider_box_y = cur;
        last.collider_box_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_collider_box_z();
      if (!UiBinding::sameScalar(cur, last.collider_box_z)) {
        vm.collider_box_z = cur;
        last.collider_box_z = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_collider_sphere_radius();
      if (!UiBinding::sameScalar(cur, last.collider_sphere_radius)) {
        vm.collider_sphere_radius = cur;
        last.collider_sphere_radius = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_collider_capsule_radius();
      if (!UiBinding::sameScalar(cur, last.collider_capsule_radius)) {
        vm.collider_capsule_radius = cur;
        last.collider_capsule_radius = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_collider_capsule_height();
      if (!UiBinding::sameScalar(cur, last.collider_capsule_height)) {
        vm.collider_capsule_height = cur;
        last.collider_capsule_height = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_collider_expanded();
      if (!UiBinding::sameScalar(cur, last.collider_expanded)) {
        vm.collider_expanded = cur;
        last.collider_expanded = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_cct_radius();
      if (!UiBinding::sameScalar(cur, last.cct_radius)) {
        vm.cct_radius = cur;
        last.cct_radius = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_cct_height();
      if (!UiBinding::sameScalar(cur, last.cct_height)) {
        vm.cct_height = cur;
        last.cct_height = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_cct_slope_limit();
      if (!UiBinding::sameScalar(cur, last.cct_slope_limit)) {
        vm.cct_slope_limit = cur;
        last.cct_slope_limit = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_cct_step_height();
      if (!UiBinding::sameScalar(cur, last.cct_step_height)) {
        vm.cct_step_height = cur;
        last.cct_step_height = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_cct_snap();
      if (!UiBinding::sameScalar(cur, last.cct_snap)) {
        vm.cct_snap = cur;
        last.cct_snap = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_cct_skin();
      if (!UiBinding::sameScalar(cur, last.cct_skin)) {
        vm.cct_skin = cur;
        last.cct_skin = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_cct_mask();
      if (!UiBinding::sameScalar(cur, last.cct_mask)) {
        vm.cct_mask = cur;
        last.cct_mask = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_character_controller_expanded();
      if (!UiBinding::sameScalar(cur, last.character_controller_expanded)) {
        vm.character_controller_expanded = cur;
        last.character_controller_expanded = cur;
        changed = true;
      }
    }
    {
      const std::string cur = UiBinding::fromUiString(ui.get_groups_text());
      if (!UiBinding::sameScalar(cur, last.groups_text)) {
        vm.groups_text = cur;
        last.groups_text = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_skeleton_expanded();
      if (!UiBinding::sameScalar(cur, last.skeleton_expanded)) {
        vm.skeleton_expanded = cur;
        last.skeleton_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_animation_tree_expanded();
      if (!UiBinding::sameScalar(cur, last.animation_tree_expanded)) {
        vm.animation_tree_expanded = cur;
        last.animation_tree_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_animation_player_expanded();
      if (!UiBinding::sameScalar(cur, last.animation_player_expanded)) {
        vm.animation_player_expanded = cur;
        last.animation_player_expanded = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_clip_picker_open();
      if (!UiBinding::sameScalar(cur, last.clip_picker_open)) {
        vm.clip_picker_open = cur;
        last.clip_picker_open = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const InspectorPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.has_selection, last.has_selection)) {
      ui.set_has_selection(vm.has_selection);
      last.has_selection = vm.has_selection;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.entity_name, last.entity_name)) {
      ui.set_entity_name(UiBinding::toUiString(vm.entity_name));
      last.entity_name = vm.entity_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.object_active, last.object_active)) {
      ui.set_object_active(vm.object_active);
      last.object_active = vm.object_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.object_active_mixed, last.object_active_mixed)) {
      ui.set_object_active_mixed(vm.object_active_mixed);
      last.object_active_mixed = vm.object_active_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.pos_x, last.pos_x)) {
      ui.set_pos_x(vm.pos_x);
      last.pos_x = vm.pos_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.pos_y, last.pos_y)) {
      ui.set_pos_y(vm.pos_y);
      last.pos_y = vm.pos_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.pos_z, last.pos_z)) {
      ui.set_pos_z(vm.pos_z);
      last.pos_z = vm.pos_z;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.rot_x, last.rot_x)) {
      ui.set_rot_x(vm.rot_x);
      last.rot_x = vm.rot_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.rot_y, last.rot_y)) {
      ui.set_rot_y(vm.rot_y);
      last.rot_y = vm.rot_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.rot_z, last.rot_z)) {
      ui.set_rot_z(vm.rot_z);
      last.rot_z = vm.rot_z;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.scale_x, last.scale_x)) {
      ui.set_scale_x(vm.scale_x);
      last.scale_x = vm.scale_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.scale_y, last.scale_y)) {
      ui.set_scale_y(vm.scale_y);
      last.scale_y = vm.scale_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.scale_z, last.scale_z)) {
      ui.set_scale_z(vm.scale_z);
      last.scale_z = vm.scale_z;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.quat_x, last.quat_x)) {
      ui.set_quat_x(vm.quat_x);
      last.quat_x = vm.quat_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.quat_y, last.quat_y)) {
      ui.set_quat_y(vm.quat_y);
      last.quat_y = vm.quat_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.quat_z, last.quat_z)) {
      ui.set_quat_z(vm.quat_z);
      last.quat_z = vm.quat_z;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.quat_w, last.quat_w)) {
      ui.set_quat_w(vm.quat_w);
      last.quat_w = vm.quat_w;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.pos_x_mixed, last.pos_x_mixed)) {
      ui.set_pos_x_mixed(vm.pos_x_mixed);
      last.pos_x_mixed = vm.pos_x_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.pos_y_mixed, last.pos_y_mixed)) {
      ui.set_pos_y_mixed(vm.pos_y_mixed);
      last.pos_y_mixed = vm.pos_y_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.pos_z_mixed, last.pos_z_mixed)) {
      ui.set_pos_z_mixed(vm.pos_z_mixed);
      last.pos_z_mixed = vm.pos_z_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.rot_x_mixed, last.rot_x_mixed)) {
      ui.set_rot_x_mixed(vm.rot_x_mixed);
      last.rot_x_mixed = vm.rot_x_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.rot_y_mixed, last.rot_y_mixed)) {
      ui.set_rot_y_mixed(vm.rot_y_mixed);
      last.rot_y_mixed = vm.rot_y_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.rot_z_mixed, last.rot_z_mixed)) {
      ui.set_rot_z_mixed(vm.rot_z_mixed);
      last.rot_z_mixed = vm.rot_z_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.scale_x_mixed, last.scale_x_mixed)) {
      ui.set_scale_x_mixed(vm.scale_x_mixed);
      last.scale_x_mixed = vm.scale_x_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.scale_y_mixed, last.scale_y_mixed)) {
      ui.set_scale_y_mixed(vm.scale_y_mixed);
      last.scale_y_mixed = vm.scale_y_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.scale_z_mixed, last.scale_z_mixed)) {
      ui.set_scale_z_mixed(vm.scale_z_mixed);
      last.scale_z_mixed = vm.scale_z_mixed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.transform_expanded, last.transform_expanded)) {
      ui.set_transform_expanded(vm.transform_expanded);
      last.transform_expanded = vm.transform_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.rotation_edit_mode_euler, last.rotation_edit_mode_euler)) {
      ui.set_rotation_edit_mode_euler(vm.rotation_edit_mode_euler);
      last.rotation_edit_mode_euler = vm.rotation_edit_mode_euler;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.scale_link_enabled, last.scale_link_enabled)) {
      ui.set_scale_link_enabled(vm.scale_link_enabled);
      last.scale_link_enabled = vm.scale_link_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.multi_edit_visible, last.multi_edit_visible)) {
      ui.set_multi_edit_visible(vm.multi_edit_visible);
      last.multi_edit_visible = vm.multi_edit_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.multi_edit_absolute, last.multi_edit_absolute)) {
      ui.set_multi_edit_absolute(vm.multi_edit_absolute);
      last.multi_edit_absolute = vm.multi_edit_absolute;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.layout_drag_active, last.layout_drag_active)) {
      ui.set_layout_drag_active(vm.layout_drag_active);
      last.layout_drag_active = vm.layout_drag_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.browser_drag_active, last.browser_drag_active)) {
      ui.set_browser_drag_active(vm.browser_drag_active);
      last.browser_drag_active = vm.browser_drag_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_drop_highlight_index, last.clip_drop_highlight_index)) {
      ui.set_clip_drop_highlight_index(vm.clip_drop_highlight_index);
      last.clip_drop_highlight_index = vm.clip_drop_highlight_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_list_origin_x, last.clip_list_origin_x)) {
      ui.set_clip_list_origin_x(vm.clip_list_origin_x);
      last.clip_list_origin_x = vm.clip_list_origin_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_list_origin_y, last.clip_list_origin_y)) {
      ui.set_clip_list_origin_y(vm.clip_list_origin_y);
      last.clip_list_origin_y = vm.clip_list_origin_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_list_width, last.clip_list_width)) {
      ui.set_clip_list_width(vm.clip_list_width);
      last.clip_list_width = vm.clip_list_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_row_pitch, last.clip_row_pitch)) {
      ui.set_clip_row_pitch(vm.clip_row_pitch);
      last.clip_row_pitch = vm.clip_row_pitch;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.add_clip_origin_y, last.add_clip_origin_y)) {
      ui.set_add_clip_origin_y(vm.add_clip_origin_y);
      last.add_clip_origin_y = vm.add_clip_origin_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.add_clip_height, last.add_clip_height)) {
      ui.set_add_clip_height(vm.add_clip_height);
      last.add_clip_height = vm.add_clip_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.asset_mode, last.asset_mode)) {
      ui.set_asset_mode(vm.asset_mode);
      last.asset_mode = vm.asset_mode;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.asset_display_name, last.asset_display_name)) {
      ui.set_asset_display_name(UiBinding::toUiString(vm.asset_display_name));
      last.asset_display_name = vm.asset_display_name;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.asset_guid, last.asset_guid)) {
      ui.set_asset_guid(UiBinding::toUiString(vm.asset_guid));
      last.asset_guid = vm.asset_guid;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.asset_type, last.asset_type)) {
      ui.set_asset_type(UiBinding::toUiString(vm.asset_type));
      last.asset_type = vm.asset_type;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.asset_intermediate_path, last.asset_intermediate_path)) {
      ui.set_asset_intermediate_path(UiBinding::toUiString(vm.asset_intermediate_path));
      last.asset_intermediate_path = vm.asset_intermediate_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.mesh_preview_has_image, last.mesh_preview_has_image)) {
      ui.set_mesh_preview_has_image(vm.mesh_preview_has_image);
      last.mesh_preview_has_image = vm.mesh_preview_has_image;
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
    if (!initialized || !UiBinding::sameScalar(vm.behaviour_clip_name_picker_id, last.behaviour_clip_name_picker_id)) {
      ui.set_behaviour_clip_name_picker_id(vm.behaviour_clip_name_picker_id);
      last.behaviour_clip_name_picker_id = vm.behaviour_clip_name_picker_id;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.behaviour_clip_name_picker_key, last.behaviour_clip_name_picker_key)) {
      ui.set_behaviour_clip_name_picker_key(UiBinding::toUiString(vm.behaviour_clip_name_picker_key));
      last.behaviour_clip_name_picker_key = vm.behaviour_clip_name_picker_key;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.behaviours_expanded, last.behaviours_expanded)) {
      ui.set_behaviours_expanded(vm.behaviours_expanded);
      last.behaviours_expanded = vm.behaviours_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.skeleton_modifiers_expanded, last.skeleton_modifiers_expanded)) {
      ui.set_skeleton_modifiers_expanded(vm.skeleton_modifiers_expanded);
      last.skeleton_modifiers_expanded = vm.skeleton_modifiers_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_camera, last.has_camera)) {
      ui.set_has_camera(vm.has_camera);
      last.has_camera = vm.has_camera;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.camera_fov, last.camera_fov)) {
      ui.set_camera_fov(vm.camera_fov);
      last.camera_fov = vm.camera_fov;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.camera_near, last.camera_near)) {
      ui.set_camera_near(vm.camera_near);
      last.camera_near = vm.camera_near;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.camera_far, last.camera_far)) {
      ui.set_camera_far(vm.camera_far);
      last.camera_far = vm.camera_far;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.camera_is_main, last.camera_is_main)) {
      ui.set_camera_is_main(vm.camera_is_main);
      last.camera_is_main = vm.camera_is_main;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.camera_dof_enabled, last.camera_dof_enabled)) {
      ui.set_camera_dof_enabled(vm.camera_dof_enabled);
      last.camera_dof_enabled = vm.camera_dof_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.camera_dof_near, last.camera_dof_near)) {
      ui.set_camera_dof_near(vm.camera_dof_near);
      last.camera_dof_near = vm.camera_dof_near;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.camera_dof_transition, last.camera_dof_transition)) {
      ui.set_camera_dof_transition(vm.camera_dof_transition);
      last.camera_dof_transition = vm.camera_dof_transition;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.camera_dof_amount, last.camera_dof_amount)) {
      ui.set_camera_dof_amount(vm.camera_dof_amount);
      last.camera_dof_amount = vm.camera_dof_amount;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.camera_expanded, last.camera_expanded)) {
      ui.set_camera_expanded(vm.camera_expanded);
      last.camera_expanded = vm.camera_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_camera_follow, last.has_camera_follow)) {
      ui.set_has_camera_follow(vm.has_camera_follow);
      last.has_camera_follow = vm.has_camera_follow;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_enabled, last.follow_enabled)) {
      ui.set_follow_enabled(vm.follow_enabled);
      last.follow_enabled = vm.follow_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_mode, last.follow_mode)) {
      ui.set_follow_mode(UiBinding::toUiString(vm.follow_mode));
      last.follow_mode = vm.follow_mode;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_hybrid_blend, last.follow_hybrid_blend)) {
      ui.set_follow_hybrid_blend(vm.follow_hybrid_blend);
      last.follow_hybrid_blend = vm.follow_hybrid_blend;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_smoothing, last.follow_smoothing)) {
      ui.set_follow_smoothing(vm.follow_smoothing);
      last.follow_smoothing = vm.follow_smoothing;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_near_arm, last.follow_near_arm)) {
      ui.set_follow_near_arm(vm.follow_near_arm);
      last.follow_near_arm = vm.follow_near_arm;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_far_arm, last.follow_far_arm)) {
      ui.set_follow_far_arm(vm.follow_far_arm);
      last.follow_far_arm = vm.follow_far_arm;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_near_pitch, last.follow_near_pitch)) {
      ui.set_follow_near_pitch(vm.follow_near_pitch);
      last.follow_near_pitch = vm.follow_near_pitch;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_far_pitch, last.follow_far_pitch)) {
      ui.set_follow_far_pitch(vm.follow_far_pitch);
      last.follow_far_pitch = vm.follow_far_pitch;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_near_fov, last.follow_near_fov)) {
      ui.set_follow_near_fov(vm.follow_near_fov);
      last.follow_near_fov = vm.follow_near_fov;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_far_fov, last.follow_far_fov)) {
      ui.set_follow_far_fov(vm.follow_far_fov);
      last.follow_far_fov = vm.follow_far_fov;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_look_height, last.follow_look_height)) {
      ui.set_follow_look_height(vm.follow_look_height);
      last.follow_look_height = vm.follow_look_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_zoom_threshold, last.follow_zoom_threshold)) {
      ui.set_follow_zoom_threshold(vm.follow_zoom_threshold);
      last.follow_zoom_threshold = vm.follow_zoom_threshold;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_max_tether, last.follow_max_tether)) {
      ui.set_follow_max_tether(vm.follow_max_tether);
      last.follow_max_tether = vm.follow_max_tether;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_close_share, last.follow_close_share)) {
      ui.set_follow_close_share(vm.follow_close_share);
      last.follow_close_share = vm.follow_close_share;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_far_share, last.follow_far_share)) {
      ui.set_follow_far_share(vm.follow_far_share);
      last.follow_far_share = vm.follow_far_share;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_pan_limit, last.follow_pan_limit)) {
      ui.set_follow_pan_limit(vm.follow_pan_limit);
      last.follow_pan_limit = vm.follow_pan_limit;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_dof_enabled, last.follow_dof_enabled)) {
      ui.set_follow_dof_enabled(vm.follow_dof_enabled);
      last.follow_dof_enabled = vm.follow_dof_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_dof_transition, last.follow_dof_transition)) {
      ui.set_follow_dof_transition(vm.follow_dof_transition);
      last.follow_dof_transition = vm.follow_dof_transition;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_dof_amount, last.follow_dof_amount)) {
      ui.set_follow_dof_amount(vm.follow_dof_amount);
      last.follow_dof_amount = vm.follow_dof_amount;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_primary_group, last.follow_primary_group)) {
      ui.set_follow_primary_group(UiBinding::toUiString(vm.follow_primary_group));
      last.follow_primary_group = vm.follow_primary_group;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.follow_secondary_group, last.follow_secondary_group)) {
      ui.set_follow_secondary_group(UiBinding::toUiString(vm.follow_secondary_group));
      last.follow_secondary_group = vm.follow_secondary_group;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.camera_follow_expanded, last.camera_follow_expanded)) {
      ui.set_camera_follow_expanded(vm.camera_follow_expanded);
      last.camera_follow_expanded = vm.camera_follow_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_tether, last.has_tether)) {
      ui.set_has_tether(vm.has_tether);
      last.has_tether = vm.has_tether;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_enabled, last.tether_enabled)) {
      ui.set_tether_enabled(vm.tether_enabled);
      last.tether_enabled = vm.tether_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_primary_group, last.tether_primary_group)) {
      ui.set_tether_primary_group(UiBinding::toUiString(vm.tether_primary_group));
      last.tether_primary_group = vm.tether_primary_group;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_handler_group, last.tether_handler_group)) {
      ui.set_tether_handler_group(UiBinding::toUiString(vm.tether_handler_group));
      last.tether_handler_group = vm.tether_handler_group;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_pivot_group, last.tether_pivot_group)) {
      ui.set_tether_pivot_group(UiBinding::toUiString(vm.tether_pivot_group));
      last.tether_pivot_group = vm.tether_pivot_group;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_secured_anchor, last.tether_secured_anchor)) {
      ui.set_tether_secured_anchor(UiBinding::toUiString(vm.tether_secured_anchor));
      last.tether_secured_anchor = vm.tether_secured_anchor;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_max_length, last.tether_max_length)) {
      ui.set_tether_max_length(vm.tether_max_length);
      last.tether_max_length = vm.tether_max_length;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_locking_threshold, last.tether_locking_threshold)) {
      ui.set_tether_locking_threshold(vm.tether_locking_threshold);
      last.tether_locking_threshold = vm.tether_locking_threshold;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_ribbon_width, last.tether_ribbon_width)) {
      ui.set_tether_ribbon_width(vm.tether_ribbon_width);
      last.tether_ribbon_width = vm.tether_ribbon_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_color_r, last.tether_color_r)) {
      ui.set_tether_color_r(vm.tether_color_r);
      last.tether_color_r = vm.tether_color_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_color_g, last.tether_color_g)) {
      ui.set_tether_color_g(vm.tether_color_g);
      last.tether_color_g = vm.tether_color_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_color_b, last.tether_color_b)) {
      ui.set_tether_color_b(vm.tether_color_b);
      last.tether_color_b = vm.tether_color_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_fixed_height, last.tether_fixed_height)) {
      ui.set_tether_fixed_height(vm.tether_fixed_height);
      last.tether_fixed_height = vm.tether_fixed_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_start_secured, last.tether_start_secured)) {
      ui.set_tether_start_secured(vm.tether_start_secured);
      last.tether_start_secured = vm.tether_start_secured;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.tether_expanded, last.tether_expanded)) {
      ui.set_tether_expanded(vm.tether_expanded);
      last.tether_expanded = vm.tether_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_light, last.has_light)) {
      ui.set_has_light(vm.has_light);
      last.has_light = vm.has_light;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_type, last.light_type)) {
      ui.set_light_type(vm.light_type);
      last.light_type = vm.light_type;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_comp_color_r, last.light_comp_color_r)) {
      ui.set_light_comp_color_r(vm.light_comp_color_r);
      last.light_comp_color_r = vm.light_comp_color_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_comp_color_g, last.light_comp_color_g)) {
      ui.set_light_comp_color_g(vm.light_comp_color_g);
      last.light_comp_color_g = vm.light_comp_color_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_comp_color_b, last.light_comp_color_b)) {
      ui.set_light_comp_color_b(vm.light_comp_color_b);
      last.light_comp_color_b = vm.light_comp_color_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_intensity, last.light_intensity)) {
      ui.set_light_intensity(vm.light_intensity);
      last.light_intensity = vm.light_intensity;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_enabled, last.light_enabled)) {
      ui.set_light_enabled(vm.light_enabled);
      last.light_enabled = vm.light_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_negative, last.light_negative)) {
      ui.set_light_negative(vm.light_negative);
      last.light_negative = vm.light_negative;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_contribution, last.light_contribution)) {
      ui.set_light_contribution(vm.light_contribution);
      last.light_contribution = vm.light_contribution;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_range, last.light_range)) {
      ui.set_light_range(vm.light_range);
      last.light_range = vm.light_range;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_inner_cone, last.light_inner_cone)) {
      ui.set_light_inner_cone(vm.light_inner_cone);
      last.light_inner_cone = vm.light_inner_cone;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_outer_cone, last.light_outer_cone)) {
      ui.set_light_outer_cone(vm.light_outer_cone);
      last.light_outer_cone = vm.light_outer_cone;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_width, last.light_width)) {
      ui.set_light_width(vm.light_width);
      last.light_width = vm.light_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_height, last.light_height)) {
      ui.set_light_height(vm.light_height);
      last.light_height = vm.light_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_volumetric_fog_energy, last.light_volumetric_fog_energy)) {
      ui.set_light_volumetric_fog_energy(vm.light_volumetric_fog_energy);
      last.light_volumetric_fog_energy = vm.light_volumetric_fog_energy;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_linking_text, last.light_linking_text)) {
      ui.set_light_linking_text(UiBinding::toUiString(vm.light_linking_text));
      last.light_linking_text = vm.light_linking_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.light_expanded, last.light_expanded)) {
      ui.set_light_expanded(vm.light_expanded);
      last.light_expanded = vm.light_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_fog, last.has_fog)) {
      ui.set_has_fog(vm.has_fog);
      last.has_fog = vm.has_fog;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_enabled, last.fog_enabled)) {
      ui.set_fog_enabled(vm.fog_enabled);
      last.fog_enabled = vm.fog_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_volumetric_enabled, last.fog_volumetric_enabled)) {
      ui.set_fog_volumetric_enabled(vm.fog_volumetric_enabled);
      last.fog_volumetric_enabled = vm.fog_volumetric_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_density, last.fog_density)) {
      ui.set_fog_density(vm.fog_density);
      last.fog_density = vm.fog_density;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_height_falloff, last.fog_height_falloff)) {
      ui.set_fog_height_falloff(vm.fog_height_falloff);
      last.fog_height_falloff = vm.fog_height_falloff;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_view_distance, last.fog_view_distance)) {
      ui.set_fog_view_distance(vm.fog_view_distance);
      last.fog_view_distance = vm.fog_view_distance;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_albedo_r, last.fog_albedo_r)) {
      ui.set_fog_albedo_r(vm.fog_albedo_r);
      last.fog_albedo_r = vm.fog_albedo_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_albedo_g, last.fog_albedo_g)) {
      ui.set_fog_albedo_g(vm.fog_albedo_g);
      last.fog_albedo_g = vm.fog_albedo_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_albedo_b, last.fog_albedo_b)) {
      ui.set_fog_albedo_b(vm.fog_albedo_b);
      last.fog_albedo_b = vm.fog_albedo_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_g, last.fog_g)) {
      ui.set_fog_g(vm.fog_g);
      last.fog_g = vm.fog_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_emission_r, last.fog_emission_r)) {
      ui.set_fog_emission_r(vm.fog_emission_r);
      last.fog_emission_r = vm.fog_emission_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_emission_g, last.fog_emission_g)) {
      ui.set_fog_emission_g(vm.fog_emission_g);
      last.fog_emission_g = vm.fog_emission_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_emission_b, last.fog_emission_b)) {
      ui.set_fog_emission_b(vm.fog_emission_b);
      last.fog_emission_b = vm.fog_emission_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_emission_energy, last.fog_emission_energy)) {
      ui.set_fog_emission_energy(vm.fog_emission_energy);
      last.fog_emission_energy = vm.fog_emission_energy;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_ambient_inject, last.fog_ambient_inject)) {
      ui.set_fog_ambient_inject(vm.fog_ambient_inject);
      last.fog_ambient_inject = vm.fog_ambient_inject;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.fog_expanded, last.fog_expanded)) {
      ui.set_fog_expanded(vm.fog_expanded);
      last.fog_expanded = vm.fog_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_environment, last.has_environment)) {
      ui.set_has_environment(vm.has_environment);
      last.has_environment = vm.has_environment;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_enabled, last.env_enabled)) {
      ui.set_env_enabled(vm.env_enabled);
      last.env_enabled = vm.env_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_sky_enabled, last.env_sky_enabled)) {
      ui.set_env_sky_enabled(vm.env_sky_enabled);
      last.env_sky_enabled = vm.env_sky_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_ssao_enabled, last.env_ssao_enabled)) {
      ui.set_env_ssao_enabled(vm.env_ssao_enabled);
      last.env_ssao_enabled = vm.env_ssao_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_sdfgi_enabled, last.env_sdfgi_enabled)) {
      ui.set_env_sdfgi_enabled(vm.env_sdfgi_enabled);
      last.env_sdfgi_enabled = vm.env_sdfgi_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_glow_enabled, last.env_glow_enabled)) {
      ui.set_env_glow_enabled(vm.env_glow_enabled);
      last.env_glow_enabled = vm.env_glow_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_lut_enabled, last.env_lut_enabled)) {
      ui.set_env_lut_enabled(vm.env_lut_enabled);
      last.env_lut_enabled = vm.env_lut_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_tonemap_mode, last.env_tonemap_mode)) {
      ui.set_env_tonemap_mode(vm.env_tonemap_mode);
      last.env_tonemap_mode = vm.env_tonemap_mode;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_sky_top_r, last.env_sky_top_r)) {
      ui.set_env_sky_top_r(vm.env_sky_top_r);
      last.env_sky_top_r = vm.env_sky_top_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_sky_top_g, last.env_sky_top_g)) {
      ui.set_env_sky_top_g(vm.env_sky_top_g);
      last.env_sky_top_g = vm.env_sky_top_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_sky_top_b, last.env_sky_top_b)) {
      ui.set_env_sky_top_b(vm.env_sky_top_b);
      last.env_sky_top_b = vm.env_sky_top_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_sky_horizon_r, last.env_sky_horizon_r)) {
      ui.set_env_sky_horizon_r(vm.env_sky_horizon_r);
      last.env_sky_horizon_r = vm.env_sky_horizon_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_sky_horizon_g, last.env_sky_horizon_g)) {
      ui.set_env_sky_horizon_g(vm.env_sky_horizon_g);
      last.env_sky_horizon_g = vm.env_sky_horizon_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_sky_horizon_b, last.env_sky_horizon_b)) {
      ui.set_env_sky_horizon_b(vm.env_sky_horizon_b);
      last.env_sky_horizon_b = vm.env_sky_horizon_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_sky_curve, last.env_sky_curve)) {
      ui.set_env_sky_curve(vm.env_sky_curve);
      last.env_sky_curve = vm.env_sky_curve;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_sky_energy, last.env_sky_energy)) {
      ui.set_env_sky_energy(vm.env_sky_energy);
      last.env_sky_energy = vm.env_sky_energy;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_bg_color_r, last.env_bg_color_r)) {
      ui.set_env_bg_color_r(vm.env_bg_color_r);
      last.env_bg_color_r = vm.env_bg_color_r;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_bg_color_g, last.env_bg_color_g)) {
      ui.set_env_bg_color_g(vm.env_bg_color_g);
      last.env_bg_color_g = vm.env_bg_color_g;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_bg_color_b, last.env_bg_color_b)) {
      ui.set_env_bg_color_b(vm.env_bg_color_b);
      last.env_bg_color_b = vm.env_bg_color_b;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_bg_energy, last.env_bg_energy)) {
      ui.set_env_bg_energy(vm.env_bg_energy);
      last.env_bg_energy = vm.env_bg_energy;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_ssao_radius, last.env_ssao_radius)) {
      ui.set_env_ssao_radius(vm.env_ssao_radius);
      last.env_ssao_radius = vm.env_ssao_radius;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_ssao_intensity, last.env_ssao_intensity)) {
      ui.set_env_ssao_intensity(vm.env_ssao_intensity);
      last.env_ssao_intensity = vm.env_ssao_intensity;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_ssao_power, last.env_ssao_power)) {
      ui.set_env_ssao_power(vm.env_ssao_power);
      last.env_ssao_power = vm.env_ssao_power;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_ssao_strength, last.env_ssao_strength)) {
      ui.set_env_ssao_strength(vm.env_ssao_strength);
      last.env_ssao_strength = vm.env_ssao_strength;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_glow_strength, last.env_glow_strength)) {
      ui.set_env_glow_strength(vm.env_glow_strength);
      last.env_glow_strength = vm.env_glow_strength;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_glow_bloom, last.env_glow_bloom)) {
      ui.set_env_glow_bloom(vm.env_glow_bloom);
      last.env_glow_bloom = vm.env_glow_bloom;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_glow_level3, last.env_glow_level3)) {
      ui.set_env_glow_level3(vm.env_glow_level3);
      last.env_glow_level3 = vm.env_glow_level3;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.env_color_lut_path, last.env_color_lut_path)) {
      ui.set_env_color_lut_path(UiBinding::toUiString(vm.env_color_lut_path));
      last.env_color_lut_path = vm.env_color_lut_path;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.environment_expanded, last.environment_expanded)) {
      ui.set_environment_expanded(vm.environment_expanded);
      last.environment_expanded = vm.environment_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_collider, last.has_collider)) {
      ui.set_has_collider(vm.has_collider);
      last.has_collider = vm.has_collider;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_shape, last.collider_shape)) {
      ui.set_collider_shape(vm.collider_shape);
      last.collider_shape = vm.collider_shape;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_body, last.collider_body)) {
      ui.set_collider_body(vm.collider_body);
      last.collider_body = vm.collider_body;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_layer, last.collider_layer)) {
      ui.set_collider_layer(vm.collider_layer);
      last.collider_layer = vm.collider_layer;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_mask, last.collider_mask)) {
      ui.set_collider_mask(vm.collider_mask);
      last.collider_mask = vm.collider_mask;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_box_x, last.collider_box_x)) {
      ui.set_collider_box_x(vm.collider_box_x);
      last.collider_box_x = vm.collider_box_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_box_y, last.collider_box_y)) {
      ui.set_collider_box_y(vm.collider_box_y);
      last.collider_box_y = vm.collider_box_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_box_z, last.collider_box_z)) {
      ui.set_collider_box_z(vm.collider_box_z);
      last.collider_box_z = vm.collider_box_z;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_sphere_radius, last.collider_sphere_radius)) {
      ui.set_collider_sphere_radius(vm.collider_sphere_radius);
      last.collider_sphere_radius = vm.collider_sphere_radius;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_capsule_radius, last.collider_capsule_radius)) {
      ui.set_collider_capsule_radius(vm.collider_capsule_radius);
      last.collider_capsule_radius = vm.collider_capsule_radius;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_capsule_height, last.collider_capsule_height)) {
      ui.set_collider_capsule_height(vm.collider_capsule_height);
      last.collider_capsule_height = vm.collider_capsule_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collider_expanded, last.collider_expanded)) {
      ui.set_collider_expanded(vm.collider_expanded);
      last.collider_expanded = vm.collider_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_character_controller, last.has_character_controller)) {
      ui.set_has_character_controller(vm.has_character_controller);
      last.has_character_controller = vm.has_character_controller;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.cct_radius, last.cct_radius)) {
      ui.set_cct_radius(vm.cct_radius);
      last.cct_radius = vm.cct_radius;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.cct_height, last.cct_height)) {
      ui.set_cct_height(vm.cct_height);
      last.cct_height = vm.cct_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.cct_slope_limit, last.cct_slope_limit)) {
      ui.set_cct_slope_limit(vm.cct_slope_limit);
      last.cct_slope_limit = vm.cct_slope_limit;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.cct_step_height, last.cct_step_height)) {
      ui.set_cct_step_height(vm.cct_step_height);
      last.cct_step_height = vm.cct_step_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.cct_snap, last.cct_snap)) {
      ui.set_cct_snap(vm.cct_snap);
      last.cct_snap = vm.cct_snap;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.cct_skin, last.cct_skin)) {
      ui.set_cct_skin(vm.cct_skin);
      last.cct_skin = vm.cct_skin;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.cct_mask, last.cct_mask)) {
      ui.set_cct_mask(vm.cct_mask);
      last.cct_mask = vm.cct_mask;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.character_controller_expanded, last.character_controller_expanded)) {
      ui.set_character_controller_expanded(vm.character_controller_expanded);
      last.character_controller_expanded = vm.character_controller_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.groups_text, last.groups_text)) {
      ui.set_groups_text(UiBinding::toUiString(vm.groups_text));
      last.groups_text = vm.groups_text;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.add_menu_enabled, last.add_menu_enabled)) {
      ui.set_add_menu_enabled(vm.add_menu_enabled);
      last.add_menu_enabled = vm.add_menu_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_skeleton, last.has_skeleton)) {
      ui.set_has_skeleton(vm.has_skeleton);
      last.has_skeleton = vm.has_skeleton;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_animation_tree, last.has_animation_tree)) {
      ui.set_has_animation_tree(vm.has_animation_tree);
      last.has_animation_tree = vm.has_animation_tree;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.remove_skeleton_enabled, last.remove_skeleton_enabled)) {
      ui.set_remove_skeleton_enabled(vm.remove_skeleton_enabled);
      last.remove_skeleton_enabled = vm.remove_skeleton_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.skeleton_expanded, last.skeleton_expanded)) {
      ui.set_skeleton_expanded(vm.skeleton_expanded);
      last.skeleton_expanded = vm.skeleton_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.animation_tree_expanded, last.animation_tree_expanded)) {
      ui.set_animation_tree_expanded(vm.animation_tree_expanded);
      last.animation_tree_expanded = vm.animation_tree_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.has_animation_player, last.has_animation_player)) {
      ui.set_has_animation_player(vm.has_animation_player);
      last.has_animation_player = vm.has_animation_player;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.animation_player_expanded, last.animation_player_expanded)) {
      ui.set_animation_player_expanded(vm.animation_player_expanded);
      last.animation_player_expanded = vm.animation_player_expanded;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_picker_open, last.clip_picker_open)) {
      ui.set_clip_picker_open(vm.clip_picker_open);
      last.clip_picker_open = vm.clip_picker_open;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.clip_picker_target_index, last.clip_picker_target_index)) {
      ui.set_clip_picker_target_index(vm.clip_picker_target_index);
      last.clip_picker_target_index = vm.clip_picker_target_index;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_tree_canvas_open_enabled, last.anim_tree_canvas_open_enabled)) {
      ui.set_anim_tree_canvas_open_enabled(vm.anim_tree_canvas_open_enabled);
      last.anim_tree_canvas_open_enabled = vm.anim_tree_canvas_open_enabled;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_tree_canvas_open, last.anim_tree_canvas_open)) {
      ui.set_anim_tree_canvas_open(vm.anim_tree_canvas_open);
      last.anim_tree_canvas_open = vm.anim_tree_canvas_open;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_tree_canvas_dirty, last.anim_tree_canvas_dirty)) {
      ui.set_anim_tree_canvas_dirty(vm.anim_tree_canvas_dirty);
      last.anim_tree_canvas_dirty = vm.anim_tree_canvas_dirty;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_tree_can_save, last.anim_tree_can_save)) {
      ui.set_anim_tree_can_save(vm.anim_tree_can_save);
      last.anim_tree_can_save = vm.anim_tree_can_save;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_tree_selected_label, last.anim_tree_selected_label)) {
      ui.set_anim_tree_selected_label(UiBinding::toUiString(vm.anim_tree_selected_label));
      last.anim_tree_selected_label = vm.anim_tree_selected_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_tree_selected_detail, last.anim_tree_selected_detail)) {
      ui.set_anim_tree_selected_detail(UiBinding::toUiString(vm.anim_tree_selected_detail));
      last.anim_tree_selected_detail = vm.anim_tree_selected_detail;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_tree_selected_edit_label, last.anim_tree_selected_edit_label)) {
      ui.set_anim_tree_selected_edit_label(UiBinding::toUiString(vm.anim_tree_selected_edit_label));
      last.anim_tree_selected_edit_label = vm.anim_tree_selected_edit_label;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_tree_selected_edit_value, last.anim_tree_selected_edit_value)) {
      ui.set_anim_tree_selected_edit_value(UiBinding::toUiString(vm.anim_tree_selected_edit_value));
      last.anim_tree_selected_edit_value = vm.anim_tree_selected_edit_value;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.anim_tree_live_status, last.anim_tree_live_status)) {
      ui.set_anim_tree_live_status(UiBinding::toUiString(vm.anim_tree_live_status));
      last.anim_tree_live_status = vm.anim_tree_live_status;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(InspectorPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
