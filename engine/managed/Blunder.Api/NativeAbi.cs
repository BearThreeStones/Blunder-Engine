using System.Runtime.InteropServices;

namespace Blunder;

/// <summary>
/// Managed mirror of native <c>BlunderNativeAbi</c> (C-ABI v25 function-pointer table).
/// Layout must match <c>engine_c_abi.h</c> field-for-field.
/// </summary>
[StructLayout(LayoutKind.Sequential)]
public unsafe struct BlunderNativeAbi
{
    public delegate* unmanaged[Cdecl]<int> engine_abi_version;
    public delegate* unmanaged[Cdecl]<ulong> object_create;
    public delegate* unmanaged[Cdecl]<ulong, int> object_destroy;
    public delegate* unmanaged[Cdecl]<ulong, int> object_is_valid;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, int, int> object_set_bool_property;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, int*, int> object_get_bool_property;
    public delegate* unmanaged[Cdecl]<ulong, byte*, ulong> object_add_behaviour;
    public delegate* unmanaged[Cdecl]<ulong, ulong, int> object_remove_behaviour;
    public delegate* unmanaged[Cdecl]<ulong, int> object_behaviour_count;
    public delegate* unmanaged[Cdecl]<ulong, int, ulong> object_behaviour_id_at;
    public delegate* unmanaged[Cdecl]<ulong, ulong, void*, int> object_set_behaviour_peer;
    public delegate* unmanaged[Cdecl]<ulong, ulong, void*> object_get_behaviour_peer;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, float, float, float, int>
        object_set_vec3_property;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, float*, float*, float*, int>
        object_get_vec3_property;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, float, float, float, float, int>
        object_set_quat_property;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, float*, float*, float*, float*, int>
        object_get_quat_property;
    public delegate* unmanaged[Cdecl]<byte*, void*, int> lifecycle_set_tick_hook;
    public delegate* unmanaged[Cdecl]<byte*, void*, int> lifecycle_set_ready_hook;
    public delegate* unmanaged[Cdecl]<int> lifecycle_clear_hooks;
    public delegate* unmanaged[Cdecl]<float*, float*, int> gameplay_input_get_move;
    public delegate* unmanaged[Cdecl]<int*, int> gameplay_input_was_jump_pressed;
    public delegate* unmanaged[Cdecl]<byte*, uint*, int> message_register;
    public delegate* unmanaged[Cdecl]<ulong, uint, BlunderMessageArg*, int, int> message_send;
    public delegate* unmanaged[Cdecl]<delegate* unmanaged[Cdecl]<void*, uint, BlunderMessageArg*, int, void>, int>
        message_set_hook;
    public delegate* unmanaged[Cdecl]<int> message_clear_hook;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int> animation_player_play;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float, int> animation_player_play_with_fade;
    public delegate* unmanaged[Cdecl]<ulong, int> animation_player_stop;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int> animation_player_set_slot;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int, int> animation_player_get_slot;
    public delegate* unmanaged[Cdecl]<ulong, float, int> animation_player_set_blend_weight;
    public delegate* unmanaged[Cdecl]<ulong, float*, int> animation_player_get_blend_weight;
    public delegate* unmanaged[Cdecl]<ulong, float, int> animation_player_set_time_scale;
    public delegate* unmanaged[Cdecl]<ulong, float*, int> animation_player_get_time_scale;
    public delegate* unmanaged[Cdecl]<ulong, int, int> animation_player_set_loop;
    public delegate* unmanaged[Cdecl]<ulong, float*, int>
        animation_player_get_playback_position;
    public delegate* unmanaged[Cdecl]<ulong, float*, int>
        animation_player_get_clip_length;
    public delegate* unmanaged[Cdecl]<ulong, delegate* unmanaged[Cdecl]<ulong, void*, void>, void*, int>
        animation_player_add_pose_applied_listener;
    public delegate* unmanaged[Cdecl]<ulong, int>
        animation_player_clear_pose_applied_listeners;
    public delegate* unmanaged[Cdecl]<ulong, int, int> animation_tree_set_active;
    public delegate* unmanaged[Cdecl]<ulong, int*, int> animation_tree_get_active;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int> animation_tree_travel;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int> animation_tree_start;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float, int>
        animation_tree_set_blend_space_scalar;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float*, int>
        animation_tree_get_blend_space_scalar;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int> animation_tree_request_one_shot;
    public delegate* unmanaged[Cdecl]<ulong, float, int> animation_tree_set_add2_weight;
    public delegate* unmanaged[Cdecl]<ulong, float*, int> animation_tree_get_add2_weight;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float, float, int>
        animation_tree_set_blend_space_2d_param;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float*, float*, int>
        animation_tree_get_blend_space_2d_param;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int> animation_tree_set_asset_guid;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int, int> animation_tree_get_asset_guid;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int, int>
        animation_tree_set_tree_param_bool;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int*, int>
        animation_tree_get_tree_param_bool;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float, int>
        animation_tree_set_tree_param_float;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float*, int>
        animation_tree_get_tree_param_float;
    public delegate* unmanaged[Cdecl]<ulong, int*, int> skeleton_modifier_count;
    public delegate* unmanaged[Cdecl]<ulong, int, int, int> skeleton_modifier_set_enabled;
    public delegate* unmanaged[Cdecl]<ulong, int, int*, int> skeleton_modifier_get_enabled;
    public delegate* unmanaged[Cdecl]<ulong, int, int, int> skeleton_modifier_move;
    public delegate* unmanaged[Cdecl]<ulong, int, float, int>
        skeleton_modifier_set_paper_mouth_open_amount;
    public delegate* unmanaged[Cdecl]<ulong, int, float*, int>
        skeleton_modifier_get_paper_mouth_open_amount;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int>
        skeleton_modifier_set_paper_mouth_bone_name;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int, int>
        skeleton_modifier_get_paper_mouth_bone_name;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int>
        skeleton_modifier_set_attach_bone_name;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int, int>
        skeleton_modifier_get_attach_bone_name;
    public delegate* unmanaged[Cdecl]<ulong, int, ulong, int>
        skeleton_modifier_set_attach_child_object_id;
    public delegate* unmanaged[Cdecl]<ulong, int, ulong*, int>
        skeleton_modifier_get_attach_child_object_id;
    public delegate* unmanaged[Cdecl]<ulong, int, float, float, float, int>
        skeleton_modifier_set_look_at_target;
    public delegate* unmanaged[Cdecl]<ulong, int, float*, float*, float*, int>
        skeleton_modifier_get_look_at_target;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int>
        skeleton_modifier_set_look_at_bone_name;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int, int>
        skeleton_modifier_get_look_at_bone_name;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int*, int>
        animation_player_get_method_key_count;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int, byte*, int, float*, int>
        animation_player_get_method_key;
    public delegate* unmanaged[Cdecl]<ulong> sync_group_create;
    public delegate* unmanaged[Cdecl]<ulong, int> sync_group_destroy;
    public delegate* unmanaged[Cdecl]<ulong, ulong, int> sync_group_join;
    public delegate* unmanaged[Cdecl]<ulong, ulong, int> sync_group_leave;
    public delegate* unmanaged[Cdecl]<ulong, BlunderSyncGroupFireInstruction*, int, int>
        sync_group_fire;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int> sync_group_fire_same_name;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float, int>
        sync_group_fire_same_name_seek;
    public delegate* unmanaged[Cdecl]<int, int> cine_enter;
    public delegate* unmanaged[Cdecl]<int> cine_end;
    public delegate* unmanaged[Cdecl]<int*, int> cine_is_in_cine;
    public delegate* unmanaged[Cdecl]<int*, int> cine_is_gameplay_input_suppressed;
    public delegate* unmanaged[Cdecl]<int, byte*, byte*, int> log;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int> animation_tree_play;
    public delegate* unmanaged[Cdecl]<BlunderPhysicsRay*, BlunderPhysicsHit*, int> physics_raycast;
    public delegate* unmanaged[Cdecl]<BlunderPhysicsSweep*, BlunderPhysicsHit*, int>
        physics_shapecast;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int> object_add_group;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int> object_remove_group;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int*, int> object_is_in_group;
    public delegate* unmanaged[Cdecl]<ulong, int> object_group_count;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int, int> object_group_at;
    public delegate* unmanaged[Cdecl]<byte*, ulong*, int, int*, int> find_objects_in_group;
    public delegate* unmanaged[Cdecl]<ulong, int*, int> object_has_character_controller;
    public delegate* unmanaged[Cdecl]<ulong, int> character_controller_move_and_slide;
    public delegate* unmanaged[Cdecl]<ulong, float, float, float, int>
        character_controller_set_velocity;
    public delegate* unmanaged[Cdecl]<ulong, float*, float*, float*, int>
        character_controller_get_velocity;
    public delegate* unmanaged[Cdecl]<ulong, int*, int> character_controller_is_on_floor;
    public delegate* unmanaged[Cdecl]<ulong, int*, int> character_controller_is_on_wall;
    public delegate* unmanaged[Cdecl]<ulong, int*, int> character_controller_is_on_ceiling;
    public delegate* unmanaged[Cdecl]<byte*, ulong*, int> scene_find_object;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int, int> object_get_name;
    public delegate* unmanaged[Cdecl]<ulong, ulong*, int> object_get_parent;
    public delegate* unmanaged[Cdecl]<ulong, int> object_child_count;
    public delegate* unmanaged[Cdecl]<ulong, int, ulong*, int> object_child_at;
    public delegate* unmanaged[Cdecl]<ulong, float*, float*, float*, int>
        object_get_world_position;
    public delegate* unmanaged[Cdecl]<float, float, float, float, float, float, float, float, float, float, float, float, int>
        debug_draw_line;
    public delegate* unmanaged[Cdecl]<float, float, float, float, float, float, float, float, float, float, float, float, int>
        debug_draw_ray;
    public delegate* unmanaged[Cdecl]<float, float, float, float, float, float, float, float, float, float, float, float, int>
        debug_draw_arrow;
    public delegate* unmanaged[Cdecl]<float, float, float, float, float, float, float, float, float, float, float, float, int>
        debug_draw_wire_box;
    public delegate* unmanaged[Cdecl]<float, float, float, float, float, float, float, float, float, float, int>
        debug_draw_wire_sphere;
    public delegate* unmanaged[Cdecl]<float, float, float, float, float, float, float, float, float, float, float, float, float, int>
        debug_draw_wire_capsule;
    public delegate* unmanaged[Cdecl]<float, float, float, float, float, float, float, float, float, float, int>
        debug_draw_cross;
    public delegate* unmanaged[Cdecl]<int, int> debug_draw_set_ingame_enabled;
    public delegate* unmanaged[Cdecl]<int*, int> debug_draw_get_ingame_enabled;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int>
        skeleton_modifier_set_spring_bone_root_bone_name;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int, int>
        skeleton_modifier_get_spring_bone_root_bone_name;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int>
        skeleton_modifier_set_spring_bone_end_bone_name;
    public delegate* unmanaged[Cdecl]<ulong, int, byte*, int, int>
        skeleton_modifier_get_spring_bone_end_bone_name;
    public delegate* unmanaged[Cdecl]<ulong, int, float, int>
        skeleton_modifier_set_spring_bone_stiffness;
    public delegate* unmanaged[Cdecl]<ulong, int, float*, int>
        skeleton_modifier_get_spring_bone_stiffness;
    public delegate* unmanaged[Cdecl]<ulong, int, float, int>
        skeleton_modifier_set_spring_bone_drag;
    public delegate* unmanaged[Cdecl]<ulong, int, float*, int>
        skeleton_modifier_get_spring_bone_drag;
    public delegate* unmanaged[Cdecl]<ulong, int, float, float, float, int>
        skeleton_modifier_set_spring_bone_gravity;
    public delegate* unmanaged[Cdecl]<ulong, int, float*, float*, float*, int>
        skeleton_modifier_get_spring_bone_gravity;
    public delegate* unmanaged[Cdecl]<ulong, int, float, int>
        skeleton_modifier_set_spring_bone_end_length;
    public delegate* unmanaged[Cdecl]<ulong, int, float*, int>
        skeleton_modifier_get_spring_bone_end_length;
    public delegate* unmanaged[Cdecl]<ulong, float, float, float, int> object_set_world_position;
    public delegate* unmanaged[Cdecl]<ulong, float, float, float, int, float, float, float, int>
        camera_set_view;
    public delegate* unmanaged[Cdecl]<ulong, int, int, float, float, float, float, float, int, float*, int>
        line3d_set;
    public delegate* unmanaged[Cdecl]<byte*, float, float, float, float, float, float, float, float, float, float, ulong*, int>
        scene_create_object;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float, float, int> label3d_show;
    public delegate* unmanaged[Cdecl]<ulong, float, float, float, int>
        character_controller_move_displacement;
    public delegate* unmanaged[Cdecl]<int*, int*, float*, int> game_shell_get_state;
    public delegate* unmanaged[Cdecl]<int, float, int> game_shell_command;
    public delegate* unmanaged[Cdecl]<ulong, float, int> animation_tree_set_time_seek_request;
    public delegate* unmanaged[Cdecl]<ulong, float*, int> animation_tree_get_time_seek_request;
    public delegate* unmanaged[Cdecl]<ulong, int, int> animation_tree_set_time_seek_explicit_elapse;
    public delegate* unmanaged[Cdecl]<ulong, int*, int> animation_tree_get_time_seek_explicit_elapse;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, byte*, int> animation_tree_set_blend2_clips;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float, int> animation_tree_set_blend2_amount;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float*, int> animation_tree_get_blend2_amount;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int, int>
        animation_tree_set_blend2_bone_filter_enabled;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, int>
        animation_tree_add_blend2_bone_filter_bone;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int> animation_tree_clear_blend2_bone_filter;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, float, int>
        animation_tree_add_blend_space_point;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, float, float, int>
        animation_tree_add_blend_space_2d_point;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, int> animation_tree_set_state_clip;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, int> animation_tree_set_state_blend_space;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, int>
        animation_tree_set_state_blend_space_2d;
    public delegate* unmanaged[Cdecl]<ulong, byte*, byte*, int> animation_tree_set_state_blend2;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int, int> animation_tree_get_current_state;
    public delegate* unmanaged[Cdecl]<ulong, byte*, int*, int> skeleton_modifier_add;
    public delegate* unmanaged[Cdecl]<BlunderWalkDrive*, int> walk_submit;
    public delegate* unmanaged[Cdecl]<ulong, int, float*, int> line3d_path_length;
    public delegate* unmanaged[Cdecl]<float, float, float, float, float, int>
        audio_set_bus_volumes;
    public delegate* unmanaged[Cdecl]<float*, float*, float*, float*, float*, int>
        audio_get_bus_volumes;
    public delegate* unmanaged[Cdecl]<int*, int*, int*, int*, int*, int>
        audio_get_stats;
    public delegate* unmanaged[Cdecl]<int*, int*, int*, int>
        particles_get_stats;
    public delegate* unmanaged[Cdecl]<int, int*, int>
        world_content_get_item_state;
    public delegate* unmanaged[Cdecl]<int, int, int>
        world_content_set_item_state;
    public delegate* unmanaged[Cdecl]<int*, int>
        world_content_get_gate_opened;
    public delegate* unmanaged[Cdecl]<int, int>
        world_content_set_gate_opened;
    public delegate* unmanaged[Cdecl]<byte*, byte*, float, int>
        world_content_show_label;
    public delegate* unmanaged[Cdecl]<byte*, float, int>
        game_shell_show_subtitle;
    public delegate* unmanaged[Cdecl]<byte*, byte*, int, int>
        localization_tr;
    public delegate* unmanaged[Cdecl]<delegate* unmanaged[Cdecl]<float, void>, int>
        flow_set_hook;
    public delegate* unmanaged[Cdecl]<int*, int> shell_active;
    public delegate* unmanaged[Cdecl]<int*, int> shell_get_screen;
    public delegate* unmanaged[Cdecl]<int, int> shell_set_screen;
    public delegate* unmanaged[Cdecl]<float, int> shell_set_fade;
    public delegate* unmanaged[Cdecl]<byte*, int> shell_set_body;
    public delegate* unmanaged[Cdecl]<int, int> shell_set_hold;
    public delegate* unmanaged[Cdecl]<int, int> shell_set_ending;
    public delegate* unmanaged[Cdecl]<byte*, float, int> shell_set_subtitle;
    public delegate* unmanaged[Cdecl]<int*, int> shell_take_command;
    public delegate* unmanaged[Cdecl]<byte*, int> shell_set_quit_label;
    public delegate* unmanaged[Cdecl]<byte*, int, int> shell_prefs_line;
    public delegate* unmanaged[Cdecl]<int> shell_quit;
    public delegate* unmanaged[Cdecl]<int, int> play_set_paused;
    public delegate* unmanaged[Cdecl]<byte*, int, float, float, float, int, int, int>
        audio_play;
    public delegate* unmanaged[Cdecl]<int, int, int> shell_set_flag;
    public delegate* unmanaged[Cdecl]<int, int*, float*, int> shell_query;
    public delegate* unmanaged[Cdecl]<float*, float*, int> gameplay_input_get_mouse_delta;
    public delegate* unmanaged[Cdecl]<float*, float*, int> gameplay_input_get_pan;
    public delegate* unmanaged[Cdecl]<float*, float*, int*, int> gameplay_input_get_pad;
    public delegate* unmanaged[Cdecl]<float, float, float, float, int, int> gameplay_input_set_locomotion;
    public delegate* unmanaged[Cdecl]<ulong, float*, float*, float*, int*, float*, float*, float*, int> camera_get_view;
    public delegate* unmanaged[Cdecl]<ulong, float*, int*, byte*, int, byte*, int, byte*, int, int> camera_get_follow;
    public delegate* unmanaged[Cdecl]<ulong, float*, int*, byte*, int, byte*, int, byte*, int, byte*, int, int> tether_get_config;
    public delegate* unmanaged[Cdecl]<ulong*, int> gameplay_input_get_frame_id;
    public delegate* unmanaged[Cdecl]<float*, byte*, int, int> gameplay_input_get_settings;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float*, float*, int> object_get_bone_world_transform;
    public delegate* unmanaged[Cdecl]<byte*, int, float*, int> camera_cycle_debug_override;
    public delegate* unmanaged[Cdecl]<int*, byte*, int, float*, int> camera_get_debug_override;
    public delegate* unmanaged[Cdecl]<byte*, int, int> shell_play_video;
    public delegate* unmanaged[Cdecl]<int> shell_stop_video;
    public delegate* unmanaged[Cdecl]<int, int, byte*, float, float, float, float, int> shell_set_world_prompt;
    public delegate* unmanaged[Cdecl]<ulong, byte*, float*, float*, int> object_get_bone_world_rest_transform;
    public delegate* unmanaged[Cdecl]<int, int*, int*, int> gameplay_input_is_key_down;
    public delegate* unmanaged[Cdecl]<byte*, int, int> shell_save_directory;
    public delegate* unmanaged[Cdecl]<ulong, int, float, float, float, float, float, int>
        gpu_particle_configure;
    public delegate* unmanaged[Cdecl]<ulong, int, float, int>
        gpu_particle_set_emitting;
    public delegate* unmanaged[Cdecl]<ulong, float, float, float, float, float, float, int>
        gpu_particle_set_collision_box;
    public delegate* unmanaged[Cdecl]<ulong, int, float, float, int>
        multimesh_configure;
    public delegate* unmanaged[Cdecl]<ulong, float, float, float, float, float, int>
        multimesh_stamp;
    public delegate* unmanaged[Cdecl]<uint*, int>
        shell_peek_requests;
    public delegate* unmanaged[Cdecl]<uint, int, int>
        shell_ack_request;
    public delegate* unmanaged[Cdecl]<uint, int>
        shell_request_action;
    public delegate* unmanaged[Cdecl]<int*, int>
        hud_is_dynamic;
    public delegate* unmanaged[Cdecl]<byte*, int, int>
        hud_set_bool;
    public delegate* unmanaged[Cdecl]<byte*, int*, int>
        hud_get_bool;
    public delegate* unmanaged[Cdecl]<byte*, int, int>
        hud_set_int;
    public delegate* unmanaged[Cdecl]<byte*, int*, int>
        hud_get_int;
    public delegate* unmanaged[Cdecl]<byte*, float, int>
        hud_set_float;
    public delegate* unmanaged[Cdecl]<byte*, float*, int>
        hud_get_float;
    public delegate* unmanaged[Cdecl]<byte*, byte*, int>
        hud_set_string;
    public delegate* unmanaged[Cdecl]<byte*, byte*, int, int>
        hud_get_string;
    public delegate* unmanaged[Cdecl]<byte*, byte*, int>
        hud_set_image;
    public delegate* unmanaged[Cdecl]<byte*, int, byte*, int, int*, int>
        hud_poll_callback;
    public delegate* unmanaged[Cdecl]<byte*, void*, int>
        lifecycle_set_destroy_hook;
}

