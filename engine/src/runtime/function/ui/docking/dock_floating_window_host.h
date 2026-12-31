#pragma once

#include "runtime/core/base/core_export.h"

#include "editor_window.h"

#include <SDL3/SDL.h>

#include <functional>
#include <string_view>

#include <slint.h>

#include "EASTL/hash_map.h"
#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/function/slint/generated/slint_designer_inspector_panel_viewmodel.gen.h"
#include "runtime/function/ui/docking/dock_layout_model.h"
#include "runtime/function/ui/docking/dock_manager.h"
#include "runtime/function/ui/docking/dock_types.h"
#include "runtime/platform/window/child_window_registry.h"

class FloatingPanelWindow;

namespace Blunder {

class SlintSystem;
class WindowSystem;

struct NativeFloatHierarchyRow {
  int entity_id{0};
  eastl::string name;
  int depth{0};
  bool expanded{false};
  bool has_children{false};
  bool selected{false};
  bool is_last_sibling{false};
  int ancestor_cont_mask{0};
  bool object_active{true};
  bool active_in_hierarchy{true};
  eastl::vector<int> icon_kinds;
  eastl::vector<int> icon_indices;
};

struct NativeFloatBrowserTreeRow {
  eastl::string path;
  eastl::string name;
  int depth{0};
  bool is_dir{false};
  bool expanded{false};
  bool has_children{false};
};

struct NativeFloatBrowserGridRow {
  eastl::string path;
  eastl::string name;
  slint::Image thumb;
  bool is_dir{false};
  bool is_scene{false};
  bool selected{false};
  int type_kind{5};
  eastl::string type_label;
  eastl::string size_text;
  eastl::string date_text;
};

struct NativeFloatBrowserPathSegment {
  eastl::string path;
  eastl::string name;
};

struct NativeFloatBehaviourPropRow {
  eastl::string key;
  eastl::string kind;
  bool bool_value{false};
  float number_value{0.0f};
  eastl::string string_value;
  bool missing_type{false};
  bool clip_name_invalid{false};
};

struct NativeFloatBehaviourRow {
  int behaviour_id{0};
  eastl::string type_name;
  bool missing{false};
  eastl::vector<NativeFloatBehaviourPropRow> props;
};

struct NativeFloatAnimationClipRow {
  int entry_index{0};
  eastl::string clip_name;
  eastl::string clip_guid;
  eastl::string clip_display;
  bool clip_invalid{false};
};

struct NativeFloatSkeletonModifierRow {
  int modifier_index{0};
  eastl::string type_name;
  bool enabled{true};
  bool missing{false};
  eastl::string bone_name;
  float open_amount{0.0f};
  bool attach_driven{false};
  float target_x{0.0f};
  float target_y{0.0f};
  float target_z{1.0f};
  eastl::string child_entity_name;
  eastl::string end_bone_name;
  float stiffness{0.2f};
  float drag{0.2f};
  float gravity_x{0.0f};
  float gravity_y{0.0f};
  float gravity_z{0.0f};
  float end_bone_length{0.1f};
};

struct NativeFloatHistoryRow {
  eastl::string label;
  int index{0};
  int stack{0};
  bool is_applied{false};
  bool is_current{false};
  bool is_group{false};
};

struct NativeFloatClipAnatomyKey {
  float time{0.0f};
  int key_index{-1};
  bool selected{false};
  eastl::string label;
};

struct NativeFloatClipAnatomyRow {
  bool is_group{false};
  bool is_method_track{false};
  eastl::string bone;
  eastl::string label;
  int channel{0};
  bool collapsed{false};
  eastl::vector<NativeFloatClipAnatomyKey> keys;
};

struct NativeFloatConsoleRow {
  eastl::string time;
  int severity{0};
  eastl::string text;
  eastl::string stack;
  int origin{0};
  int count{1};
  int ring_index{0};
};

struct NativeFloatPanelSnapshot {
  DockPanelKind panel_kind{DockPanelKind::custom};
  eastl::vector<NativeFloatHierarchyRow> hierarchy_rows;
  int hierarchy_selected_entity_id{0};
  eastl::string hierarchy_scene_display_name;
  bool inspector_has_selection{false};
  eastl::string inspector_entity_name;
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
  eastl::vector<NativeFloatBehaviourRow> inspector_behaviours;
  eastl::vector<eastl::string> inspector_behaviour_type_choices;
  eastl::vector<eastl::string> inspector_behaviour_clip_name_choices;
  bool inspector_behaviours_expanded{true};
  eastl::vector<NativeFloatSkeletonModifierRow> inspector_skeleton_modifiers;
  eastl::vector<eastl::string> inspector_skeleton_modifier_type_choices;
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
  eastl::string inspector_follow_mode{"follow"};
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
  eastl::string inspector_follow_primary_group;
  eastl::string inspector_follow_secondary_group;
  bool inspector_camera_follow_expanded{true};
  bool inspector_has_tether{false};
  bool inspector_tether_enabled{true};
  eastl::string inspector_tether_primary_group;
  eastl::string inspector_tether_handler_group;
  eastl::string inspector_tether_pivot_group;
  eastl::string inspector_tether_secured_anchor;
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
  eastl::string inspector_light_linking_text;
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
  eastl::string inspector_env_color_lut_path;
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
  eastl::string inspector_groups_text;
  bool inspector_has_animation_player{false};
  eastl::vector<NativeFloatAnimationClipRow> inspector_animation_clips;
  bool inspector_animation_player_expanded{true};
  bool inspector_add_menu_enabled{false};
  bool inspector_has_skeleton{false};
  bool inspector_has_animation_tree{false};
  bool inspector_remove_skeleton_enabled{true};
  bool inspector_asset_mode{false};
  eastl::string inspector_asset_display_name;
  eastl::string inspector_asset_guid;
  eastl::string inspector_asset_type;
  eastl::string inspector_asset_intermediate_path;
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
  eastl::string mesh_slot_base_color_name;
  bool mesh_slot_base_color_assigned{false};
  eastl::string mesh_slot_metallic_name;
  bool mesh_slot_metallic_assigned{false};
  eastl::string mesh_slot_normal_name;
  bool mesh_slot_normal_assigned{false};
  eastl::string mesh_slot_occlusion_name;
  bool mesh_slot_occlusion_assigned{false};
  eastl::vector<NativeFloatBrowserTreeRow> browser_tree_rows;
  eastl::vector<NativeFloatBrowserGridRow> browser_grid_rows;
  eastl::vector<NativeFloatBrowserPathSegment> browser_path_segments;
  bool browser_drag_active{false};
  eastl::string browser_drag_source_path;
  eastl::string browser_drop_highlight_path;
  bool browser_viewport_drop_active{false};
  eastl::string browser_status_text;
  eastl::string browser_selected_folder_path;
  float browser_thumb_size{64.0f};
  bool browser_details_view{false};
  int browser_sort_column{0};
  bool browser_sort_ascending{true};
  eastl::vector<NativeFloatHistoryRow> history_rows;
  bool history_filter_scene{true};
  bool history_filter_global{true};
  eastl::string browser_inline_rename_path;
  eastl::string browser_inline_rename_buffer;
  bool anim_preview_enabled{false};
  bool anim_preview_playing{false};
  bool anim_preview_pause_enabled{false};
  bool anim_preview_stop_enabled{false};
  bool anim_preview_paused{false};
  bool anim_preview_looping{false};
  float anim_preview_time_scale{1.0f};
  eastl::string anim_preview_time_scale_text;
  float anim_preview_playhead{0.0f};
  float anim_preview_clip_length{1.0f};
  eastl::string anim_preview_clip_name;
  eastl::string anim_preview_clock_text;
  eastl::vector<eastl::string> anim_preview_fire_clips;
  eastl::string anim_preview_fire_target;
  bool anim_preview_in_cine{false};
  bool anim_preview_input_suppressed{false};
  eastl::vector<NativeFloatClipAnatomyRow> anim_preview_anatomy_rows;
  eastl::string anim_preview_anatomy_filter;
  bool anim_clip_open{false};
  bool anim_clip_read_only{false};
  eastl::string anim_clip_read_only_reason;
  bool anim_clip_dirty{false};
  bool anim_clip_can_undo{false};
  bool anim_clip_can_redo{false};
  bool anim_clip_can_save{false};
  bool anim_clip_can_duplicate{false};
  eastl::string anim_clip_undo_label;
  eastl::string anim_clip_redo_label;
  bool anim_clip_snap_enabled{true};
  int anim_clip_snap_fps{30};
  int anim_clip_inspector_kind{0};
  eastl::string anim_clip_inspector_header;
  int anim_clip_inspector_channel{0};
  int anim_clip_inspector_interp{1};
  eastl::string anim_clip_inspector_time_text;
  eastl::string anim_clip_inspector_x_text;
  eastl::string anim_clip_inspector_y_text;
  eastl::string anim_clip_inspector_z_text;
  eastl::string anim_clip_inspector_w_text;
  bool anim_clip_inspector_rot_euler{true};
  eastl::string anim_clip_inspector_method_name;
  eastl::string anim_clip_inspector_method_args;
  bool anim_clip_inspector_method_args_over_cap{false};
  eastl::vector<NativeFloatConsoleRow> console_rows;
  int console_selected_index{-1};
  eastl::string console_detail_text;
  eastl::string console_detail_stack;
  bool console_collapse{false};
  bool console_clear_on_play{true};
  bool console_error_pause{false};
  bool console_filter_log{true};
  bool console_filter_warning{true};
  bool console_filter_error{true};
  int console_count_log{0};
  int console_count_warning{0};
  int console_count_error{0};
  eastl::string console_search_text;
};

class BLUNDER_CORE_API DockFloatingWindowHost final {
 public:
  struct FloatEntry {
    DockId node_id{k_invalid_dock_id};
    DockId widget_id{k_invalid_dock_id};
    DockId container_id{k_invalid_dock_id};
    DockPanelKind panel_kind{DockPanelKind::custom};
    SDL_Window* sdl_window{nullptr};
  };

