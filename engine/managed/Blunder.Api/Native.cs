using System.Runtime.InteropServices;
using System.Text;

namespace Blunder;

/// <summary>
/// Managed C-ABI surface. Calls go through a native-registered
/// <see cref="BlunderNativeAbi"/> table — never process-default
/// <c>DllImport("blunder_engine_c")</c> (avoids a second ObjectDB image).
/// </summary>
internal static unsafe class Native
{
    public const int Ok = 0;
    public const int Error = 1;
    public const int AbiVersion = 24;

    static BlunderNativeAbi s_abi;
    static bool s_registered;

    internal static bool IsRegistered => s_registered;

    /// <summary>
    /// Stores a complete non-null C-ABI table for subsequent Native calls.
    /// </summary>
    internal static void Register(in BlunderNativeAbi abi)
    {
        if (abi.engine_abi_version == null)
        {
            throw new ArgumentException(
                "BlunderNativeAbi is incomplete: engine_abi_version must be non-null.",
                nameof(abi));
        }

        int version = abi.engine_abi_version();
        if (version < AbiVersion)
        {
            throw new ArgumentException(
                "BlunderNativeAbi version " + version + " is older than " + AbiVersion + ".",
                nameof(abi));
        }

        if (!IsComplete(in abi))
        {
            throw new ArgumentException(
                "BlunderNativeAbi is incomplete: every entry point must be non-null.",
                nameof(abi));
        }

        s_abi = abi;
        s_registered = true;
        Message.InvalidateCache();
    }

    /// <summary>Test seam: drop registration so "call before register" can be asserted.</summary>
    internal static void ClearRegistrationForTests()
    {
        s_abi = default;
        s_registered = false;
        Message.InvalidateCache();
    }

    static bool IsComplete(in BlunderNativeAbi abi) =>
        abi.engine_abi_version != null &&
        abi.object_create != null &&
        abi.object_destroy != null &&
        abi.object_is_valid != null &&
        abi.object_set_bool_property != null &&
        abi.object_get_bool_property != null &&
        abi.object_add_behaviour != null &&
        abi.object_remove_behaviour != null &&
        abi.object_behaviour_count != null &&
        abi.object_behaviour_id_at != null &&
        abi.object_set_behaviour_peer != null &&
        abi.object_get_behaviour_peer != null &&
        abi.object_set_vec3_property != null &&
        abi.object_get_vec3_property != null &&
        abi.object_set_quat_property != null &&
        abi.object_get_quat_property != null &&
        abi.lifecycle_set_tick_hook != null &&
        abi.lifecycle_set_ready_hook != null &&
        abi.lifecycle_clear_hooks != null &&
        abi.gameplay_input_get_move != null &&
        abi.gameplay_input_was_jump_pressed != null &&
        abi.message_register != null &&
        abi.message_send != null &&
        abi.message_set_hook != null &&
        abi.message_clear_hook != null &&
        abi.animation_player_play != null &&
        abi.animation_player_play_with_fade != null &&
        abi.animation_player_stop != null &&
        abi.animation_player_set_slot != null &&
        abi.animation_player_get_slot != null &&
        abi.animation_player_set_blend_weight != null &&
        abi.animation_player_get_blend_weight != null &&
        abi.animation_player_set_time_scale != null &&
        abi.animation_player_get_time_scale != null &&
        abi.animation_player_set_loop != null &&
        abi.animation_player_get_playback_position != null &&
        abi.animation_player_get_clip_length != null &&
        abi.animation_player_add_pose_applied_listener != null &&
        abi.animation_player_clear_pose_applied_listeners != null &&
        abi.animation_tree_set_active != null &&
        abi.animation_tree_get_active != null &&
        abi.animation_tree_travel != null &&
        abi.animation_tree_start != null &&
        abi.animation_tree_set_blend_space_scalar != null &&
        abi.animation_tree_get_blend_space_scalar != null &&
        abi.animation_tree_request_one_shot != null &&
        abi.animation_tree_set_add2_weight != null &&
        abi.animation_tree_get_add2_weight != null &&
        abi.animation_tree_set_blend_space_2d_param != null &&
        abi.animation_tree_get_blend_space_2d_param != null &&
        abi.animation_tree_set_asset_guid != null &&
        abi.animation_tree_get_asset_guid != null &&
        abi.animation_tree_set_tree_param_bool != null &&
        abi.animation_tree_get_tree_param_bool != null &&
        abi.animation_tree_set_tree_param_float != null &&
        abi.animation_tree_get_tree_param_float != null &&
        abi.skeleton_modifier_count != null &&
        abi.skeleton_modifier_set_enabled != null &&
        abi.skeleton_modifier_get_enabled != null &&
        abi.skeleton_modifier_move != null &&
        abi.skeleton_modifier_set_paper_mouth_open_amount != null &&
        abi.skeleton_modifier_get_paper_mouth_open_amount != null &&
        abi.skeleton_modifier_set_paper_mouth_bone_name != null &&
        abi.skeleton_modifier_get_paper_mouth_bone_name != null &&
        abi.skeleton_modifier_set_attach_bone_name != null &&
        abi.skeleton_modifier_get_attach_bone_name != null &&
        abi.skeleton_modifier_set_attach_child_object_id != null &&
        abi.skeleton_modifier_get_attach_child_object_id != null &&
        abi.skeleton_modifier_set_look_at_target != null &&
        abi.skeleton_modifier_get_look_at_target != null &&
        abi.skeleton_modifier_set_look_at_bone_name != null &&
        abi.skeleton_modifier_get_look_at_bone_name != null &&
        abi.animation_player_get_method_key_count != null &&
        abi.animation_player_get_method_key != null &&
        abi.sync_group_create != null &&
        abi.sync_group_destroy != null &&
        abi.sync_group_join != null &&
        abi.sync_group_leave != null &&
        abi.sync_group_fire != null &&
        abi.sync_group_fire_same_name != null &&
        abi.sync_group_fire_same_name_seek != null &&
        abi.cine_enter != null &&
        abi.cine_end != null &&
        abi.cine_is_in_cine != null &&
        abi.cine_is_gameplay_input_suppressed != null &&
        abi.log != null &&
        abi.animation_tree_play != null &&
        abi.physics_raycast != null &&
        abi.physics_shapecast != null &&
        abi.object_add_group != null &&
        abi.object_remove_group != null &&
        abi.object_is_in_group != null &&
        abi.object_group_count != null &&
        abi.object_group_at != null &&
        abi.find_objects_in_group != null &&
        abi.object_has_character_controller != null &&
        abi.character_controller_move_and_slide != null &&
        abi.character_controller_set_velocity != null &&
        abi.character_controller_get_velocity != null &&
        abi.character_controller_is_on_floor != null &&
        abi.character_controller_is_on_wall != null &&
        abi.character_controller_is_on_ceiling != null &&
        abi.scene_find_object != null &&
        abi.object_get_name != null &&
        abi.object_get_parent != null &&
        abi.object_child_count != null &&
        abi.object_child_at != null &&
        abi.object_get_world_position != null &&
        abi.debug_draw_line != null &&
        abi.debug_draw_ray != null &&
        abi.debug_draw_arrow != null &&
        abi.debug_draw_wire_box != null &&
        abi.debug_draw_wire_sphere != null &&
        abi.debug_draw_wire_capsule != null &&
        abi.debug_draw_cross != null &&
        abi.debug_draw_set_ingame_enabled != null &&
        abi.debug_draw_get_ingame_enabled != null &&
        abi.skeleton_modifier_set_spring_bone_root_bone_name != null &&
        abi.skeleton_modifier_get_spring_bone_root_bone_name != null &&
        abi.skeleton_modifier_set_spring_bone_end_bone_name != null &&
        abi.skeleton_modifier_get_spring_bone_end_bone_name != null &&
        abi.skeleton_modifier_set_spring_bone_stiffness != null &&
        abi.skeleton_modifier_get_spring_bone_stiffness != null &&
        abi.skeleton_modifier_set_spring_bone_drag != null &&
        abi.skeleton_modifier_get_spring_bone_drag != null &&
        abi.skeleton_modifier_set_spring_bone_gravity != null &&
        abi.skeleton_modifier_get_spring_bone_gravity != null &&
        abi.skeleton_modifier_set_spring_bone_end_length != null &&
        abi.skeleton_modifier_get_spring_bone_end_length != null &&
        abi.object_set_world_position != null &&
        abi.camera_set_view != null &&
        abi.line3d_set != null &&
        abi.scene_create_object != null &&
        abi.label3d_show != null &&
        abi.character_controller_move_displacement != null &&
        abi.game_shell_get_state != null &&
        abi.game_shell_command != null &&
        abi.animation_tree_set_time_seek_request != null &&
        abi.animation_tree_get_time_seek_request != null &&
        abi.animation_tree_set_time_seek_explicit_elapse != null &&
        abi.animation_tree_get_time_seek_explicit_elapse != null &&
        abi.animation_tree_set_blend2_clips != null &&
        abi.animation_tree_set_blend2_amount != null &&
        abi.animation_tree_get_blend2_amount != null &&
        abi.animation_tree_set_blend2_bone_filter_enabled != null &&
        abi.animation_tree_add_blend2_bone_filter_bone != null &&
        abi.animation_tree_clear_blend2_bone_filter != null &&
        abi.animation_tree_add_blend_space_point != null &&
        abi.animation_tree_add_blend_space_2d_point != null &&
        abi.animation_tree_set_state_clip != null &&
        abi.animation_tree_set_state_blend_space != null &&
        abi.animation_tree_set_state_blend_space_2d != null &&
        abi.animation_tree_set_state_blend2 != null &&
        abi.animation_tree_get_current_state != null &&
        abi.skeleton_modifier_add != null &&
        abi.walk_submit != null &&
        abi.line3d_path_length != null &&
        abi.audio_set_bus_volumes != null &&
        abi.audio_get_bus_volumes != null &&
        abi.audio_get_dogwalk_stats != null &&
        abi.particles_get_stats != null &&
        abi.world_content_get_item_state != null &&
        abi.world_content_set_item_state != null &&
        abi.world_content_get_gate_opened != null &&
        abi.world_content_set_gate_opened != null &&
        abi.world_content_show_label != null &&
        abi.game_shell_show_subtitle != null &&
        abi.localization_tr != null &&
        abi.flow_set_hook != null &&
        abi.shell_active != null &&
        abi.shell_get_screen != null &&
        abi.shell_set_screen != null &&
        abi.shell_set_fade != null &&
        abi.shell_set_body != null &&
        abi.shell_set_hold != null &&
        abi.shell_set_ending != null &&
        abi.shell_set_subtitle != null &&
        abi.shell_take_command != null &&
        abi.shell_set_quit_label != null &&
        abi.shell_prefs_line != null &&
        abi.shell_quit != null &&
        abi.play_set_paused != null &&
        abi.audio_play != null &&
        abi.shell_set_flag != null &&
        abi.shell_query != null &&
        abi.gameplay_input_get_mouse_delta != null &&
        abi.gameplay_input_get_pan != null &&
        abi.gameplay_input_get_pad != null &&
        abi.gameplay_input_set_locomotion != null &&
        abi.camera_get_view != null &&
        abi.camera_get_follow != null &&
        abi.leash_get_config != null &&
        abi.gameplay_input_get_frame_id != null &&
        abi.gameplay_input_get_settings != null &&
        abi.object_get_bone_world_transform != null &&
        abi.camera_cycle_debug_override != null &&
        abi.camera_get_debug_override != null &&
        abi.shell_play_video != null &&
        abi.shell_stop_video != null &&
        abi.shell_set_world_prompt != null &&
        abi.object_get_bone_world_rest_transform != null &&
        abi.gameplay_input_is_key_down != null &&
        abi.shell_save_directory != null &&
        abi.gpu_particle_configure != null &&
        abi.gpu_particle_set_emitting != null &&
        abi.gpu_particle_set_collision_box != null &&
        abi.multimesh_configure != null &&
        abi.multimesh_stamp != null &&
        abi.shell_peek_requests != null &&
        abi.shell_ack_request != null &&
        abi.shell_request_action != null &&
        abi.hud_is_dynamic != null &&
        abi.hud_set_bool != null &&
        abi.hud_get_bool != null &&
        abi.hud_set_int != null &&
        abi.hud_get_int != null &&
        abi.hud_set_float != null &&
        abi.hud_get_float != null &&
        abi.hud_set_string != null &&
        abi.hud_get_string != null &&
        abi.hud_set_image != null &&
        abi.hud_poll_callback != null &&
        abi.lifecycle_set_destroy_hook != null;