/// <summary>
/// Managed mirror of native <c>BlunderWalkDrive</c> (C-ABI v25).
/// Layout must match <c>engine_c_abi.h</c> field-for-field.
/// </summary>
[StructLayout(LayoutKind.Sequential)]
public struct BlunderWalkDrive
{
    public float follower_cap;
    public float accel;
    public float turn_angle;
    public float turn_full;
    public float walk_match;
    public float run_factor;
    public float move_gate;
    public float tether_max;
    public float sag_gone;
    public float spring_power;
    public float leader_walk;
    public float pull_start;
    public float pull_full;
    public float leader_pull_cap;
    public float slide_cap;
    public float pull_back_past;
    public float yank_fall;
    public float catch_up_distance;
    public float catch_up_ramp;
    public float camera_close;
    public float camera_far;
    public float camera_zoom_near;
    public float camera_tether_max;
    public int pose;
    public int ice;
    public float stick_x;
    public float stick_y;
    public int use_stick;
    public float stamina;
    public int fallen;
    public int use_stamina;
}

/// <summary>
/// Managed mirror of native <c>BlunderSyncGroupFireInstruction</c>.
/// </summary>
[StructLayout(LayoutKind.Sequential)]
public unsafe struct BlunderSyncGroupFireInstruction
{
    public ulong player_object_id;
    public byte* clip_name;
    public float seek_seconds;
    public byte has_seek;
    public byte _padding0;
    public byte _padding1;
    public byte _padding2;
}

[StructLayout(LayoutKind.Sequential)]
public struct BlunderPhysicsRay
{
    public float ox;
    public float oy;
    public float oz;
    public float dx;
    public float dy;
    public float dz;
    public float max_distance;
    public uint mask;
    public int collide_with_areas;
}

[StructLayout(LayoutKind.Sequential)]
public struct BlunderPhysicsSweep
{
    public int shape;
    public float ox;
    public float oy;
    public float oz;
    public float qx;
    public float qy;
    public float qz;
    public float qw;
    public float hx;
    public float hy;
    public float hz;
    public float sphere_radius;
    public float capsule_radius;
    public float capsule_half_height;
    public float dx;
    public float dy;
    public float dz;
    public float max_distance;
    public uint mask;
    public int collide_with_areas;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct BlunderPhysicsHit
{
    public ulong object_id;
    public float distance;
    public float point_x;
    public float point_y;
    public float point_z;
    public float normal_x;
    public float normal_y;
    public float normal_z;
    public int hit;
    public int is_area;
    public fixed byte groups[256];
}