  struct Callbacks {
    std::function<void()> on_docking_dirty;
    std::function<void(DockId widget_id)> on_close_widget;
    std::function<void(DockId node_id, float x, float y, bool resize, DockResizeEdge edge)>
        on_floating_pressed;
    std::function<void(float x, float y)> on_floating_moved;
    std::function<void()> on_floating_released;
    std::function<void(DockId widget_id, float x, float y)> on_tab_pressed;
    std::function<void(float x, float y)> on_tab_moved;
    std::function<void(float x, float y)> on_tab_released;
    std::function<void(int entity_id)> on_hierarchy_entity_selected;
    std::function<void(int entity_id)> on_hierarchy_entity_context_selected;
    std::function<void(int entity_id)> on_hierarchy_entity_toggle;
    std::function<void(int entity_id, const slint::SharedString& kind)> on_hierarchy_create_requested;
    std::function<void(int entity_id)> on_hierarchy_delete_requested;
    std::function<void(int entity_id, float mouse_x, float row_width)> on_hierarchy_icon_pressed;
    std::function<void(int entity_id)> on_hierarchy_active_checkbox_clicked;
    std::function<void()> on_hierarchy_active_toggle_requested;
    std::function<void()> on_inspector_object_active_toggled;
    std::function<void()> on_inspector_activated;
    std::function<void(bool)> on_mesh_expand_hierarchy_toggled;
    std::function<void(bool)> on_mesh_material_unlit_toggled;
    std::function<void(bool)> on_mesh_material_double_sided_toggled;
    std::function<void(int, float, float, float, float, bool)> on_mesh_material_scalar_committed;
    std::function<void(int, const slint::SharedString&)> on_color_hex_entered;
    std::function<void()> on_mesh_material_reset_requested;
    std::function<void(int)> on_mesh_slot_pick_requested;
    std::function<void(int)> on_mesh_slot_clear_requested;
    std::function<void(int, const slint::SharedString&)> on_mesh_slot_drop_requested;
    std::function<void(int, const slint::SharedString&)> on_inspector_animation_clip_drop_requested;
    std::function<void()> on_inspector_transform_edited;
    std::function<void(int, const slint::SharedString&)> on_inspector_field_text_committed;
    std::function<void(int, bool)> on_inspector_field_focus_changed;
    std::function<void(bool)> on_inspector_rotation_mode_changed;
    std::function<void(bool)> on_inspector_scale_link_toggled;
    std::function<void(bool)> on_inspector_multi_edit_mode_changed;
    std::function<void(const slint::SharedString&)> on_inspector_add_behaviour;
    std::function<void(int)> on_inspector_remove_behaviour;
    std::function<void(int, int)> on_inspector_reorder_behaviour;
    std::function<void(const slint::SharedString&)>
        on_inspector_open_behaviour_script;
    std::function<void(int, const slint::SharedString&, const slint::SharedString&, float, bool,
                       bool)>
        on_inspector_commit_behaviour_prop;
    std::function<void(const slint::SharedString&)> on_inspector_add_skeleton_modifier;
    std::function<void(int)> on_inspector_remove_skeleton_modifier;
    std::function<void(int, int)> on_inspector_reorder_skeleton_modifier;
    std::function<void(int, bool)> on_inspector_set_skeleton_modifier_enabled;
    std::function<void(int, const slint::SharedString&, const slint::SharedString&, float, bool,
                       bool)>
        on_inspector_commit_skeleton_modifier_field;
    std::function<void(const NativeFloatPanelSnapshot&)> on_inspector_sync_from_float;
    std::function<void(bool)> on_inspector_camera_edited;
    std::function<void(bool)> on_inspector_camera_follow_edited;
    std::function<void(bool)> on_inspector_tether_edited;
    std::function<void(bool)> on_inspector_light_edited;
    std::function<void(bool)> on_inspector_fog_edited;
    std::function<void(bool)> on_inspector_environment_edited;
    std::function<void(bool)> on_inspector_collider_edited;
    std::function<void(bool)> on_inspector_character_controller_edited;
    std::function<void()> on_inspector_groups_edited;
    std::function<void(const slint::SharedString&)> on_inspector_add_unique_attachment;
    std::function<void(const slint::SharedString&)> on_inspector_remove_unique_attachment;
    std::function<void()> on_inspector_add_clip;
    std::function<void(int)> on_inspector_remove_clip;
    std::function<void(int, const slint::SharedString&, const slint::SharedString&)>
        on_inspector_commit_animation_clip;
    std::function<void(int)> on_inspector_open_clip_picker;
    std::function<void(const slint::SharedString&, const slint::SharedString&,
                       const slint::SharedString&)>
        on_inspector_pick_clip_choice;
    std::function<void(const slint::SharedString&)> on_browser_folder_selected;
    std::function<void(const slint::SharedString&)> on_browser_folder_toggle;
    std::function<void()> on_browser_refresh_requested;
    std::function<void()> on_browser_import_requested;
    std::function<void(const slint::SharedString&)> on_browser_new_scene_requested;
    std::function<void(const slint::SharedString&)> on_browser_new_folder_requested;
    std::function<void(const slint::SharedString&)> on_browser_rename_requested;
    std::function<void(const slint::SharedString&)> on_browser_delete_requested;
    std::function<void(const slint::SharedString&, bool, bool)> on_browser_grid_select;
    std::function<void(const slint::SharedString&, float, float)> on_browser_item_press;
    std::function<void(const slint::SharedString&, float, float)> on_browser_item_move;
    std::function<void(const slint::SharedString&, float, float)> on_browser_item_release;
    std::function<void(const slint::SharedString&)>
        on_browser_item_double_clicked;
    std::function<void(const slint::SharedString&)> on_browser_search_changed;
    std::function<void(const slint::SharedString&)> on_browser_path_segment_clicked;
    std::function<void(int)> on_browser_sort_clicked;
    std::function<void(bool, bool)> on_history_filter_changed;
    std::function<void(int, int)> on_history_entry_clicked;
    std::function<void()> on_console_clear_clicked;
    std::function<void(bool)> on_console_collapse_toggled;
    std::function<void(bool)> on_console_clear_on_play_toggled;
    std::function<void(bool)> on_console_error_pause_toggled;
    std::function<void(bool, bool, bool)> on_console_filter_changed;
    std::function<void(const slint::SharedString&)> on_console_search_edited;
    std::function<void(int)> on_console_row_selected;
    std::function<void(const slint::SharedString&)> on_browser_inline_rename_commit;
    std::function<void()> on_browser_inline_rename_cancel;
    std::function<void()> on_anim_preview_play_requested;
    std::function<void()> on_anim_preview_pause_requested;
    std::function<void()> on_anim_preview_stop_requested;
    std::function<void()> on_anim_preview_loop_toggled;
    std::function<void()> on_anim_preview_params_edited;
    std::function<void()> on_anim_preview_timescale_pressed;
    std::function<void()> on_anim_preview_timescale_edited;
    std::function<void()> on_anim_preview_sync_fire_requested;
    std::function<void()> on_anim_preview_enter_cine_requested;
    std::function<void()> on_anim_preview_end_cine_requested;
    std::function<void(float)> on_anim_preview_seeked;
    std::function<void(const slint::SharedString&)> on_anim_preview_fire_target_changed;
    std::function<void(const slint::SharedString&)>
        on_anim_preview_anatomy_filter_changed;
    std::function<void(const slint::SharedString&)>
        on_anim_preview_anatomy_group_toggled;
    std::function<void(bool)> on_anim_window_focus_changed;
    std::function<void()> on_anim_clip_undo_requested;
    std::function<void()> on_anim_clip_redo_requested;
    std::function<void()> on_anim_clip_save_requested;
    std::function<void()> on_anim_clip_duplicate_requested;
    std::function<void()> on_anim_clip_snap_toggled;
    std::function<void(int)> on_anim_clip_snap_fps_changed;
    std::function<void()> on_anim_clip_add_key_requested;
    std::function<void()> on_anim_clip_add_event_requested;
    std::function<void()> on_anim_clip_delete_key_requested;
    std::function<void(bool, const slint::SharedString&, int, int)>
        on_anim_clip_key_selected;
    std::function<void(bool, const slint::SharedString&, int, int)>
        on_anim_clip_key_drag_started;
    std::function<void(float)> on_anim_clip_key_drag_moved;
    std::function<void()> on_anim_clip_key_drag_ended;
    std::function<void()> on_anim_clip_key_drag_cancelled;
    std::function<void(const slint::SharedString&)>
        on_anim_clip_inspector_time_committed;
    std::function<void(int)> on_anim_clip_inspector_interp_changed;
    std::function<void(bool)> on_anim_clip_inspector_rot_mode_changed;
    std::function<void(const slint::SharedString&, const slint::SharedString&,
                       const slint::SharedString&, const slint::SharedString&)>
        on_anim_clip_inspector_value_committed;
    std::function<void(const slint::SharedString&)>
        on_anim_clip_inspector_method_name_committed;
    std::function<void(const slint::SharedString&)>
        on_anim_clip_inspector_method_args_committed;
    std::function<bool(const SDL_Event&)> on_anim_window_shortcut;
    std::function<void(int)> on_slint_preview_file_selected;
    std::function<void(int)> on_slint_preview_node_selected;
    std::function<void(int, const slint::SharedString&)> on_slint_preview_length_changed;
    std::function<void(const slint::SharedString&)> on_slint_preview_component_dropped;
    std::function<void()> on_slint_preview_new_page_requested;
    std::function<void()> on_slint_preview_save_requested;
    std::function<void()> on_slint_preview_discard_requested;
    std::function<void(float, float)> on_slint_preview_canvas_clicked;
    std::function<void(const slint::SharedString&)> on_designer_control_name_committed;
    std::function<void(const slint::SharedString&)> on_designer_control_type_committed;
    std::function<void(int)> on_designer_property_index_selected;
    std::function<void(bool)> on_designer_property_direction_toggled;
    std::function<void(const slint::SharedString&)> on_designer_property_default_committed;
    std::function<void(const slint::SharedString&, const slint::SharedString&)>
        on_designer_layout_field_committed;
    std::function<void(const slint::SharedString&)> on_designer_control_text_committed;
    std::function<void(const slint::SharedString&, const slint::SharedString&, bool,
                       const slint::SharedString&)>
        on_designer_add_property_requested;
  };