    static void EnsureRegistered()
    {
        if (!s_registered)
        {
            throw new InvalidOperationException(
                "Blunder.Api Native ABI is not registered. " +
                "DotNetHost must call ScriptHost RegisterNativeAbi before managed C-ABI use.");
        }
    }

    public static int blunder_engine_abi_version()
    {
        EnsureRegistered();
        return s_abi.engine_abi_version();
    }

    public static ulong blunder_object_create()
    {
        EnsureRegistered();
        return s_abi.object_create();
    }

    public static int blunder_object_destroy(ulong id)
    {
        EnsureRegistered();
        return s_abi.object_destroy(id);
    }

    public static int blunder_object_is_valid(ulong id)
    {
        EnsureRegistered();
        return s_abi.object_is_valid(id);
    }

    public static int blunder_object_set_bool_property(
        ulong id, string className, string propertyName, int value)
    {
        EnsureRegistered();
        byte[] classUtf8 = ToUtf8(className);
        byte[] propUtf8 = ToUtf8(propertyName);
        fixed (byte* classPtr = classUtf8)
        fixed (byte* propPtr = propUtf8)
        {
            return s_abi.object_set_bool_property(id, classPtr, propPtr, value);
        }
    }

    public static int blunder_object_get_bool_property(
        ulong id, string className, string propertyName, out int outValue)
    {
        EnsureRegistered();
        outValue = 0;
        byte[] classUtf8 = ToUtf8(className);
        byte[] propUtf8 = ToUtf8(propertyName);
        int value = 0;
        int rc;
        fixed (byte* classPtr = classUtf8)
        fixed (byte* propPtr = propUtf8)
        {
            rc = s_abi.object_get_bool_property(id, classPtr, propPtr, &value);
        }

        outValue = value;
        return rc;
    }

    public static ulong blunder_object_add_behaviour(ulong id, string typeName)
    {
        EnsureRegistered();
        byte[] typeUtf8 = ToUtf8(typeName);
        fixed (byte* typePtr = typeUtf8)
        {
            return s_abi.object_add_behaviour(id, typePtr);
        }
    }

    public static int blunder_object_remove_behaviour(ulong id, ulong behaviourId)
    {
        EnsureRegistered();
        return s_abi.object_remove_behaviour(id, behaviourId);
    }

    public static int blunder_object_behaviour_count(ulong id)
    {
        EnsureRegistered();
        return s_abi.object_behaviour_count(id);
    }

    public static ulong blunder_object_behaviour_id_at(ulong id, int index)
    {
        EnsureRegistered();
        return s_abi.object_behaviour_id_at(id, index);
    }

    public static int blunder_object_set_behaviour_peer(
        ulong id, ulong behaviourId, IntPtr peer)
    {
        EnsureRegistered();
        return s_abi.object_set_behaviour_peer(id, behaviourId, peer.ToPointer());
    }

    public static IntPtr blunder_object_get_behaviour_peer(ulong id, ulong behaviourId)
    {
        EnsureRegistered();
        return (IntPtr)s_abi.object_get_behaviour_peer(id, behaviourId);
    }

    public static int blunder_object_set_vec3_property(
        ulong id, string className, string propertyName, float x, float y, float z)
    {
        EnsureRegistered();
        byte[] classUtf8 = ToUtf8(className);
        byte[] propUtf8 = ToUtf8(propertyName);
        fixed (byte* classPtr = classUtf8)
        fixed (byte* propPtr = propUtf8)
        {
            return s_abi.object_set_vec3_property(id, classPtr, propPtr, x, y, z);
        }
    }

    public static int blunder_object_get_vec3_property(
        ulong id,
        string className,
        string propertyName,
        out float x,
        out float y,
        out float z)
    {
        EnsureRegistered();
        x = 0;
        y = 0;
        z = 0;
        byte[] classUtf8 = ToUtf8(className);
        byte[] propUtf8 = ToUtf8(propertyName);
        float ox = 0, oy = 0, oz = 0;
        int rc;
        fixed (byte* classPtr = classUtf8)
        fixed (byte* propPtr = propUtf8)
        {
            rc = s_abi.object_get_vec3_property(id, classPtr, propPtr, &ox, &oy, &oz);
        }

        x = ox;
        y = oy;
        z = oz;
        return rc;
    }

    public static int blunder_object_set_quat_property(
        ulong id,
        string className,
        string propertyName,
        float x,
        float y,
        float z,
        float w)
    {
        EnsureRegistered();
        byte[] classUtf8 = ToUtf8(className);
        byte[] propUtf8 = ToUtf8(propertyName);
        fixed (byte* classPtr = classUtf8)
        fixed (byte* propPtr = propUtf8)
        {
            return s_abi.object_set_quat_property(
                id, classPtr, propPtr, x, y, z, w);
        }
    }

    public static int blunder_object_get_quat_property(
        ulong id,
        string className,
        string propertyName,
        out float x,
        out float y,
        out float z,
        out float w)
    {
        EnsureRegistered();
        x = 0;
        y = 0;
        z = 0;
        w = 0;
        byte[] classUtf8 = ToUtf8(className);
        byte[] propUtf8 = ToUtf8(propertyName);
        float ox = 0, oy = 0, oz = 0, ow = 0;
        int rc;
        fixed (byte* classPtr = classUtf8)
        fixed (byte* propPtr = propUtf8)
        {
            rc = s_abi.object_get_quat_property(
                id, classPtr, propPtr, &ox, &oy, &oz, &ow);
        }

        x = ox;
        y = oy;
        z = oz;
        w = ow;
        return rc;
    }

    public static int blunder_lifecycle_set_tick_hook(string className, IntPtr hook)
    {
        EnsureRegistered();
        byte[] classUtf8 = ToUtf8(className);
        fixed (byte* classPtr = classUtf8)
        {
            return s_abi.lifecycle_set_tick_hook(classPtr, hook.ToPointer());
        }
    }

    public static int blunder_lifecycle_set_ready_hook(string className, IntPtr hook)
    {
        EnsureRegistered();
        byte[] classUtf8 = ToUtf8(className);
        fixed (byte* classPtr = classUtf8)
        {
            return s_abi.lifecycle_set_ready_hook(classPtr, hook.ToPointer());
        }
    }

    public static int blunder_lifecycle_set_destroy_hook(string className, IntPtr hook)
    {
        EnsureRegistered();
        byte[] classUtf8 = ToUtf8(className);
        fixed (byte* classPtr = classUtf8)
        {
            return s_abi.lifecycle_set_destroy_hook(classPtr, hook.ToPointer());
        }
    }

    public static int blunder_lifecycle_clear_hooks()
    {
        EnsureRegistered();
        return s_abi.lifecycle_clear_hooks();
    }

    public static int blunder_gameplay_input_get_mouse_delta(float* outX, float* outY)
    {
        EnsureRegistered();
        return s_abi.gameplay_input_get_mouse_delta(outX, outY);
    }

    public static int blunder_gameplay_input_get_pan(float* outX, float* outY)
    {
        EnsureRegistered();
        return s_abi.gameplay_input_get_pan(outX, outY);
    }

    public static int blunder_gameplay_input_get_pad(float* outX, float* outY, int* outActive)
    {
        EnsureRegistered();
        return s_abi.gameplay_input_get_pad(outX, outY, outActive);
    }

    public static int blunder_gameplay_input_set_locomotion(
        float moveX, float moveY, float aimX, float aimY, int active)
    {
        EnsureRegistered();
        return s_abi.gameplay_input_set_locomotion(moveX, moveY, aimX, aimY, active);
    }

    public static int blunder_gameplay_input_is_key_down(
        int sdlScancode, int* outDown, int* outVirtualActive)
    {
        EnsureRegistered();
        return s_abi.gameplay_input_is_key_down(sdlScancode, outDown, outVirtualActive);
    }

    public static int blunder_gameplay_input_get_move(float* outX, float* outY)
    {
        EnsureRegistered();
        return s_abi.gameplay_input_get_move(outX, outY);
    }

    public static int blunder_gameplay_input_was_jump_pressed(int* outPressed)
    {
        EnsureRegistered();
        return s_abi.gameplay_input_was_jump_pressed(outPressed);
    }

    public static int blunder_message_register(string name, uint* outId)
    {
        EnsureRegistered();
        byte[] nameUtf8 = ToUtf8(name);
        fixed (byte* namePtr = nameUtf8)
        {
            return s_abi.message_register(namePtr, outId);
        }
    }

    public static int blunder_message_send(
        ulong target, uint id, BlunderMessageArg* args, int argc)
    {
        EnsureRegistered();
        return s_abi.message_send(target, id, args, argc);
    }

    public static int blunder_message_set_hook(
        delegate* unmanaged[Cdecl]<void*, uint, BlunderMessageArg*, int, void> hook)
    {
        EnsureRegistered();
        return s_abi.message_set_hook(hook);
    }

