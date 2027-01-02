#include "runtime/core/log/log_system.h"
#include "runtime/core/reflection/engine_c_abi.h"
#include "runtime/function/audio/scene_audio_ambience.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/platform/input/gameplay_input.h"

#include <cstdio>
#include <filesystem>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_all_api_entries_non_null(const char* label, const BlunderNativeAbi& abi) {
  expect_true((std::string(label) + ": engine_abi_version").c_str(),
              abi.engine_abi_version != nullptr);
  expect_true((std::string(label) + ": object_create").c_str(),
              abi.object_create != nullptr);
  expect_true((std::string(label) + ": object_destroy").c_str(),
              abi.object_destroy != nullptr);
  expect_true((std::string(label) + ": object_is_valid").c_str(),
              abi.object_is_valid != nullptr);
  expect_true((std::string(label) + ": object_set_bool_property").c_str(),
              abi.object_set_bool_property != nullptr);
  expect_true((std::string(label) + ": object_get_bool_property").c_str(),
              abi.object_get_bool_property != nullptr);
  expect_true((std::string(label) + ": object_add_behaviour").c_str(),
              abi.object_add_behaviour != nullptr);
  expect_true((std::string(label) + ": object_remove_behaviour").c_str(),
              abi.object_remove_behaviour != nullptr);
  expect_true((std::string(label) + ": object_behaviour_count").c_str(),
              abi.object_behaviour_count != nullptr);
  expect_true((std::string(label) + ": object_behaviour_id_at").c_str(),
              abi.object_behaviour_id_at != nullptr);
  expect_true((std::string(label) + ": object_set_behaviour_peer").c_str(),
              abi.object_set_behaviour_peer != nullptr);
  expect_true((std::string(label) + ": object_get_behaviour_peer").c_str(),
              abi.object_get_behaviour_peer != nullptr);
  expect_true((std::string(label) + ": object_set_vec3_property").c_str(),
              abi.object_set_vec3_property != nullptr);
  expect_true((std::string(label) + ": object_get_vec3_property").c_str(),
              abi.object_get_vec3_property != nullptr);
  expect_true((std::string(label) + ": object_set_quat_property").c_str(),
              abi.object_set_quat_property != nullptr);
  expect_true((std::string(label) + ": object_get_quat_property").c_str(),
              abi.object_get_quat_property != nullptr);
  expect_true((std::string(label) + ": lifecycle_set_tick_hook").c_str(),
              abi.lifecycle_set_tick_hook != nullptr);
  expect_true((std::string(label) + ": lifecycle_set_ready_hook").c_str(),
              abi.lifecycle_set_ready_hook != nullptr);
  expect_true((std::string(label) + ": lifecycle_set_destroy_hook").c_str(),
              abi.lifecycle_set_destroy_hook != nullptr);
  expect_true((std::string(label) + ": lifecycle_clear_hooks").c_str(),
              abi.lifecycle_clear_hooks != nullptr);
  expect_true((std::string(label) + ": gameplay_input_get_move").c_str(),
              abi.gameplay_input_get_move != nullptr);
  expect_true((std::string(label) + ": gameplay_input_was_jump_pressed").c_str(),
              abi.gameplay_input_was_jump_pressed != nullptr);
  expect_true((std::string(label) + ": message_register").c_str(),
              abi.message_register != nullptr);
  expect_true((std::string(label) + ": message_send").c_str(),
              abi.message_send != nullptr);
  expect_true((std::string(label) + ": message_set_hook").c_str(),
              abi.message_set_hook != nullptr);
  expect_true((std::string(label) + ": message_clear_hook").c_str(),
              abi.message_clear_hook != nullptr);
  expect_true((std::string(label) + ": animation_player_play").c_str(),
              abi.animation_player_play != nullptr);
  expect_true((std::string(label) + ": animation_player_stop").c_str(),
              abi.animation_player_stop != nullptr);
  expect_true((std::string(label) + ": animation_player_set_loop").c_str(),
              abi.animation_player_set_loop != nullptr);
  expect_true((std::string(label) + ": animation_player_get_playback_position")
                  .c_str(),
              abi.animation_player_get_playback_position != nullptr);
  expect_true((std::string(label) + ": animation_player_get_clip_length").c_str(),
              abi.animation_player_get_clip_length != nullptr);
  expect_true(
      (std::string(label) + ": animation_player_add_pose_applied_listener")
          .c_str(),
      abi.animation_player_add_pose_applied_listener != nullptr);
  expect_true(
      (std::string(label) + ": animation_player_clear_pose_applied_listeners")
          .c_str(),
      abi.animation_player_clear_pose_applied_listeners != nullptr);
  expect_true((std::string(label) + ": animation_player_play_with_fade").c_str(),
              abi.animation_player_play_with_fade != nullptr);
  expect_true((std::string(label) + ": animation_player_set_slot").c_str(),
              abi.animation_player_set_slot != nullptr);
  expect_true((std::string(label) + ": animation_player_get_slot").c_str(),
              abi.animation_player_get_slot != nullptr);
  expect_true((std::string(label) + ": animation_player_set_blend_weight")
                  .c_str(),
              abi.animation_player_set_blend_weight != nullptr);
  expect_true((std::string(label) + ": animation_player_get_blend_weight")
                  .c_str(),
              abi.animation_player_get_blend_weight != nullptr);
  expect_true((std::string(label) + ": animation_player_set_time_scale").c_str(),
              abi.animation_player_set_time_scale != nullptr);
  expect_true((std::string(label) + ": animation_player_get_time_scale").c_str(),
              abi.animation_player_get_time_scale != nullptr);
  expect_true((std::string(label) + ": animation_tree_set_active").c_str(),
              abi.animation_tree_set_active != nullptr);
  expect_true((std::string(label) + ": animation_tree_get_active").c_str(),
              abi.animation_tree_get_active != nullptr);
  expect_true((std::string(label) + ": animation_tree_travel").c_str(),
              abi.animation_tree_travel != nullptr);
  expect_true((std::string(label) + ": animation_tree_start").c_str(),
              abi.animation_tree_start != nullptr);
  expect_true((std::string(label) + ": animation_tree_set_blend_space_scalar")
                  .c_str(),
              abi.animation_tree_set_blend_space_scalar != nullptr);
  expect_true((std::string(label) + ": animation_tree_get_blend_space_scalar")
                  .c_str(),
              abi.animation_tree_get_blend_space_scalar != nullptr);
  expect_true((std::string(label) + ": animation_tree_request_one_shot").c_str(),
              abi.animation_tree_request_one_shot != nullptr);
  expect_true((std::string(label) + ": animation_tree_set_add2_weight").c_str(),
              abi.animation_tree_set_add2_weight != nullptr);
  expect_true((std::string(label) + ": animation_tree_get_add2_weight").c_str(),
              abi.animation_tree_get_add2_weight != nullptr);
  expect_true((std::string(label) + ": animation_tree_set_blend_space_2d_param")
                  .c_str(),
              abi.animation_tree_set_blend_space_2d_param != nullptr);
  expect_true((std::string(label) + ": animation_tree_get_blend_space_2d_param")
                  .c_str(),
              abi.animation_tree_get_blend_space_2d_param != nullptr);
  expect_true((std::string(label) + ": animation_tree_set_asset_guid").c_str(),
              abi.animation_tree_set_asset_guid != nullptr);
  expect_true((std::string(label) + ": animation_tree_get_asset_guid").c_str(),
              abi.animation_tree_get_asset_guid != nullptr);
  expect_true((std::string(label) + ": animation_tree_set_tree_param_bool").c_str(),
              abi.animation_tree_set_tree_param_bool != nullptr);
  expect_true((std::string(label) + ": animation_tree_get_tree_param_bool").c_str(),
              abi.animation_tree_get_tree_param_bool != nullptr);
  expect_true((std::string(label) + ": animation_tree_set_tree_param_float").c_str(),
              abi.animation_tree_set_tree_param_float != nullptr);
  expect_true((std::string(label) + ": animation_tree_get_tree_param_float").c_str(),
              abi.animation_tree_get_tree_param_float != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_count").c_str(),
              abi.skeleton_modifier_count != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_enabled").c_str(),
              abi.skeleton_modifier_set_enabled != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_enabled").c_str(),
              abi.skeleton_modifier_get_enabled != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_move").c_str(),
              abi.skeleton_modifier_move != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_paper_mouth_open_amount")
                  .c_str(),
              abi.skeleton_modifier_set_paper_mouth_open_amount != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_paper_mouth_open_amount")
                  .c_str(),
              abi.skeleton_modifier_get_paper_mouth_open_amount != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_paper_mouth_bone_name")
                  .c_str(),
              abi.skeleton_modifier_set_paper_mouth_bone_name != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_paper_mouth_bone_name")
                  .c_str(),
              abi.skeleton_modifier_get_paper_mouth_bone_name != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_attach_bone_name")
                  .c_str(),
              abi.skeleton_modifier_set_attach_bone_name != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_attach_bone_name")
                  .c_str(),
              abi.skeleton_modifier_get_attach_bone_name != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_attach_child_object_id")
                  .c_str(),
              abi.skeleton_modifier_set_attach_child_object_id != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_attach_child_object_id")
                  .c_str(),
              abi.skeleton_modifier_get_attach_child_object_id != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_look_at_target").c_str(),
              abi.skeleton_modifier_set_look_at_target != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_look_at_target").c_str(),
              abi.skeleton_modifier_get_look_at_target != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_look_at_bone_name")
                  .c_str(),
              abi.skeleton_modifier_set_look_at_bone_name != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_look_at_bone_name")
                  .c_str(),
              abi.skeleton_modifier_get_look_at_bone_name != nullptr);
  expect_true((std::string(label) + ": animation_player_get_method_key_count")
                  .c_str(),
              abi.animation_player_get_method_key_count != nullptr);
  expect_true((std::string(label) + ": animation_player_get_method_key").c_str(),
              abi.animation_player_get_method_key != nullptr);
  expect_true((std::string(label) + ": sync_group_create").c_str(),
              abi.sync_group_create != nullptr);
  expect_true((std::string(label) + ": sync_group_destroy").c_str(),
              abi.sync_group_destroy != nullptr);
  expect_true((std::string(label) + ": sync_group_join").c_str(),
              abi.sync_group_join != nullptr);
  expect_true((std::string(label) + ": sync_group_leave").c_str(),
              abi.sync_group_leave != nullptr);
  expect_true((std::string(label) + ": sync_group_fire").c_str(),
              abi.sync_group_fire != nullptr);
  expect_true((std::string(label) + ": sync_group_fire_same_name").c_str(),
              abi.sync_group_fire_same_name != nullptr);
  expect_true((std::string(label) + ": sync_group_fire_same_name_seek").c_str(),
              abi.sync_group_fire_same_name_seek != nullptr);
  expect_true((std::string(label) + ": cine_enter").c_str(),
              abi.cine_enter != nullptr);
  expect_true((std::string(label) + ": cine_end").c_str(), abi.cine_end != nullptr);
  expect_true((std::string(label) + ": cine_is_in_cine").c_str(),
              abi.cine_is_in_cine != nullptr);
  expect_true((std::string(label) + ": cine_is_gameplay_input_suppressed").c_str(),
              abi.cine_is_gameplay_input_suppressed != nullptr);
  expect_true((std::string(label) + ": log").c_str(), abi.log != nullptr);
  expect_true((std::string(label) + ": animation_tree_play").c_str(),
              abi.animation_tree_play != nullptr);
  expect_true((std::string(label) + ": physics_raycast").c_str(),
              abi.physics_raycast != nullptr);
  expect_true((std::string(label) + ": physics_shapecast").c_str(),
              abi.physics_shapecast != nullptr);
  expect_true((std::string(label) + ": object_add_group").c_str(),
              abi.object_add_group != nullptr);
  expect_true((std::string(label) + ": object_remove_group").c_str(),
              abi.object_remove_group != nullptr);
  expect_true((std::string(label) + ": object_is_in_group").c_str(),
              abi.object_is_in_group != nullptr);
  expect_true((std::string(label) + ": object_group_count").c_str(),
              abi.object_group_count != nullptr);
  expect_true((std::string(label) + ": object_group_at").c_str(),
              abi.object_group_at != nullptr);
  expect_true((std::string(label) + ": find_objects_in_group").c_str(),
              abi.find_objects_in_group != nullptr);
  expect_true((std::string(label) + ": object_has_character_controller").c_str(),
              abi.object_has_character_controller != nullptr);
  expect_true((std::string(label) + ": character_controller_move_and_slide").c_str(),
              abi.character_controller_move_and_slide != nullptr);
  expect_true((std::string(label) + ": character_controller_set_velocity").c_str(),
              abi.character_controller_set_velocity != nullptr);
  expect_true((std::string(label) + ": character_controller_get_velocity").c_str(),
              abi.character_controller_get_velocity != nullptr);
  expect_true((std::string(label) + ": character_controller_is_on_floor").c_str(),
              abi.character_controller_is_on_floor != nullptr);
  expect_true((std::string(label) + ": character_controller_is_on_wall").c_str(),
              abi.character_controller_is_on_wall != nullptr);
  expect_true((std::string(label) + ": character_controller_is_on_ceiling").c_str(),
              abi.character_controller_is_on_ceiling != nullptr);
  expect_true((std::string(label) + ": scene_find_object").c_str(),
              abi.scene_find_object != nullptr);
  expect_true((std::string(label) + ": object_get_name").c_str(),
              abi.object_get_name != nullptr);
  expect_true((std::string(label) + ": object_get_parent").c_str(),
              abi.object_get_parent != nullptr);
  expect_true((std::string(label) + ": object_child_count").c_str(),
              abi.object_child_count != nullptr);
  expect_true((std::string(label) + ": object_child_at").c_str(),
              abi.object_child_at != nullptr);
  expect_true((std::string(label) + ": object_get_world_position").c_str(),
              abi.object_get_world_position != nullptr);
  expect_true((std::string(label) + ": debug_draw_line").c_str(),
              abi.debug_draw_line != nullptr);
  expect_true((std::string(label) + ": debug_draw_set_ingame_enabled").c_str(),
              abi.debug_draw_set_ingame_enabled != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_spring_bone_root_bone_name")
                  .c_str(),
              abi.skeleton_modifier_set_spring_bone_root_bone_name != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_spring_bone_root_bone_name")
                  .c_str(),
              abi.skeleton_modifier_get_spring_bone_root_bone_name != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_spring_bone_end_bone_name")
                  .c_str(),
              abi.skeleton_modifier_set_spring_bone_end_bone_name != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_spring_bone_end_bone_name")
                  .c_str(),
              abi.skeleton_modifier_get_spring_bone_end_bone_name != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_spring_bone_stiffness")
                  .c_str(),
              abi.skeleton_modifier_set_spring_bone_stiffness != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_spring_bone_stiffness")
                  .c_str(),
              abi.skeleton_modifier_get_spring_bone_stiffness != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_spring_bone_drag").c_str(),
              abi.skeleton_modifier_set_spring_bone_drag != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_spring_bone_drag").c_str(),
              abi.skeleton_modifier_get_spring_bone_drag != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_spring_bone_gravity")
                  .c_str(),
              abi.skeleton_modifier_set_spring_bone_gravity != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_spring_bone_gravity")
                  .c_str(),
              abi.skeleton_modifier_get_spring_bone_gravity != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_set_spring_bone_end_length")
                  .c_str(),
              abi.skeleton_modifier_set_spring_bone_end_length != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_get_spring_bone_end_length")
                  .c_str(),
              abi.skeleton_modifier_get_spring_bone_end_length != nullptr);
  expect_true((std::string(label) + ": object_set_world_position").c_str(),
              abi.object_set_world_position != nullptr);
  expect_true((std::string(label) + ": camera_set_view").c_str(),
              abi.camera_set_view != nullptr);
  expect_true((std::string(label) + ": line3d_set").c_str(), abi.line3d_set != nullptr);
  expect_true((std::string(label) + ": scene_create_object").c_str(),
              abi.scene_create_object != nullptr);
  expect_true((std::string(label) + ": label3d_show").c_str(),
              abi.label3d_show != nullptr);
  expect_true((std::string(label) + ": character_controller_move_displacement").c_str(),
              abi.character_controller_move_displacement != nullptr);
  expect_true((std::string(label) + ": game_shell_get_state").c_str(),
              abi.game_shell_get_state != nullptr);
  expect_true((std::string(label) + ": game_shell_command").c_str(),
              abi.game_shell_command != nullptr);
  expect_true((std::string(label) + ": animation_tree_set_time_seek_request").c_str(),
              abi.animation_tree_set_time_seek_request != nullptr);
  expect_true((std::string(label) + ": animation_tree_set_blend2_clips").c_str(),
              abi.animation_tree_set_blend2_clips != nullptr);
  expect_true((std::string(label) + ": animation_tree_get_current_state").c_str(),
              abi.animation_tree_get_current_state != nullptr);
  expect_true((std::string(label) + ": skeleton_modifier_add").c_str(),
              abi.skeleton_modifier_add != nullptr);
  expect_true((std::string(label) + ": walk_submit").c_str(),
              abi.walk_submit != nullptr);
  expect_true((std::string(label) + ": line3d_path_length").c_str(),
              abi.line3d_path_length != nullptr);
  expect_true((std::string(label) + ": audio_set_bus_volumes").c_str(),
              abi.audio_set_bus_volumes != nullptr);
  expect_true((std::string(label) + ": audio_get_bus_volumes").c_str(),
              abi.audio_get_bus_volumes != nullptr);
  expect_true((std::string(label) + ": audio_get_stats").c_str(),
              abi.audio_get_stats != nullptr);
  expect_true((std::string(label) + ": particles_get_stats").c_str(),
              abi.particles_get_stats != nullptr);
  expect_true((std::string(label) + ": tether_get_config").c_str(),
              abi.tether_get_config != nullptr);
  expect_true((std::string(label) + ": world_content_get_item_state").c_str(),
              abi.world_content_get_item_state != nullptr);
  expect_true((std::string(label) + ": world_content_set_item_state").c_str(),
              abi.world_content_set_item_state != nullptr);
  expect_true((std::string(label) + ": world_content_get_gate_opened").c_str(),
              abi.world_content_get_gate_opened != nullptr);
  expect_true((std::string(label) + ": world_content_set_gate_opened").c_str(),
              abi.world_content_set_gate_opened != nullptr);
  expect_true((std::string(label) + ": world_content_show_label").c_str(),
              abi.world_content_show_label != nullptr);
  expect_true((std::string(label) + ": game_shell_show_subtitle").c_str(),
              abi.game_shell_show_subtitle != nullptr);
  expect_true((std::string(label) + ": localization_tr").c_str(),
              abi.localization_tr != nullptr);
  expect_true((std::string(label) + ": flow_set_hook").c_str(),
              abi.flow_set_hook != nullptr);
  expect_true((std::string(label) + ": audio_play").c_str(),
              abi.audio_play != nullptr);
  expect_true((std::string(label) + ": play_set_paused").c_str(),
              abi.play_set_paused != nullptr);
  expect_true((std::string(label) + ": shell_set_flag").c_str(),
              abi.shell_set_flag != nullptr);
  expect_true((std::string(label) + ": shell_query").c_str(),
              abi.shell_query != nullptr);
  expect_true((std::string(label) + ": gameplay_input_get_mouse_delta").c_str(),
              abi.gameplay_input_get_mouse_delta != nullptr);
  expect_true((std::string(label) + ": gameplay_input_get_pan").c_str(),
              abi.gameplay_input_get_pan != nullptr);
  expect_true((std::string(label) + ": gameplay_input_get_pad").c_str(),
              abi.gameplay_input_get_pad != nullptr);
  expect_true((std::string(label) + ": gameplay_input_set_locomotion").c_str(),
              abi.gameplay_input_set_locomotion != nullptr);
  expect_true((std::string(label) + ": gpu_particle_configure").c_str(),
              abi.gpu_particle_configure != nullptr);
  expect_true((std::string(label) + ": gpu_particle_set_emitting").c_str(),
              abi.gpu_particle_set_emitting != nullptr);
  expect_true((std::string(label) + ": gpu_particle_set_collision_box").c_str(),
              abi.gpu_particle_set_collision_box != nullptr);
  expect_true((std::string(label) + ": multimesh_configure").c_str(),
              abi.multimesh_configure != nullptr);
  expect_true((std::string(label) + ": multimesh_stamp").c_str(),
              abi.multimesh_stamp != nullptr);
  expect_true((std::string(label) + ": shell_peek_requests").c_str(),
              abi.shell_peek_requests != nullptr);
  expect_true((std::string(label) + ": shell_ack_request").c_str(),
              abi.shell_ack_request != nullptr);
  expect_true((std::string(label) + ": shell_request_action").c_str(),
              abi.shell_request_action != nullptr);
  expect_true((std::string(label) + ": hud_is_dynamic").c_str(),
              abi.hud_is_dynamic != nullptr);
  expect_true((std::string(label) + ": hud_set_bool").c_str(),
              abi.hud_set_bool != nullptr);
  expect_true((std::string(label) + ": hud_get_bool").c_str(),
              abi.hud_get_bool != nullptr);
  expect_true((std::string(label) + ": hud_set_int").c_str(),
              abi.hud_set_int != nullptr);
  expect_true((std::string(label) + ": hud_get_int").c_str(),
              abi.hud_get_int != nullptr);
  expect_true((std::string(label) + ": hud_set_float").c_str(),
              abi.hud_set_float != nullptr);
  expect_true((std::string(label) + ": hud_get_float").c_str(),
              abi.hud_get_float != nullptr);
  expect_true((std::string(label) + ": hud_set_string").c_str(),
              abi.hud_set_string != nullptr);
  expect_true((std::string(label) + ": hud_get_string").c_str(),
              abi.hud_get_string != nullptr);
  expect_true((std::string(label) + ": hud_set_image").c_str(),
              abi.hud_set_image != nullptr);
  expect_true((std::string(label) + ": hud_poll_callback").c_str(),
              abi.hud_poll_callback != nullptr);
}