  void setCallbacks(Callbacks callbacks) { m_callbacks = eastl::move(callbacks); }

  bool slintPreviewImageSize(float& width, float& height) const;
  // Lowest node id when several native floats are open. Null when none is open.
  const FloatingPanelWindow* firstLivePanel() const;
  void applySlintPreview(
      const std::shared_ptr<slint::Model<slint::SharedString>>& files, int selected_index,
      const slint::Image& image, bool has_image, bool push_image,
      const slint::SharedString& error_text, const slint::SharedString& status_text,
      const std::shared_ptr<slint::Model<SlintDesignRow>>& hierarchy, int node,
      const slint::SharedString& node_label,
      const std::shared_ptr<slint::Model<SlintLengthRow>>& lengths,
      const std::shared_ptr<slint::Model<slint::SharedString>>& library, bool dirty,
      bool switch_ask, const UiGenerated::SlintDesignerInspectorPanelViewModel& inspector_vm,
      std::uint64_t generation);

  void initialize(WindowSystem* window_system, SlintSystem* slint_system);
  void shutdown();

  void sync(DockManager& manager, const DockLayoutModel& model, float docking_origin_x,
            float docking_origin_y);
  void setFloatVisible(DockId node_id, bool visible);
  void applyPanelSnapshot(DockId node_id, const NativeFloatPanelSnapshot& snapshot);
  void renderFrames();
  bool processEvent(const SDL_Event& event);
  // Pushes an interpreter picture onto the compiled floating windows.
  // Does not rebind their callbacks.
  std::size_t floatComponentCount() const;
  void publishHotRefresh(bool extension_has, const slint::Image& extension_image,
                         std::string_view extension_error, bool window_has,
                         const slint::Image& window_image, std::string_view window_error);
  void publishExternalPanel(bool has_image, const slint::Image& image, std::string_view error);