    public static int blunder_message_clear_hook()
    {
        EnsureRegistered();
        return s_abi.message_clear_hook();
    }

    public static int blunder_animation_player_play(ulong id, string clipName)
    {
        EnsureRegistered();
        byte[] clipUtf8 = ToUtf8(clipName);
        fixed (byte* clipPtr = clipUtf8)
        {
            return s_abi.animation_player_play(id, clipPtr);
        }
    }

    public static int blunder_animation_player_play_with_fade(
        ulong id, string clipName, float fadeSeconds)
    {
        EnsureRegistered();
        byte[] clipUtf8 = ToUtf8(clipName);
        fixed (byte* clipPtr = clipUtf8)
        {
            return s_abi.animation_player_play_with_fade(id, clipPtr, fadeSeconds);
        }
    }

    public static int blunder_animation_player_stop(ulong id)
    {
        EnsureRegistered();
        return s_abi.animation_player_stop(id);
    }

    public static int blunder_animation_player_set_slot(
        ulong id, int slotIndex, string clipName)
    {
        EnsureRegistered();
        byte[] clipUtf8 = ToUtf8(clipName);
        fixed (byte* clipPtr = clipUtf8)
        {
            return s_abi.animation_player_set_slot(id, slotIndex, clipPtr);
        }
    }

    public static int blunder_animation_player_get_slot(
        ulong id, int slotIndex, out string clipName)
    {
        EnsureRegistered();
        clipName = "";
        const int capacity = 256;
        byte[] buffer = new byte[capacity];
        fixed (byte* namePtr = buffer)
        {
            int rc = s_abi.animation_player_get_slot(id, slotIndex, namePtr, capacity);
            if (rc != Ok)
            {
                return rc;
            }

            int length = 0;
            while (length < capacity - 1 && buffer[length] != 0)
            {
                ++length;
            }

            clipName = length == 0 ? "" : Encoding.UTF8.GetString(buffer, 0, length);
            return rc;
        }
    }

    public static int blunder_animation_player_set_blend_weight(ulong id, float weight)
    {
        EnsureRegistered();
        return s_abi.animation_player_set_blend_weight(id, weight);
    }

    public static int blunder_animation_player_get_blend_weight(ulong id, out float weight)
    {
        EnsureRegistered();
        weight = 0;
        float value = 0;
        int rc = s_abi.animation_player_get_blend_weight(id, &value);
        weight = value;
        return rc;
    }

    public static int blunder_animation_player_set_time_scale(ulong id, float scale)
    {
        EnsureRegistered();
        return s_abi.animation_player_set_time_scale(id, scale);
    }

    public static int blunder_animation_player_get_time_scale(ulong id, out float scale)
    {
        EnsureRegistered();
        scale = 0;
        float value = 0;
        int rc = s_abi.animation_player_get_time_scale(id, &value);
        scale = value;
        return rc;
    }

    public static int blunder_animation_player_set_loop(ulong id, int loop)
    {
        EnsureRegistered();
        return s_abi.animation_player_set_loop(id, loop);
    }

    public static int blunder_animation_player_get_playback_position(
        ulong id, out float position)
    {
        EnsureRegistered();
        position = 0;
        float value = 0;
        int rc = s_abi.animation_player_get_playback_position(id, &value);
        position = value;
        return rc;
    }

    public static int blunder_animation_player_get_clip_length(ulong id, out float length)
    {
        EnsureRegistered();
        length = 0;
        float value = 0;
        int rc = s_abi.animation_player_get_clip_length(id, &value);
        length = value;
        return rc;
    }

    public static int blunder_animation_player_add_pose_applied_listener(
        ulong id,
        delegate* unmanaged[Cdecl]<ulong, void*, void> hook,
        void* userdata)
    {
        EnsureRegistered();
        return s_abi.animation_player_add_pose_applied_listener(id, hook, userdata);
    }

    public static int blunder_animation_player_clear_pose_applied_listeners(ulong id)
    {
        EnsureRegistered();
        return s_abi.animation_player_clear_pose_applied_listeners(id);
    }

    public static int blunder_animation_tree_set_active(ulong id, int active)
    {
        EnsureRegistered();
        return s_abi.animation_tree_set_active(id, active);
    }

    public static int blunder_animation_tree_get_active(ulong id, out int active)
    {
        EnsureRegistered();
        active = 0;
        int value = 0;
        int rc = s_abi.animation_tree_get_active(id, &value);
        active = value;
        return rc;
    }