std::filesystem::path sharedEngineCPath() {
#if defined(BLUNDER_ENGINE_C_SHARED_PATH)
  return std::filesystem::path(BLUNDER_ENGINE_C_SHARED_PATH);
#else
  return std::filesystem::path();
#endif
}

}  // namespace

int main() {
  BlunderNativeAbi process_abi{};
  blunder_native_abi_fill_from_process(&process_abi);
  expect_all_api_entries_non_null("process", process_abi);
  expect_true("process abi version callable",
              process_abi.engine_abi_version != nullptr &&
                  process_abi.engine_abi_version() == BLUNDER_ENGINE_C_ABI_VERSION);
  expect_true("abi version >= 25", BLUNDER_ENGINE_C_ABI_VERSION >= 25);

  Blunder::gameplayInputState().reset();
  float mx = 1.f;
  float my = 1.f;
  int jump = 1;
  expect_true("cabi move ok",
              blunder_gameplay_input_get_move(&mx, &my) == BLUNDER_ENGINE_OK);
  expect_true("cabi move idle", mx == 0.f && my == 0.f);
  expect_true("cabi jump ok",
              blunder_gameplay_input_was_jump_pressed(&jump) ==
                  BLUNDER_ENGINE_OK);
  expect_true("cabi jump idle", jump == 0);

  expect_true("cabi audio set bus volumes ok",
              blunder_audio_set_bus_volumes(0.65f, 0.45f, 0.55f, 0.75f, 0.85f) ==
                  BLUNDER_ENGINE_OK);
  float vm = 0.f, vmu = 0.f, vam = 0.f, vsfx = 0.f, vui = 0.f;
  expect_true("cabi audio get bus volumes ok",
              blunder_audio_get_bus_volumes(&vm, &vmu, &vam, &vsfx, &vui) ==
                  BLUNDER_ENGINE_OK);
  expect_true("cabi audio bus volume roundtrip",
              vm > 0.64f && vm < 0.66f && vmu > 0.44f && vmu < 0.46f &&
                  vam > 0.54f && vam < 0.56f && vsfx > 0.74f && vsfx < 0.76f &&
                  vui > 0.84f && vui < 0.86f);
  int placed = -1, layers = -1, zones = -1, active_zone = -1, playing = -1;
  auto query_audio_stats = [&]() {
    int rc = BLUNDER_ENGINE_ERROR;
    rc =
        blunder_audio_get_stats(&placed, &layers, &zones,
                                &active_zone, &playing);
    return rc;
  };
  Blunder::clearSceneAudioPreset();
  Blunder::resetSceneAudioAmbience();
  expect_true("cabi audio stats ok without preset",
              query_audio_stats() == BLUNDER_ENGINE_OK);
  expect_true("cabi audio stats zero layers and zones without preset",
              layers == 0 && zones == 0);
  Blunder::SceneAudioPreset test_audio{};
  expect_true(
      "cabi audio inline preset loads",
      Blunder::loadSceneAudioPresetFromText(
          "music_layers:\n  - \"music/L0.ogg\"\n  - \"music/L1.ogg\"\n"
          "music_zones:\n  - name: \"Z0\"\n    layer: 1\n"
          "    position: [0.0, 0.0, 0.0]\n    radius: 5.0\n",
          test_audio));
  Blunder::setSceneAudioPreset(test_audio);
  expect_true("cabi audio stats ok with preset",
              query_audio_stats() == BLUNDER_ENGINE_OK);
  expect_true("cabi audio music layers and zones reflect loaded preset",
              layers == 2 && zones == 1);
  Blunder::clearSceneAudioPreset();
  Blunder::resetSceneAudioAmbience();
  int particles_alive = -1, multimesh_active = -1, boxes = -1;
  expect_true("cabi particle stats ok",
              blunder_particles_get_stats(&particles_alive, &multimesh_active,
                                          &boxes) == BLUNDER_ENGINE_OK);
  expect_true("cabi particle stats non-negative",
              particles_alive >= 0 && multimesh_active >= 0 && boxes >= 0);
  char loc_buf[128]{};
  expect_true("cabi localization_tr ok",
              blunder_localization_tr("ui.new_game", loc_buf, sizeof(loc_buf)) ==
                  BLUNDER_ENGINE_OK);
  expect_true("cabi localization_tr resolves en",
              std::string(loc_buf) == "New Game");
  expect_true("cabi game_shell_show_subtitle ok",
              blunder_game_shell_show_subtitle("sub.game_saved", 2.0f) ==
                  BLUNDER_ENGINE_OK);
  uint32_t shell_req_mask = 0u;
  expect_true("cabi shell request action ok",
              blunder_shell_request_action(1u << 1) == BLUNDER_ENGINE_OK);
  expect_true("cabi shell peek requests ok",
              blunder_shell_peek_requests(&shell_req_mask) == BLUNDER_ENGINE_OK &&
                  (shell_req_mask & (1u << 1)) != 0u);
  expect_true("cabi shell ack request ok",
              blunder_shell_ack_request(1u << 1, 1) == BLUNDER_ENGINE_OK);
  expect_true("cabi shell peek cleared after ack",
              blunder_shell_peek_requests(&shell_req_mask) == BLUNDER_ENGINE_OK &&
                  (shell_req_mask & (1u << 1)) == 0u);

  {
    auto prev_logger = Blunder::g_runtime_global_context.m_logger_system;
    if (!Blunder::g_runtime_global_context.m_logger_system) {
      Blunder::g_runtime_global_context.m_logger_system =
          eastl::make_shared<Blunder::LogSystem>();
    }
    auto prev_scenes = Blunder::g_runtime_global_context.m_scene_system;
    auto scenes = eastl::make_shared<Blunder::SceneSystem>();
    Blunder::SceneInstance scene;
    scene.createEntity("Actor", Blunder::Vec3(0.0f),
                       glm::identity<Blunder::Quat>(), Blunder::Vec3(1.0f));
    scenes->setActiveInstance(&scene);
    Blunder::g_runtime_global_context.m_scene_system = scenes;

    expect_true("cabi world_content_show_label rejects Kid suffix fallback",
                blunder_world_content_show_label("ActorKid", "hi", 1.5f) ==
                    BLUNDER_ENGINE_ERROR);
    expect_true("cabi world_content_show_label accepts exact name",
                blunder_world_content_show_label("Actor", "hi", 1.5f) ==
                    BLUNDER_ENGINE_OK);

    scenes->setActiveInstance(nullptr);
    Blunder::g_runtime_global_context.m_scene_system = prev_scenes;
    Blunder::g_runtime_global_context.m_logger_system = prev_logger;
  }

  const std::filesystem::path dll_path = sharedEngineCPath();
  expect_true("shared dll path defined", !dll_path.empty());
  if (dll_path.empty()) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }

#ifdef _WIN32
  HMODULE module = ::LoadLibraryW(dll_path.wstring().c_str());
  expect_true("LoadLibrary SHARED blunder_engine_c", module != nullptr);
  if (module == nullptr) {
    std::fprintf(stderr, "expected at: %s\n", dll_path.string().c_str());
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
#else
  void* module = ::dlopen(dll_path.string().c_str(), RTLD_NOW);
  expect_true("dlopen SHARED blunder_engine_c", module != nullptr);
  if (module == nullptr) {
    std::fprintf(stderr, "expected at: %s\n", dll_path.string().c_str());
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
#endif

  BlunderNativeAbi module_abi{};
  const int fill_rc =
      blunder_native_abi_fill_from_module(&module_abi, module);
  expect_true("fill_from_module OK", fill_rc == BLUNDER_ENGINE_OK);
  expect_all_api_entries_non_null("module", module_abi);
  expect_true("module abi version callable",
              module_abi.engine_abi_version != nullptr &&
                  module_abi.engine_abi_version() == BLUNDER_ENGINE_C_ABI_VERSION);

#ifdef _WIN32
  ::FreeLibrary(module);
#else
  ::dlclose(module);
#endif

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