 private:
  FloatEntry* findEntry(DockId node_id);
  const FloatEntry* findEntry(DockId node_id) const;
  FloatEntry* findEntryByWindowId(SDL_WindowID window_id);
  void destroyEntry(FloatEntry& entry);
  void createEntry(const std::shared_ptr<DockNode>& node,
                   const std::shared_ptr<DockWidget>& widget, const DockRect& frame,
                   float docking_origin_x, float docking_origin_y);
  void syncTabs(DockManager& manager, FloatEntry& entry);
  void applySnapshotToEntry(FloatEntry& entry, const NativeFloatPanelSnapshot& snapshot);
  glm::vec2 toDockLocal(SDL_Window* float_window, float local_x, float local_y) const;

  WindowSystem* m_window_system{nullptr};
  SlintSystem* m_slint_system{nullptr};
  ChildWindowRegistry* m_child_windows{nullptr};
  float m_docking_origin_x{0.0f};
  float m_docking_origin_y{0.0f};
  Callbacks m_callbacks;
  std::uint64_t m_slint_preview_generation{0};
  bool m_slint_preview_pushed_image{false};
  eastl::vector<DockId> m_slint_preview_nodes;
  eastl::hash_map<DockId, UiGenerated::SlintDesignerInspectorPanelBinding> m_float_inspector_bindings;
  eastl::hash_map<DockId, FloatEntry> m_entries;
};

}  // namespace Blunder