    public static int blunder_animation_tree_travel(ulong id, string stateName)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(stateName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_travel(id, namePtr);
        }
    }

    public static int blunder_animation_tree_start(ulong id, string stateName)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(stateName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_start(id, namePtr);
        }
    }

    public static int blunder_animation_tree_set_blend_space_scalar(
        ulong id, string nodeName, float scalar)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(nodeName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_set_blend_space_scalar(id, namePtr, scalar);
        }
    }

    public static int blunder_animation_tree_get_blend_space_scalar(
        ulong id, string nodeName, out float scalar)
    {
        EnsureRegistered();
        scalar = 0;
        byte[] utf8 = ToUtf8(nodeName);
        fixed (byte* namePtr = utf8)
        {
            float value = 0;
            int rc = s_abi.animation_tree_get_blend_space_scalar(id, namePtr, &value);
            scalar = value;
            return rc;
        }
    }

    public static int blunder_animation_tree_request_one_shot(ulong id, string clipName)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(clipName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_request_one_shot(id, namePtr);
        }
    }

    public static int blunder_animation_tree_play(ulong id, string clipName)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(clipName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_play(id, namePtr);
        }
    }

    public static int blunder_physics_raycast(in BlunderPhysicsRay ray, out BlunderPhysicsHit hit)
    {
        EnsureRegistered();
        hit = default;
        BlunderPhysicsRay copy = ray;
        BlunderPhysicsHit result = default;
        int rc = s_abi.physics_raycast(&copy, &result);
        hit = result;
        return rc;
    }

    public static int blunder_physics_shapecast(in BlunderPhysicsSweep sweep, out BlunderPhysicsHit hit)
    {
        EnsureRegistered();
        hit = default;
        BlunderPhysicsSweep copy = sweep;
        BlunderPhysicsHit result = default;
        int rc = s_abi.physics_shapecast(&copy, &result);
        hit = result;
        return rc;
    }

    public static int blunder_object_add_group(ulong id, string name)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(name);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.object_add_group(id, namePtr);
        }
    }

    public static int blunder_object_remove_group(ulong id, string name)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(name);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.object_remove_group(id, namePtr);
        }
    }

    public static int blunder_object_is_in_group(ulong id, string name, out int value)
    {
        EnsureRegistered();
        value = 0;
        byte[] utf8 = ToUtf8(name);
        fixed (byte* namePtr = utf8)
        {
            int flag = 0;
            int rc = s_abi.object_is_in_group(id, namePtr, &flag);
            value = flag;
            return rc;
        }
    }

    public static int blunder_object_group_count(ulong id)
    {
        EnsureRegistered();
        return s_abi.object_group_count(id);
    }

    public static int blunder_object_group_at(ulong id, int index, out string name)
    {
        EnsureRegistered();
        name = "";
        const int capacity = 256;
        byte[] buffer = new byte[capacity];
        fixed (byte* namePtr = buffer)
        {
            int rc = s_abi.object_group_at(id, index, namePtr, capacity);
            if (rc != Ok)
            {
                return rc;
            }

            int length = 0;
            while (length < capacity - 1 && buffer[length] != 0)
            {
                ++length;
            }

            name = length == 0 ? "" : Encoding.UTF8.GetString(buffer, 0, length);
            return rc;
        }
    }

    public static int blunder_find_objects_in_group(string name, out ulong[] ids)
    {
        EnsureRegistered();
        ids = [];
        byte[] utf8 = ToUtf8(name);
        fixed (byte* namePtr = utf8)
        {
            int count = 0;
            int rc = s_abi.find_objects_in_group(namePtr, null, 0, &count);
            if (rc != Ok)
            {
                return rc;
            }

            if (count <= 0)
            {
                return Ok;
            }

            ulong[] buffer = new ulong[count];
            fixed (ulong* idsPtr = buffer)
            {
                int written = 0;
                rc = s_abi.find_objects_in_group(namePtr, idsPtr, count, &written);
                if (rc != Ok)
                {
                    return rc;
                }

                if (written < count)
                {
                    Array.Resize(ref buffer, written);
                }

                ids = buffer;
                return rc;
            }
        }
    }

    public static int blunder_object_has_character_controller(ulong id, out int value)
    {
        EnsureRegistered();
        value = 0;
        int flag = 0;
        int rc = s_abi.object_has_character_controller(id, &flag);
        value = flag;
        return rc;
    }

    public static int blunder_character_controller_move_and_slide(ulong id)
    {
        EnsureRegistered();
        return s_abi.character_controller_move_and_slide(id);
    }

    public static int blunder_character_controller_set_velocity(ulong id, float x, float y, float z)
    {
        EnsureRegistered();
        return s_abi.character_controller_set_velocity(id, x, y, z);
    }

    public static int blunder_character_controller_get_velocity(
        ulong id, out float x, out float y, out float z)
    {
        EnsureRegistered();
        x = 0;
        y = 0;
        z = 0;
        float ox = 0;
        float oy = 0;
        float oz = 0;
        int rc = s_abi.character_controller_get_velocity(id, &ox, &oy, &oz);
        x = ox;
        y = oy;
        z = oz;
        return rc;
    }

    public static int blunder_character_controller_is_on_floor(ulong id, out int value)
    {
        EnsureRegistered();
        value = 0;
        int flag = 0;
        int rc = s_abi.character_controller_is_on_floor(id, &flag);
        value = flag;
        return rc;
    }

    public static int blunder_character_controller_is_on_wall(ulong id, out int value)
    {
        EnsureRegistered();
        value = 0;
        int flag = 0;
        int rc = s_abi.character_controller_is_on_wall(id, &flag);
        value = flag;
        return rc;
    }

    public static int blunder_character_controller_is_on_ceiling(ulong id, out int value)
    {
        EnsureRegistered();
        value = 0;
        int flag = 0;
        int rc = s_abi.character_controller_is_on_ceiling(id, &flag);
        value = flag;
        return rc;
    }

    public static int blunder_scene_find_object(string name, out ulong id)
    {
        EnsureRegistered();
        id = 0;
        byte[] utf8 = ToUtf8(name);
        fixed (byte* namePtr = utf8)
        {
            ulong found = 0;
            int rc = s_abi.scene_find_object(namePtr, &found);
            id = found;
            return rc;
        }
    }

    public static int blunder_object_get_name(ulong id, out string name)
    {
        EnsureRegistered();
        name = "";
        const int capacity = 256;
        byte[] buffer = new byte[capacity];
        fixed (byte* namePtr = buffer)
        {
            int rc = s_abi.object_get_name(id, namePtr, capacity);
            if (rc != Ok)
            {
                return rc;
            }

            int length = 0;
            while (length < capacity - 1 && buffer[length] != 0)
            {
                ++length;
            }

            name = length == 0 ? "" : Encoding.UTF8.GetString(buffer, 0, length);
            return rc;
        }
    }

    public static int blunder_object_get_parent(ulong id, out ulong parentId)
    {
        EnsureRegistered();
        parentId = 0;
        ulong found = 0;
        int rc = s_abi.object_get_parent(id, &found);
        parentId = found;
        return rc;
    }

    public static int blunder_object_child_count(ulong id)
    {
        EnsureRegistered();
        return s_abi.object_child_count(id);
    }

    public static int blunder_object_child_at(ulong id, int index, out ulong childId)
    {
        EnsureRegistered();
        childId = 0;
        ulong found = 0;
        int rc = s_abi.object_child_at(id, index, &found);
        childId = found;
        return rc;
    }

    public static int blunder_object_get_world_position(
        ulong id, out float x, out float y, out float z)
    {
        EnsureRegistered();
        x = 0;
        y = 0;
        z = 0;
        float ox = 0;
        float oy = 0;
        float oz = 0;
        int rc = s_abi.object_get_world_position(id, &ox, &oy, &oz);
        x = ox;
        y = oy;
        z = oz;
        return rc;
    }

    public static int blunder_animation_tree_set_add2_weight(ulong id, float weight)
    {
        EnsureRegistered();
        return s_abi.animation_tree_set_add2_weight(id, weight);
    }

    public static int blunder_animation_tree_get_add2_weight(ulong id, out float weight)
    {
        EnsureRegistered();
        weight = 0;
        float value = 0;
        int rc = s_abi.animation_tree_get_add2_weight(id, &value);
        weight = value;
        return rc;
    }

    public static int blunder_animation_tree_set_blend_space_2d_param(
        ulong id, string nodeName, float x, float y)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(nodeName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_set_blend_space_2d_param(id, namePtr, x, y);
        }
    }

    public static int blunder_animation_tree_get_blend_space_2d_param(
        ulong id, string nodeName, out float x, out float y)
    {
        EnsureRegistered();
        x = 0;
        y = 0;
        byte[] utf8 = ToUtf8(nodeName);
        fixed (byte* namePtr = utf8)
        {
            float ox = 0;
            float oy = 0;
            int rc = s_abi.animation_tree_get_blend_space_2d_param(id, namePtr, &ox, &oy);
            x = ox;
            y = oy;
            return rc;
        }
    }

    public static int blunder_animation_tree_set_asset_guid(ulong id, string guid)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(guid ?? "");
        fixed (byte* guidPtr = utf8)
        {
            return s_abi.animation_tree_set_asset_guid(id, guidPtr);
        }
    }

    public static int blunder_animation_tree_get_asset_guid(ulong id, out string guid)
    {
        EnsureRegistered();
        guid = "";
        const int capacity = 128;
        byte[] buffer = new byte[capacity];
        fixed (byte* guidPtr = buffer)
        {
            int rc = s_abi.animation_tree_get_asset_guid(id, guidPtr, capacity);
            if (rc == Ok)
            {
                int len = 0;
                while (len < capacity && buffer[len] != 0)
                {
                    ++len;
                }

                guid = Encoding.UTF8.GetString(buffer, 0, len);
            }

            return rc;
        }
    }

    public static int blunder_animation_tree_set_tree_param_bool(
        ulong id, string name, int value)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(name);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_set_tree_param_bool(id, namePtr, value);
        }
    }

    public static int blunder_animation_tree_get_tree_param_bool(
        ulong id, string name, out int value)
    {
        EnsureRegistered();
        value = 0;
        byte[] utf8 = ToUtf8(name);
        fixed (byte* namePtr = utf8)
        {
            int outValue = 0;
            int rc = s_abi.animation_tree_get_tree_param_bool(id, namePtr, &outValue);
            value = outValue;
            return rc;
        }
    }

    public static int blunder_animation_tree_set_tree_param_float(
        ulong id, string name, float value)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(name);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_set_tree_param_float(id, namePtr, value);
        }
    }

    public static int blunder_animation_tree_get_tree_param_float(
        ulong id, string name, out float value)
    {
        EnsureRegistered();
        value = 0;
        byte[] utf8 = ToUtf8(name);
        fixed (byte* namePtr = utf8)
        {
            float outValue = 0;
            int rc = s_abi.animation_tree_get_tree_param_float(id, namePtr, &outValue);
            value = outValue;
            return rc;
        }
    }

    public static int blunder_skeleton_modifier_count(ulong id, out int count)
    {
        EnsureRegistered();
        count = 0;
        int value = 0;
        int rc = s_abi.skeleton_modifier_count(id, &value);
        count = value;
        return rc;
    }

    public static int blunder_skeleton_modifier_set_enabled(ulong id, int index, int enabled)
    {
        EnsureRegistered();
        return s_abi.skeleton_modifier_set_enabled(id, index, enabled);
    }

    public static int blunder_skeleton_modifier_get_enabled(ulong id, int index, out int enabled)
    {
        EnsureRegistered();
        enabled = 0;
        int value = 0;
        int rc = s_abi.skeleton_modifier_get_enabled(id, index, &value);
        enabled = value;
        return rc;
    }

    public static int blunder_skeleton_modifier_move(ulong id, int fromIndex, int toIndex)
    {
        EnsureRegistered();
        return s_abi.skeleton_modifier_move(id, fromIndex, toIndex);
    }

    public static int blunder_skeleton_modifier_set_paper_mouth_open_amount(
        ulong id, int index, float openAmount)
    {
        EnsureRegistered();
        return s_abi.skeleton_modifier_set_paper_mouth_open_amount(id, index, openAmount);
    }

    public static int blunder_skeleton_modifier_get_paper_mouth_open_amount(
        ulong id, int index, out float openAmount)
    {
        EnsureRegistered();
        openAmount = 0;
        float value = 0;
        int rc = s_abi.skeleton_modifier_get_paper_mouth_open_amount(id, index, &value);
        openAmount = value;
        return rc;
    }

    public static int blunder_skeleton_modifier_set_paper_mouth_bone_name(
        ulong id, int index, string boneName)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(boneName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.skeleton_modifier_set_paper_mouth_bone_name(id, index, namePtr);
        }
    }

    public static int blunder_skeleton_modifier_get_paper_mouth_bone_name(
        ulong id, int index, out string boneName)
    {
        EnsureRegistered();
        boneName = "";
        const int capacity = 256;
        byte[] buffer = new byte[capacity];
        fixed (byte* namePtr = buffer)
        {
            int rc = s_abi.skeleton_modifier_get_paper_mouth_bone_name(
                id, index, namePtr, capacity);
            if (rc == Ok)
            {
                int len = 0;
                while (len < capacity && buffer[len] != 0)
                {
                    ++len;
                }

                boneName = Encoding.UTF8.GetString(buffer, 0, len);
            }

            return rc;
        }
    }

    public static int blunder_skeleton_modifier_set_attach_bone_name(
        ulong id, int index, string boneName)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(boneName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.skeleton_modifier_set_attach_bone_name(id, index, namePtr);
        }
    }

    public static int blunder_skeleton_modifier_get_attach_bone_name(
        ulong id, int index, out string boneName)
    {
        EnsureRegistered();
        boneName = "";
        const int capacity = 256;
        byte[] buffer = new byte[capacity];
        fixed (byte* namePtr = buffer)
        {
            int rc = s_abi.skeleton_modifier_get_attach_bone_name(id, index, namePtr, capacity);
            if (rc == Ok)
            {
                int len = 0;
                while (len < capacity && buffer[len] != 0)
                {
                    ++len;
                }

                boneName = Encoding.UTF8.GetString(buffer, 0, len);
            }

            return rc;
        }
    }

    public static int blunder_skeleton_modifier_set_attach_child_object_id(
        ulong id, int index, ulong childObjectId)
    {
        EnsureRegistered();
        return s_abi.skeleton_modifier_set_attach_child_object_id(id, index, childObjectId);
    }

    public static int blunder_skeleton_modifier_get_attach_child_object_id(
        ulong id, int index, out ulong childObjectId)
    {
        EnsureRegistered();
        childObjectId = 0;
        ulong value = 0;
        int rc = s_abi.skeleton_modifier_get_attach_child_object_id(id, index, &value);
        childObjectId = value;
        return rc;
    }

    public static int blunder_skeleton_modifier_set_look_at_target(
        ulong id, int index, float x, float y, float z)
    {
        EnsureRegistered();
        return s_abi.skeleton_modifier_set_look_at_target(id, index, x, y, z);
    }

    public static int blunder_skeleton_modifier_get_look_at_target(
        ulong id, int index, out float x, out float y, out float z)
    {
        EnsureRegistered();
        x = 0;
        y = 0;
        z = 0;
        float ox = 0;
        float oy = 0;
        float oz = 0;
        int rc = s_abi.skeleton_modifier_get_look_at_target(id, index, &ox, &oy, &oz);
        x = ox;
        y = oy;
        z = oz;
        return rc;
    }

    public static int blunder_skeleton_modifier_set_look_at_bone_name(
        ulong id, int index, string boneName)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(boneName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.skeleton_modifier_set_look_at_bone_name(id, index, namePtr);
        }
    }

    public static int blunder_skeleton_modifier_get_look_at_bone_name(
        ulong id, int index, out string boneName)
    {
        EnsureRegistered();
        boneName = "";
        const int capacity = 256;
        byte[] buffer = new byte[capacity];
        fixed (byte* namePtr = buffer)
        {
            int rc = s_abi.skeleton_modifier_get_look_at_bone_name(id, index, namePtr, capacity);
            if (rc == Ok)
            {
                int len = 0;
                while (len < capacity && buffer[len] != 0)
                {
                    ++len;
                }

                boneName = Encoding.UTF8.GetString(buffer, 0, len);
            }

            return rc;
        }
    }

    public static int blunder_skeleton_modifier_set_spring_bone_root_bone_name(
        ulong id, int index, string boneName)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(boneName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.skeleton_modifier_set_spring_bone_root_bone_name(id, index, namePtr);
        }
    }

    public static int blunder_skeleton_modifier_get_spring_bone_root_bone_name(
        ulong id, int index, out string boneName)
    {
        EnsureRegistered();
        boneName = "";
        const int capacity = 256;
        byte[] buffer = new byte[capacity];
        fixed (byte* namePtr = buffer)
        {
            int rc = s_abi.skeleton_modifier_get_spring_bone_root_bone_name(
                id, index, namePtr, capacity);
            if (rc == Ok)
            {
                int len = 0;
                while (len < capacity && buffer[len] != 0)
                {
                    ++len;
                }

                boneName = Encoding.UTF8.GetString(buffer, 0, len);
            }

            return rc;
        }
    }

    public static int blunder_skeleton_modifier_set_spring_bone_end_bone_name(
        ulong id, int index, string boneName)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(boneName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.skeleton_modifier_set_spring_bone_end_bone_name(id, index, namePtr);
        }
    }

    public static int blunder_skeleton_modifier_get_spring_bone_end_bone_name(
        ulong id, int index, out string boneName)
    {
        EnsureRegistered();
        boneName = "";
        const int capacity = 256;
        byte[] buffer = new byte[capacity];
        fixed (byte* namePtr = buffer)
        {
            int rc = s_abi.skeleton_modifier_get_spring_bone_end_bone_name(
                id, index, namePtr, capacity);
            if (rc == Ok)
            {
                int len = 0;
                while (len < capacity && buffer[len] != 0)
                {
                    ++len;
                }

                boneName = Encoding.UTF8.GetString(buffer, 0, len);
            }

            return rc;
        }
    }

    public static int blunder_skeleton_modifier_set_spring_bone_stiffness(
        ulong id, int index, float stiffness)
    {
        EnsureRegistered();
        return s_abi.skeleton_modifier_set_spring_bone_stiffness(id, index, stiffness);
    }

    public static int blunder_skeleton_modifier_get_spring_bone_stiffness(
        ulong id, int index, out float stiffness)
    {
        EnsureRegistered();
        stiffness = 0f;
        float value = 0f;
        int rc = s_abi.skeleton_modifier_get_spring_bone_stiffness(id, index, &value);
        stiffness = value;
        return rc;
    }

    public static int blunder_skeleton_modifier_set_spring_bone_drag(
        ulong id, int index, float drag)
    {
        EnsureRegistered();
        return s_abi.skeleton_modifier_set_spring_bone_drag(id, index, drag);
    }

    public static int blunder_skeleton_modifier_get_spring_bone_drag(
        ulong id, int index, out float drag)
    {
        EnsureRegistered();
        drag = 0f;
        float value = 0f;
        int rc = s_abi.skeleton_modifier_get_spring_bone_drag(id, index, &value);
        drag = value;
        return rc;
    }

    public static int blunder_skeleton_modifier_set_spring_bone_gravity(
        ulong id, int index, float x, float y, float z)
    {
        EnsureRegistered();
        return s_abi.skeleton_modifier_set_spring_bone_gravity(id, index, x, y, z);
    }

    public static int blunder_skeleton_modifier_get_spring_bone_gravity(
        ulong id, int index, out float x, out float y, out float z)
    {
        EnsureRegistered();
        x = 0f;
        y = 0f;
        z = 0f;
        float ox = 0f;
        float oy = 0f;
        float oz = 0f;
        int rc = s_abi.skeleton_modifier_get_spring_bone_gravity(id, index, &ox, &oy, &oz);
        x = ox;
        y = oy;
        z = oz;
        return rc;
    }

    public static int blunder_skeleton_modifier_set_spring_bone_end_length(
        ulong id, int index, float length)
    {
        EnsureRegistered();
        return s_abi.skeleton_modifier_set_spring_bone_end_length(id, index, length);
    }

    public static int blunder_skeleton_modifier_get_spring_bone_end_length(
        ulong id, int index, out float length)
    {
        EnsureRegistered();
        length = 0f;
        float value = 0f;
        int rc = s_abi.skeleton_modifier_get_spring_bone_end_length(id, index, &value);
        length = value;
        return rc;
    }

    public static int blunder_object_set_world_position(ulong id, float x, float y, float z)
    {
        EnsureRegistered();
        return s_abi.object_set_world_position(id, x, y, z);
    }

    public static int blunder_camera_set_view(
        ulong id, float fovDegrees, float nearClip, float farClip, int dofEnabled,
        float dofNear, float dofTransition, float dofAmount)
    {
        EnsureRegistered();
        return s_abi.camera_set_view(
            id, fovDegrees, nearClip, farClip, dofEnabled, dofNear, dofTransition, dofAmount);
    }

    public static int blunder_camera_get_view(
        ulong id, out float fovDegrees, out float nearClip, out float farClip,
        out int dofEnabled, out float dofNear, out float dofTransition, out float dofAmount)
    {
        EnsureRegistered();
        float f = 45f, n = 0.1f, fa = 100f, dn = 5.25f, dt = 2f, da = 0.55f;
        int de = 0;
        int rc = s_abi.camera_get_view(id, &f, &n, &fa, &de, &dn, &dt, &da);
        fovDegrees = f;
        nearClip = n;
        farClip = fa;
        dofEnabled = de;
        dofNear = dn;
        dofTransition = dt;
        dofAmount = da;
        return rc;
    }

    public static int blunder_camera_get_follow(
        ulong id,
        Span<float> floats16,
        Span<int> flags2,
        out string mode,
        out string primaryGroup,
        out string secondaryGroup)
    {
        EnsureRegistered();
        mode = "follow";
        primaryGroup = string.Empty;
        secondaryGroup = string.Empty;
        if (floats16.Length < 16 || flags2.Length < 2)
        {
            return Error;
        }

        byte[] modeBuf = new byte[64];
        byte[] priBuf = new byte[128];
        byte[] secBuf = new byte[128];
        int rc;
        fixed (float* fp = floats16)
        fixed (int* ip = flags2)
        fixed (byte* mp = modeBuf)
        fixed (byte* pp = priBuf)
        fixed (byte* sp = secBuf)
        {
            rc = s_abi.camera_get_follow(
                id, fp, ip, mp, modeBuf.Length, pp, priBuf.Length, sp, secBuf.Length);
        }

        if (rc == Ok)
        {
            mode = FromUtf8(modeBuf);
            primaryGroup = FromUtf8(priBuf);
            secondaryGroup = FromUtf8(secBuf);
        }

        return rc;
    }

    static string FromUtf8(byte[] bytes)
    {
        int len = Array.IndexOf(bytes, (byte)0);
        if (len < 0) len = bytes.Length;
        return len == 0 ? string.Empty : Encoding.UTF8.GetString(bytes, 0, len);
    }

    public static int blunder_scene_create_object(
        string name, float x, float y, float z, float qx, float qy, float qz, float qw,
        float sx, float sy, float sz, out ulong id)
    {
        EnsureRegistered();
        id = 0;
        byte[] utf8 = ToUtf8(name);
        fixed (byte* namePtr = utf8)
        {
            ulong created = 0;
            int rc = s_abi.scene_create_object(
                namePtr, x, y, z, qx, qy, qz, qw, sx, sy, sz, &created);
            id = created;
            return rc;
        }
    }

    public static int blunder_label3d_show(ulong id, string text, float height, float duration)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(text);
        fixed (byte* textPtr = utf8)
        {
            return s_abi.label3d_show(id, textPtr, height, duration);
        }
    }

    public static int blunder_character_controller_move_displacement(
        ulong id, float x, float y, float z)
    {
        EnsureRegistered();
        return s_abi.character_controller_move_displacement(id, x, y, z);
    }

    public static int blunder_game_shell_get_state(out int screen, out int ending, out float blend)
    {
        EnsureRegistered();
        screen = 0;
        ending = 0;
        blend = 0f;
        int screenValue = 0;
        int endingValue = 0;
        float blendValue = 0f;
        int rc = s_abi.game_shell_get_state(&screenValue, &endingValue, &blendValue);
        screen = screenValue;
        ending = endingValue;
        blend = blendValue;
        return rc;
    }

    public static int blunder_game_shell_command(int op, float dt)
    {
        EnsureRegistered();
        return s_abi.game_shell_command(op, dt);
    }

    public static int blunder_animation_player_get_method_key_count(
        ulong id, string clipName, out int count)
    {
        EnsureRegistered();
        count = 0;
        byte[] utf8 = ToUtf8(clipName);
        fixed (byte* namePtr = utf8)
        {
            int value = 0;
            int rc = s_abi.animation_player_get_method_key_count(id, namePtr, &value);
            count = value;
            return rc;
        }
    }

    public static int blunder_animation_player_get_method_key(
        ulong id, string clipName, int index, out string name, out float time)
    {
        EnsureRegistered();
        name = "";
        time = 0;
        const int capacity = 256;
        byte[] buffer = new byte[capacity];
        byte[] utf8 = ToUtf8(clipName);
        fixed (byte* clipPtr = utf8)
        fixed (byte* namePtr = buffer)
        {
            float value = 0;
            int rc = s_abi.animation_player_get_method_key(
                id, clipPtr, index, namePtr, capacity, &value);
            if (rc == Ok)
            {
                int len = 0;
                while (len < capacity && buffer[len] != 0)
                {
                    ++len;
                }

                name = Encoding.UTF8.GetString(buffer, 0, len);
                time = value;
            }

            return rc;
        }
    }

    public static ulong blunder_sync_group_create()
    {
        EnsureRegistered();
        return s_abi.sync_group_create();
    }

    public static int blunder_sync_group_destroy(ulong id)
    {
        EnsureRegistered();
        return s_abi.sync_group_destroy(id);
    }

    public static int blunder_sync_group_join(ulong groupId, ulong playerObjectId)
    {
        EnsureRegistered();
        return s_abi.sync_group_join(groupId, playerObjectId);
    }

    public static int blunder_sync_group_leave(ulong groupId, ulong playerObjectId)
    {
        EnsureRegistered();
        return s_abi.sync_group_leave(groupId, playerObjectId);
    }

    public static int blunder_sync_group_fire(
        ulong groupId, BlunderSyncGroupFireInstruction* instructions, int instructionCount)
    {
        EnsureRegistered();
        return s_abi.sync_group_fire(groupId, instructions, instructionCount);
    }

    public static int blunder_sync_group_fire_same_name(ulong groupId, string clipName)
    {
        EnsureRegistered();
        byte[] clipUtf8 = ToUtf8(clipName);
        fixed (byte* clipPtr = clipUtf8)
        {
            return s_abi.sync_group_fire_same_name(groupId, clipPtr);
        }
    }

    public static int blunder_sync_group_fire_same_name_seek(
        ulong groupId, string clipName, float seekSeconds)
    {
        EnsureRegistered();
        byte[] clipUtf8 = ToUtf8(clipName);
        fixed (byte* clipPtr = clipUtf8)
        {
            return s_abi.sync_group_fire_same_name_seek(groupId, clipPtr, seekSeconds);
        }
    }

    public static int blunder_cine_enter(int suppressGameplayInput)
    {
        EnsureRegistered();
        return s_abi.cine_enter(suppressGameplayInput);
    }

    public static int blunder_cine_end()
    {
        EnsureRegistered();
        return s_abi.cine_end();
    }

    public static int blunder_cine_is_in_cine(out int inCine)
    {
        EnsureRegistered();
        inCine = 0;
        int value = 0;
        int rc = s_abi.cine_is_in_cine(&value);
        inCine = value;
        return rc;
    }

    public static int blunder_cine_is_gameplay_input_suppressed(out int suppressed)
    {
        EnsureRegistered();
        suppressed = 0;
        int value = 0;
        int rc = s_abi.cine_is_gameplay_input_suppressed(&value);
        suppressed = value;
        return rc;
    }

    public static int blunder_log(int severity, string text, string? stack)
    {
        EnsureRegistered();
        byte[] textUtf8 = ToUtf8(text ?? "");
        byte[] stackUtf8 = ToUtf8(stack ?? "");
        fixed (byte* textPtr = textUtf8)
        fixed (byte* stackPtr = stackUtf8)
        {
            return s_abi.log(severity, textPtr, stack == null ? null : stackPtr);
        }
    }

    public static int blunder_debug_draw_line(
        float ax, float ay, float az, float bx, float by, float bz,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        EnsureRegistered();
        return s_abi.debug_draw_line(ax, ay, az, bx, by, bz, r, g, b, a,
            durationS, widthPx);
    }

    public static int blunder_debug_draw_ray(
        float ox, float oy, float oz, float dx, float dy, float dz,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        EnsureRegistered();
        return s_abi.debug_draw_ray(ox, oy, oz, dx, dy, dz, r, g, b, a,
            durationS, widthPx);
    }

    public static int blunder_debug_draw_arrow(
        float ax, float ay, float az, float bx, float by, float bz,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        EnsureRegistered();
        return s_abi.debug_draw_arrow(ax, ay, az, bx, by, bz, r, g, b, a,
            durationS, widthPx);
    }

    public static int blunder_debug_draw_wire_box(
        float cx, float cy, float cz, float sx, float sy, float sz,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        EnsureRegistered();
        return s_abi.debug_draw_wire_box(cx, cy, cz, sx, sy, sz, r, g, b, a,
            durationS, widthPx);
    }

    public static int blunder_debug_draw_wire_sphere(
        float cx, float cy, float cz, float radius,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        EnsureRegistered();
        return s_abi.debug_draw_wire_sphere(cx, cy, cz, radius, r, g, b, a,
            durationS, widthPx);
    }

    public static int blunder_debug_draw_wire_capsule(
        float ax, float ay, float az, float bx, float by, float bz, float radius,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        EnsureRegistered();
        return s_abi.debug_draw_wire_capsule(ax, ay, az, bx, by, bz, radius,
            r, g, b, a, durationS, widthPx);
    }

    public static int blunder_debug_draw_cross(
        float px, float py, float pz, float size,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        EnsureRegistered();
        return s_abi.debug_draw_cross(px, py, pz, size, r, g, b, a, durationS,
            widthPx);
    }

    public static int blunder_debug_draw_set_ingame_enabled(int enabled)
    {
        EnsureRegistered();
        return s_abi.debug_draw_set_ingame_enabled(enabled);
    }

    public static int blunder_debug_draw_get_ingame_enabled(out int enabled)
    {
        EnsureRegistered();
        enabled = 0;
        int value = 0;
        int rc = s_abi.debug_draw_get_ingame_enabled(&value);
        enabled = value;
        return rc;
    }

    public static int blunder_animation_tree_set_time_seek_request(ulong id, float seconds)
    {
        EnsureRegistered();
        return s_abi.animation_tree_set_time_seek_request(id, seconds);
    }

    public static int blunder_animation_tree_get_time_seek_request(ulong id, out float seconds)
    {
        EnsureRegistered();
        seconds = -1f;
        float value = -1f;
        int rc = s_abi.animation_tree_get_time_seek_request(id, &value);
        seconds = value;
        return rc;
    }

    public static int blunder_animation_tree_set_time_seek_explicit_elapse(ulong id, int enabled)
    {
        EnsureRegistered();
        return s_abi.animation_tree_set_time_seek_explicit_elapse(id, enabled);
    }

    public static int blunder_animation_tree_get_time_seek_explicit_elapse(
        ulong id, out int enabled)
    {
        EnsureRegistered();
        enabled = 0;
        int value = 0;
        int rc = s_abi.animation_tree_get_time_seek_explicit_elapse(id, &value);
        enabled = value;
        return rc;
    }

    public static int blunder_animation_tree_set_blend2_clips(
        ulong id, string nodeName, string clipA, string clipB)
    {
        EnsureRegistered();
        byte[] nodeUtf8 = ToUtf8(nodeName);
        byte[] aUtf8 = ToUtf8(clipA);
        byte[] bUtf8 = ToUtf8(clipB);
        fixed (byte* nodePtr = nodeUtf8)
        fixed (byte* aPtr = aUtf8)
        fixed (byte* bPtr = bUtf8)
        {
            return s_abi.animation_tree_set_blend2_clips(id, nodePtr, aPtr, bPtr);
        }
    }

    public static int blunder_animation_tree_set_blend2_amount(
        ulong id, string nodeName, float amount)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(nodeName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_set_blend2_amount(id, namePtr, amount);
        }
    }

    public static int blunder_animation_tree_get_blend2_amount(
        ulong id, string nodeName, out float amount)
    {
        EnsureRegistered();
        amount = 0f;
        byte[] utf8 = ToUtf8(nodeName);
        fixed (byte* namePtr = utf8)
        {
            float value = 0f;
            int rc = s_abi.animation_tree_get_blend2_amount(id, namePtr, &value);
            amount = value;
            return rc;
        }
    }

    public static int blunder_animation_tree_set_blend2_bone_filter_enabled(
        ulong id, string nodeName, int enabled)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(nodeName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_set_blend2_bone_filter_enabled(id, namePtr, enabled);
        }
    }

    public static int blunder_animation_tree_add_blend2_bone_filter_bone(
        ulong id, string nodeName, string bone)
    {
        EnsureRegistered();
        byte[] nodeUtf8 = ToUtf8(nodeName);
        byte[] boneUtf8 = ToUtf8(bone);
        fixed (byte* nodePtr = nodeUtf8)
        fixed (byte* bonePtr = boneUtf8)
        {
            return s_abi.animation_tree_add_blend2_bone_filter_bone(id, nodePtr, bonePtr);
        }
    }

    public static int blunder_animation_tree_clear_blend2_bone_filter(ulong id, string nodeName)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(nodeName);
        fixed (byte* namePtr = utf8)
        {
            return s_abi.animation_tree_clear_blend2_bone_filter(id, namePtr);
        }
    }

    public static int blunder_animation_tree_add_blend_space_point(
        ulong id, string nodeName, string clipName, float scalar)
    {
        EnsureRegistered();
        byte[] nodeUtf8 = ToUtf8(nodeName);
        byte[] clipUtf8 = ToUtf8(clipName);
        fixed (byte* nodePtr = nodeUtf8)
        fixed (byte* clipPtr = clipUtf8)
        {
            return s_abi.animation_tree_add_blend_space_point(id, nodePtr, clipPtr, scalar);
        }
    }

    public static int blunder_animation_tree_add_blend_space_2d_point(
        ulong id, string nodeName, string clipName, float x, float y)
    {
        EnsureRegistered();
        byte[] nodeUtf8 = ToUtf8(nodeName);
        byte[] clipUtf8 = ToUtf8(clipName);
        fixed (byte* nodePtr = nodeUtf8)
        fixed (byte* clipPtr = clipUtf8)
        {
            return s_abi.animation_tree_add_blend_space_2d_point(id, nodePtr, clipPtr, x, y);
        }
    }

    public static int blunder_animation_tree_set_state_clip(
        ulong id, string stateName, string clipName)
    {
        EnsureRegistered();
        byte[] stateUtf8 = ToUtf8(stateName);
        byte[] clipUtf8 = ToUtf8(clipName);
        fixed (byte* statePtr = stateUtf8)
        fixed (byte* clipPtr = clipUtf8)
        {
            return s_abi.animation_tree_set_state_clip(id, statePtr, clipPtr);
        }
    }

    public static int blunder_animation_tree_set_state_blend_space(
        ulong id, string stateName, string nodeName)
    {
        EnsureRegistered();
        byte[] stateUtf8 = ToUtf8(stateName);
        byte[] nodeUtf8 = ToUtf8(nodeName);
        fixed (byte* statePtr = stateUtf8)
        fixed (byte* nodePtr = nodeUtf8)
        {
            return s_abi.animation_tree_set_state_blend_space(id, statePtr, nodePtr);
        }
    }

    public static int blunder_animation_tree_set_state_blend_space_2d(
        ulong id, string stateName, string nodeName)
    {
        EnsureRegistered();
        byte[] stateUtf8 = ToUtf8(stateName);
        byte[] nodeUtf8 = ToUtf8(nodeName);
        fixed (byte* statePtr = stateUtf8)
        fixed (byte* nodePtr = nodeUtf8)
        {
            return s_abi.animation_tree_set_state_blend_space_2d(id, statePtr, nodePtr);
        }
    }

    public static int blunder_animation_tree_set_state_blend2(
        ulong id, string stateName, string nodeName)
    {
        EnsureRegistered();
        byte[] stateUtf8 = ToUtf8(stateName);
        byte[] nodeUtf8 = ToUtf8(nodeName);
        fixed (byte* statePtr = stateUtf8)
        fixed (byte* nodePtr = nodeUtf8)
        {
            return s_abi.animation_tree_set_state_blend2(id, statePtr, nodePtr);
        }
    }

    public static int blunder_animation_tree_get_current_state(ulong id, out string stateName)
    {
        EnsureRegistered();
        stateName = "";
        const int capacity = 256;
        byte[] buffer = new byte[capacity];
        fixed (byte* namePtr = buffer)
        {
            int rc = s_abi.animation_tree_get_current_state(id, namePtr, capacity);
            if (rc == Ok)
            {
                int len = 0;
                while (len < capacity && buffer[len] != 0)
                {
                    ++len;
                }

                stateName = Encoding.UTF8.GetString(buffer, 0, len);
            }

            return rc;
        }
    }

    public static int blunder_skeleton_modifier_add(ulong id, string typeName, out int index)
    {
        EnsureRegistered();
        index = -1;
        byte[] utf8 = ToUtf8(typeName);
        fixed (byte* typePtr = utf8)
        {
            int value = -1;
            int rc = s_abi.skeleton_modifier_add(id, typePtr, &value);
            index = value;
            return rc;
        }
    }

    public static int blunder_walk_submit(in BlunderWalkDrive values)
    {
        EnsureRegistered();
        BlunderWalkDrive copy = values;
        return s_abi.walk_submit(&copy);
    }

    public static int blunder_flow_set_hook(delegate* unmanaged[Cdecl]<float, void> hook)
    {
        EnsureRegistered();
        return s_abi.flow_set_hook(hook);
    }

    public static int blunder_shell_active(out int active)
    {
        EnsureRegistered();
        active = 0;
        int value = 0;
        int rc = s_abi.shell_active(&value);
        active = value;
        return rc;
    }

    public static int blunder_shell_get_screen(out int screen)
    {
        EnsureRegistered();
        screen = 0;
        int value = 0;
        int rc = s_abi.shell_get_screen(&value);
        screen = value;
        return rc;
    }

    public static int blunder_shell_set_screen(int screen)
    {
        EnsureRegistered();
        return s_abi.shell_set_screen(screen);
    }

    public static int blunder_shell_set_fade(float alpha)
    {
        EnsureRegistered();
        return s_abi.shell_set_fade(alpha);
    }

    public static int blunder_shell_set_body(string? text)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(text ?? "");
        fixed (byte* ptr = utf8)
        {
            return s_abi.shell_set_body(ptr);
        }
    }

    public static int blunder_shell_set_hold(int hold)
    {
        EnsureRegistered();
        return s_abi.shell_set_hold(hold);
    }

    public static int blunder_shell_set_ending(int active)
    {
        EnsureRegistered();
        return s_abi.shell_set_ending(active);
    }

    public static int blunder_shell_set_subtitle(string? text, float seconds)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(text ?? "");
        fixed (byte* ptr = utf8)
        {
            return s_abi.shell_set_subtitle(ptr, seconds);
        }
    }

    public static int blunder_shell_take_command(out int command)
    {
        EnsureRegistered();
        command = 0;
        int value = 0;
        int rc = s_abi.shell_take_command(&value);
        command = value;
        return rc;
    }

    public static int blunder_shell_set_quit_label(string? text)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(text ?? "");
        fixed (byte* ptr = utf8)
        {
            return s_abi.shell_set_quit_label(ptr);
        }
    }

    public static int blunder_shell_prefs_line(out string line)
    {
        EnsureRegistered();
        line = "";
        const int capacity = 512;
        byte[] buffer = new byte[capacity];
        fixed (byte* ptr = buffer)
        {
            int rc = s_abi.shell_prefs_line(ptr, capacity);
            if (rc != Ok)
            {
                return rc;
            }

            int length = 0;
            while (length < capacity - 1 && buffer[length] != 0)
            {
                ++length;
            }

            line = Encoding.UTF8.GetString(buffer, 0, length);
            return rc;
        }
    }

    public static int blunder_shell_save_directory(out string directory)
    {
        EnsureRegistered();
        directory = "";
        const int capacity = 1024;
        byte[] buffer = new byte[capacity];
        fixed (byte* ptr = buffer)
        {
            int rc = s_abi.shell_save_directory(ptr, capacity);
            if (rc != Ok)
            {
                return rc;
            }

            int length = 0;
            while (length < capacity - 1 && buffer[length] != 0)
            {
                ++length;
            }

            directory = Encoding.UTF8.GetString(buffer, 0, length);
            return rc;
        }
    }

    public static int blunder_shell_quit()
    {
        EnsureRegistered();
        return s_abi.shell_quit();
    }

    public static int blunder_shell_set_flag(int kind, int value)
    {
        EnsureRegistered();
        return s_abi.shell_set_flag(kind, value);
    }

    public static int blunder_shell_query(int kind, out int number, out float scalar)
    {
        EnsureRegistered();
        number = 0;
        scalar = 0f;
        int value = 0;
        float age = 0f;
        int rc = s_abi.shell_query(kind, &value, &age);
        number = value;
        scalar = age;
        return rc;
    }

    public static int blunder_play_set_paused(int paused)
    {
        EnsureRegistered();
        return s_abi.play_set_paused(paused);
    }

    public static int blunder_audio_play(
        string key, int bus, float x, float y, float z, int spatial, int loop)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(key);
        fixed (byte* ptr = utf8)
        {
            return s_abi.audio_play(ptr, bus, x, y, z, spatial, loop);
        }
    }

    public static unsafe int blunder_line3d_set(
        ulong id, int slot, int visible, float width, float r, float g, float b, float a,
        int pointCount, float* xyz)
    {
        EnsureRegistered();
        return s_abi.line3d_set(
            id, slot, visible, width, r, g, b, a, pointCount, xyz);
    }

    public static int blunder_line3d_path_length(ulong id, int slot, out float length)
    {
        EnsureRegistered();
        float value = 0f;
        int rc = s_abi.line3d_path_length(id, slot, &value);
        length = value;
        return rc;
    }

    public static int blunder_audio_set_bus_volumes(
        float master, float music, float ambience, float sfx, float ui)
    {
        EnsureRegistered();
        return s_abi.audio_set_bus_volumes(master, music, ambience, sfx, ui);
    }

    public static int blunder_audio_get_bus_volumes(
        out float master, out float music, out float ambience, out float sfx, out float ui)
    {
        EnsureRegistered();
        float m = 1f, mu = 1f, am = 1f, sf = 1f, u = 1f;
        int rc = s_abi.audio_get_bus_volumes(&m, &mu, &am, &sf, &u);
        master = m;
        music = mu;
        ambience = am;
        sfx = sf;
        ui = u;
        return rc;
    }

    public static int blunder_audio_get_dogwalk_stats(
        out int placedSources,
        out int musicLayers,
        out int musicZones,
        out int activeZone,
        out int playingCount)
    {
        EnsureRegistered();
        int placed = 0, layers = 0, zones = 0, active = 0, playing = 0;
        int rc = s_abi.audio_get_dogwalk_stats(&placed, &layers, &zones, &active, &playing);
        placedSources = placed;
        musicLayers = layers;
        musicZones = zones;
        activeZone = active;
        playingCount = playing;
        return rc;
    }

    public static int blunder_particles_get_stats(
        out int snowAlive, out int footprintsActive, out int collisionBoxes)
    {
        EnsureRegistered();
        int snow = 0, feet = 0, boxes = 0;
        int rc = s_abi.particles_get_stats(&snow, &feet, &boxes);
        snowAlive = snow;
        footprintsActive = feet;
        collisionBoxes = boxes;
        return rc;
    }

    public static int blunder_gpu_particle_configure(
        ulong id, int amount, float lifetime, float baseSize,
        float minSpeed, float maxSpeed, float gravityZ)
    {
        EnsureRegistered();
        return s_abi.gpu_particle_configure(
            id, amount, lifetime, baseSize, minSpeed, maxSpeed, gravityZ);
    }

    public static int blunder_gpu_particle_set_emitting(
        ulong id, bool emitting, float amountRatio)
    {
        EnsureRegistered();
        return s_abi.gpu_particle_set_emitting(id, emitting ? 1 : 0, amountRatio);
    }

    public static int blunder_gpu_particle_set_collision_box(
        ulong id, float hx, float hy, float hz, float ox, float oy, float oz)
    {
        EnsureRegistered();
        return s_abi.gpu_particle_set_collision_box(id, hx, hy, hz, ox, oy, oz);
    }

    public static int blunder_multimesh_configure(
        ulong id, int capacity, float lifeDuration, float yOffset)
    {
        EnsureRegistered();
        return s_abi.multimesh_configure(id, capacity, lifeDuration, yOffset);
    }

    public static int blunder_multimesh_stamp(
        ulong id, float x, float y, float z, float size, float minSpacing)
    {
        EnsureRegistered();
        return s_abi.multimesh_stamp(id, x, y, z, size, minSpacing);
    }

    public static int blunder_world_content_get_item_state(int itemId, out int state)
    {
        EnsureRegistered();
        int value = -1;
        int rc = s_abi.world_content_get_item_state(itemId, &value);
        state = value;
        return rc;
    }

    public static int blunder_world_content_set_item_state(int itemId, int state)
    {
        EnsureRegistered();
        return s_abi.world_content_set_item_state(itemId, state);
    }

    public static int blunder_world_content_get_gate_opened(out bool opened)
    {
        EnsureRegistered();
        int value = 0;
        int rc = s_abi.world_content_get_gate_opened(&value);
        opened = value != 0;
        return rc;
    }

    public static int blunder_world_content_set_gate_opened(bool opened)
    {
        EnsureRegistered();
        return s_abi.world_content_set_gate_opened(opened ? 1 : 0);
    }

    public static int blunder_world_content_show_label(
        string entityName, string text, float durationSeconds)
    {
        EnsureRegistered();
        byte[] entityBytes = ToUtf8(entityName);
        byte[] textBytes = ToUtf8(text);
        fixed (byte* entityPtr = entityBytes)
        fixed (byte* textPtr = textBytes)
        {
            return s_abi.world_content_show_label(entityPtr, textPtr, durationSeconds);
        }
    }

    public static int blunder_game_shell_show_subtitle(
        string textOrKey, float durationSeconds)
    {
        EnsureRegistered();
        byte[] textBytes = ToUtf8(textOrKey);
        fixed (byte* textPtr = textBytes)
        {
            return s_abi.game_shell_show_subtitle(textPtr, durationSeconds);
        }
    }

    public static int blunder_localization_tr(string key, out string translated)
    {
        EnsureRegistered();
        byte[] keyBytes = ToUtf8(key);
        byte[] outBytes = new byte[512];
        int rc;
        fixed (byte* keyPtr = keyBytes)
        fixed (byte* outPtr = outBytes)
        {
            rc = s_abi.localization_tr(keyPtr, outPtr, outBytes.Length);
        }

        int len = Array.IndexOf(outBytes, (byte)0);
        if (len < 0)
        {
            len = outBytes.Length;
        }

        translated = Encoding.UTF8.GetString(outBytes, 0, len);
        return rc;
    }

    public static int blunder_leash_get_config(
        ulong id,
        out float maxLength,
        out float lockingThreshold,
        out float ribbonWidth,
        out float fixedHeight,
        out float colorR,
        out float colorG,
        out float colorB,
        out bool enabled,
        out bool startSecured,
        out string primaryGroup,
        out string handlerGroup,
        out string pivotGroup,
        out string securedAnchorEntity)
    {
        EnsureRegistered();
        float* floats = stackalloc float[7];
        int* flags = stackalloc int[2];
        byte[] primaryBuf = new byte[128];
        byte[] handlerBuf = new byte[128];
        byte[] pivotBuf = new byte[128];
        byte[] anchorBuf = new byte[128];
        int rc;
        fixed (byte* pPtr = primaryBuf)
        fixed (byte* hPtr = handlerBuf)
        fixed (byte* vPtr = pivotBuf)
        fixed (byte* aPtr = anchorBuf)
        {
            rc = s_abi.leash_get_config(
                id, floats, flags,
                pPtr, primaryBuf.Length,
                hPtr, handlerBuf.Length,
                vPtr, pivotBuf.Length,
                aPtr, anchorBuf.Length);
        }

        maxLength = floats[0];
        lockingThreshold = floats[1];
        ribbonWidth = floats[2];
        fixedHeight = floats[3];
        colorR = floats[4];
        colorG = floats[5];
        colorB = floats[6];
        enabled = flags[0] != 0;
        startSecured = flags[1] != 0;
        primaryGroup = DecodeCString(primaryBuf);
        handlerGroup = DecodeCString(handlerBuf);
        pivotGroup = DecodeCString(pivotBuf);
        securedAnchorEntity = DecodeCString(anchorBuf);
        return rc;
    }

    public static int blunder_gameplay_input_get_frame_id(out ulong frameId)
    {
        EnsureRegistered();
        ulong value = 0;
        int rc = s_abi.gameplay_input_get_frame_id(&value);
        frameId = value;
        return rc;
    }

    public static int blunder_gameplay_input_get_settings(
        out float innerDeadzone,
        out float outerDeadzone,
        out float mouseSensitivity,
        out float panSmoothing,
        out string cursorMode)
    {
        EnsureRegistered();
        float* floats = stackalloc float[4];
        byte[] modeBuf = new byte[64];
        int rc;
        fixed (byte* mPtr = modeBuf)
        {
            rc = s_abi.gameplay_input_get_settings(floats, mPtr, modeBuf.Length);
        }

        innerDeadzone = floats[0];
        outerDeadzone = floats[1];
        mouseSensitivity = floats[2];
        panSmoothing = floats[3];
        cursorMode = DecodeCString(modeBuf);
        return rc;
    }

    public static int blunder_object_get_bone_world_transform(
        ulong id, string boneName, out float px, out float py, out float pz,
        out float rx, out float ry, out float rz, out float rw)
    {
        EnsureRegistered();
        float* pos = stackalloc float[3];
        float* rot = stackalloc float[4];
        byte[] nameBuf = ToUtf8(boneName);
        int rc;
        fixed (byte* nPtr = nameBuf)
        {
            rc = s_abi.object_get_bone_world_transform(id, nPtr, pos, rot);
        }

        px = pos[0]; py = pos[1]; pz = pos[2];
        rx = rot[0]; ry = rot[1]; rz = rot[2]; rw = rot[3];
        return rc;
    }

    public static int blunder_object_get_bone_world_rest_transform(
        ulong id, string boneName, out float px, out float py, out float pz,
        out float rx, out float ry, out float rz, out float rw)
    {
        EnsureRegistered();
        float* pos = stackalloc float[3];
        float* rot = stackalloc float[4];
        byte[] nameBuf = ToUtf8(boneName);
        int rc;
        fixed (byte* nPtr = nameBuf)
        {
            rc = s_abi.object_get_bone_world_rest_transform(id, nPtr, pos, rot);
        }

        px = pos[0]; py = pos[1]; pz = pos[2];
        rx = rot[0]; ry = rot[1]; rz = rot[2]; rw = rot[3];
        return rc;
    }

    public static int blunder_camera_cycle_debug_override(
        out string cameraName, out float fovDegrees)
    {
        EnsureRegistered();
        byte[] nameBuf = new byte[128];
        float fov = 45f;
        int rc;
        fixed (byte* nPtr = nameBuf)
        {
            rc = s_abi.camera_cycle_debug_override(nPtr, nameBuf.Length, &fov);
        }

        cameraName = DecodeCString(nameBuf);
        fovDegrees = fov;
        return rc;
    }

    public static int blunder_camera_get_debug_override(
        out int active, out string cameraName, out float fovDegrees)
    {
        EnsureRegistered();
        int act = 0;
        byte[] nameBuf = new byte[128];
        float fov = 0f;
        int rc;
        fixed (byte* nPtr = nameBuf)
        {
            rc = s_abi.camera_get_debug_override(&act, nPtr, nameBuf.Length, &fov);
        }

        active = act;
        cameraName = DecodeCString(nameBuf);
        fovDegrees = fov;
        return rc;
    }

    public static int blunder_shell_play_video(string virtualPath, int loop)
    {
        EnsureRegistered();
        byte[] utf8 = ToUtf8(virtualPath);
        fixed (byte* ptr = utf8)
        {
            return s_abi.shell_play_video(ptr, loop);
        }
    }

    public static int blunder_shell_stop_video()
    {
        EnsureRegistered();
        return s_abi.shell_stop_video();
    }

    public static int blunder_shell_set_world_prompt(
        int slot, int visible, string? texturePath, float wx, float wy, float wz, float sizePx)
    {
        EnsureRegistered();
        if (string.IsNullOrEmpty(texturePath))
        {
            return s_abi.shell_set_world_prompt(slot, visible, null, wx, wy, wz, sizePx);
        }

        byte[] utf8 = ToUtf8(texturePath);
        fixed (byte* ptr = utf8)
        {
            return s_abi.shell_set_world_prompt(slot, visible, ptr, wx, wy, wz, sizePx);
        }
    }

    public static int blunder_shell_peek_requests(out uint mask)
    {
        EnsureRegistered();
        mask = 0u;
        uint value = 0u;
        int rc = s_abi.shell_peek_requests(&value);
        mask = value;
        return rc;
    }

    public static int blunder_shell_ack_request(uint mask, int succeeded)
    {
        EnsureRegistered();
        return s_abi.shell_ack_request(mask, succeeded);
    }

    public static int blunder_shell_request_action(uint mask)
    {
        EnsureRegistered();
        return s_abi.shell_request_action(mask);
    }

    public static int blunder_hud_is_dynamic(out int dynamic)
    {
        EnsureRegistered();
        dynamic = 0;
        int value = 0;
        int rc = s_abi.hud_is_dynamic(&value);
        dynamic = value;
        return rc;
    }

    public static int blunder_hud_set_bool(string name, int value)
    {
        EnsureRegistered();
        byte[] nameUtf8 = ToUtf8(name);
        fixed (byte* nPtr = nameUtf8)
        {
            return s_abi.hud_set_bool(nPtr, value);
        }
    }

    public static int blunder_hud_get_bool(string name, out int value)
    {
        EnsureRegistered();
        value = 0;
        int raw = 0;
        byte[] nameUtf8 = ToUtf8(name);
        fixed (byte* nPtr = nameUtf8)
        {
            int rc = s_abi.hud_get_bool(nPtr, &raw);
            value = raw;
            return rc;
        }
    }

    public static int blunder_hud_set_int(string name, int value)
    {
        EnsureRegistered();
        byte[] nameUtf8 = ToUtf8(name);
        fixed (byte* nPtr = nameUtf8)
        {
            return s_abi.hud_set_int(nPtr, value);
        }
    }

    public static int blunder_hud_get_int(string name, out int value)
    {
        EnsureRegistered();
        value = 0;
        int raw = 0;
        byte[] nameUtf8 = ToUtf8(name);
        fixed (byte* nPtr = nameUtf8)
        {
            int rc = s_abi.hud_get_int(nPtr, &raw);
            value = raw;
            return rc;
        }
    }

    public static int blunder_hud_set_float(string name, float value)
    {
        EnsureRegistered();
        byte[] nameUtf8 = ToUtf8(name);
        fixed (byte* nPtr = nameUtf8)
        {
            return s_abi.hud_set_float(nPtr, value);
        }
    }

    public static int blunder_hud_get_float(string name, out float value)
    {
        EnsureRegistered();
        value = 0f;
        float raw = 0f;
        byte[] nameUtf8 = ToUtf8(name);
        fixed (byte* nPtr = nameUtf8)
        {
            int rc = s_abi.hud_get_float(nPtr, &raw);
            value = raw;
            return rc;
        }
    }

    public static int blunder_hud_set_string(string name, string value)
    {
        EnsureRegistered();
        byte[] nameUtf8 = ToUtf8(name);
        byte[] valUtf8 = ToUtf8(value);
        fixed (byte* nPtr = nameUtf8)
        fixed (byte* vPtr = valUtf8)
        {
            return s_abi.hud_set_string(nPtr, vPtr);
        }
    }

    public static int blunder_hud_get_string(string name, out string value)
    {
        EnsureRegistered();
        value = "";
        byte[] nameUtf8 = ToUtf8(name);
        byte[] buf = new byte[1024];
        fixed (byte* nPtr = nameUtf8)
        fixed (byte* bPtr = buf)
        {
            int rc = s_abi.hud_get_string(nPtr, bPtr, buf.Length);
            if (rc != Ok)
            {
                return rc;
            }

            value = DecodeCString(buf);
            return rc;
        }
    }

    public static int blunder_hud_set_image(string name, string contentRelativePath)
    {
        EnsureRegistered();
        byte[] nameUtf8 = ToUtf8(name);
        byte[] pathUtf8 = ToUtf8(contentRelativePath);
        fixed (byte* nPtr = nameUtf8)
        fixed (byte* pPtr = pathUtf8)
        {
            return s_abi.hud_set_image(nPtr, pPtr);
        }
    }

    public static int blunder_hud_poll_callback(out string name, out string arg, out int hasEvent)
    {
        EnsureRegistered();
        name = "";
        arg = "";
        hasEvent = 0;
        byte[] nameBuf = new byte[128];
        byte[] argBuf = new byte[512];
        int has = 0;
        fixed (byte* nPtr = nameBuf)
        fixed (byte* aPtr = argBuf)
        {
            int rc = s_abi.hud_poll_callback(nPtr, nameBuf.Length, aPtr, argBuf.Length, &has);
            if (rc != Ok)
            {
                return rc;
            }

            hasEvent = has;
            if (has != 0)
            {
                name = DecodeCString(nameBuf);
                arg = DecodeCString(argBuf);
            }

            return rc;
        }
    }

    static string DecodeCString(byte[] bytes)
    {
        int len = Array.IndexOf(bytes, (byte)0);
        if (len < 0)
        {
            len = bytes.Length;
        }

        return len == 0 ? "" : Encoding.UTF8.GetString(bytes, 0, len);
    }

    static byte[] ToUtf8(string value)
    {
        if (string.IsNullOrEmpty(value))
        {
            return [0];
        }

        int byteCount = Encoding.UTF8.GetByteCount(value);
        byte[] buffer = new byte[byteCount + 1];
        Encoding.UTF8.GetBytes(value, buffer.AsSpan(0, byteCount));
        return buffer;
    }
}
