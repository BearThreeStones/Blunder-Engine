#pragma once

#include <stdint.h>

#if defined(_WIN32) || defined(_WIN64)
#  if defined(BLUNDER_ENGINE_C_EXPORTS)
#    define BLUNDER_ENGINE_C_API __declspec(dllexport)
#  elif defined(BLUNDER_ENGINE_C_DLL)
#    define BLUNDER_ENGINE_C_API __declspec(dllimport)
#  else
#    define BLUNDER_ENGINE_C_API
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  if defined(BLUNDER_ENGINE_C_EXPORTS) || defined(BLUNDER_ENGINE_C_DLL)
#    define BLUNDER_ENGINE_C_API __attribute__((visibility("default")))
#  else
#    define BLUNDER_ENGINE_C_API
#  endif
#else
#  define BLUNDER_ENGINE_C_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define BLUNDER_ENGINE_C_ABI_VERSION 25

typedef uint64_t BlunderObjectId;
typedef uint64_t BlunderBehaviourId;

enum BlunderEngineResult {
  BLUNDER_ENGINE_OK = 0,
  BLUNDER_ENGINE_ERROR = 1,
};

BLUNDER_ENGINE_C_API int blunder_engine_abi_version(void);

BLUNDER_ENGINE_C_API BlunderObjectId blunder_object_create(void);
BLUNDER_ENGINE_C_API int blunder_object_destroy(BlunderObjectId id);
BLUNDER_ENGINE_C_API int blunder_object_is_valid(BlunderObjectId id);

BLUNDER_ENGINE_C_API int blunder_object_set_bool_property(BlunderObjectId id,
                                                          const char* class_name,
                                                          const char* property_name,
                                                          int value);
BLUNDER_ENGINE_C_API int blunder_object_get_bool_property(BlunderObjectId id,
                                                          const char* class_name,
                                                          const char* property_name,
                                                          int* out_value);

BLUNDER_ENGINE_C_API BlunderBehaviourId
blunder_object_add_behaviour(BlunderObjectId id, const char* type_name);
BLUNDER_ENGINE_C_API int blunder_object_remove_behaviour(
    BlunderObjectId id, BlunderBehaviourId behaviour_id);
BLUNDER_ENGINE_C_API int blunder_object_behaviour_count(BlunderObjectId id);
BLUNDER_ENGINE_C_API BlunderBehaviourId
blunder_object_behaviour_id_at(BlunderObjectId id, int index);
BLUNDER_ENGINE_C_API int blunder_object_set_behaviour_peer(
    BlunderObjectId id, BlunderBehaviourId behaviour_id, void* peer);
BLUNDER_ENGINE_C_API void* blunder_object_get_behaviour_peer(
    BlunderObjectId id, BlunderBehaviourId behaviour_id);

BLUNDER_ENGINE_C_API int blunder_object_set_vec3_property(
    BlunderObjectId id, const char* class_name, const char* property_name,
    float x, float y, float z);
BLUNDER_ENGINE_C_API int blunder_object_get_vec3_property(
    BlunderObjectId id, const char* class_name, const char* property_name,
    float* x, float* y, float* z);

/// Quat ClassDB properties. Components are glm .x/.y/.z/.w (same as Inspector
/// quat_x..w). Native constructs `Quat(w, x, y, z)` — do not memcpy glm::quat.
BLUNDER_ENGINE_C_API int blunder_object_set_quat_property(
    BlunderObjectId id, const char* class_name, const char* property_name,
    float x, float y, float z, float w);
BLUNDER_ENGINE_C_API int blunder_object_get_quat_property(
    BlunderObjectId id, const char* class_name, const char* property_name,
    float* x, float* y, float* z, float* w);

typedef void (*BlunderTickHook)(void* script_peer, float delta_time);
typedef void (*BlunderReadyHook)(void* script_peer);
typedef void (*BlunderDestroyHook)(void* script_peer);
BLUNDER_ENGINE_C_API int blunder_lifecycle_set_tick_hook(
    const char* class_name, BlunderTickHook hook);
BLUNDER_ENGINE_C_API int blunder_lifecycle_set_ready_hook(
    const char* class_name, BlunderReadyHook hook);
BLUNDER_ENGINE_C_API int blunder_lifecycle_set_destroy_hook(
    const char* class_name, BlunderDestroyHook hook);
BLUNDER_ENGINE_C_API int blunder_lifecycle_clear_hooks(void);
// Invoke Ready/Tick/Destroy against the ObjectDB that owns this C-ABI image
// (process-linked static, or SHARED for Approach A / single-image hosts).
// In-process CoreCLR uses registered BlunderNativeAbi pointers — not DllImport.
BLUNDER_ENGINE_C_API int blunder_lifecycle_invoke_ready(BlunderObjectId id);
BLUNDER_ENGINE_C_API int blunder_lifecycle_invoke_tick(BlunderObjectId id,
                                                       float delta_time);
BLUNDER_ENGINE_C_API int blunder_lifecycle_invoke_destroy(BlunderObjectId id);

BLUNDER_ENGINE_C_API int blunder_gameplay_input_get_move(float* out_x,
                                                         float* out_y);
BLUNDER_ENGINE_C_API int blunder_gameplay_input_was_jump_pressed(
    int* out_pressed);
BLUNDER_ENGINE_C_API int blunder_gameplay_input_get_mouse_delta(float* out_x,
                                                                float* out_y);
BLUNDER_ENGINE_C_API int blunder_gameplay_input_get_pan(float* out_x,
                                                        float* out_y);
BLUNDER_ENGINE_C_API int blunder_gameplay_input_get_pad(float* out_x,
                                                        float* out_y,
                                                        int* out_active);
BLUNDER_ENGINE_C_API int blunder_gameplay_input_set_locomotion(
    float move_x, float move_y, float aim_x, float aim_y, int active);
BLUNDER_ENGINE_C_API int blunder_gameplay_input_is_key_down(
    int sdl_scancode, int* out_down, int* out_virtual_active);

typedef uint32_t BlunderMessageId;

typedef struct BlunderMessageArg {
  uint8_t kind;
  uint8_t _padding[7];
  union {
    uint8_t b;
    int64_t i;
    float f;
    BlunderObjectId object_id;
  };
} BlunderMessageArg;

typedef void (*BlunderMessageHook)(void* peer, BlunderMessageId id,
                                   const BlunderMessageArg* args, int argc);

BLUNDER_ENGINE_C_API int blunder_message_register(const char* name,
                                                  BlunderMessageId* out_id);
BLUNDER_ENGINE_C_API int blunder_message_send(BlunderObjectId target,
                                              BlunderMessageId id,
                                              const BlunderMessageArg* args,
                                              int argc);
BLUNDER_ENGINE_C_API int blunder_message_set_hook(BlunderMessageHook hook);
BLUNDER_ENGINE_C_API int blunder_message_clear_hook(void);

typedef void (*BlunderPoseAppliedHook)(BlunderObjectId object_id, void* userdata);

BLUNDER_ENGINE_C_API int blunder_animation_player_play(BlunderObjectId id,
                                                       const char* clip_name);
BLUNDER_ENGINE_C_API int blunder_animation_player_play_with_fade(
    BlunderObjectId id, const char* clip_name, float fade_seconds);
BLUNDER_ENGINE_C_API int blunder_animation_player_stop(BlunderObjectId id);
BLUNDER_ENGINE_C_API int blunder_animation_player_set_slot(BlunderObjectId id,
                                                           int slot_index,
                                                           const char* clip_name);
BLUNDER_ENGINE_C_API int blunder_animation_player_get_slot(BlunderObjectId id,
                                                           int slot_index,
                                                           char* out_name,
                                                           int name_capacity);
BLUNDER_ENGINE_C_API int blunder_animation_player_set_blend_weight(
    BlunderObjectId id, float weight);
BLUNDER_ENGINE_C_API int blunder_animation_player_get_blend_weight(
    BlunderObjectId id, float* out_weight);
BLUNDER_ENGINE_C_API int blunder_animation_player_set_time_scale(
    BlunderObjectId id, float scale);
BLUNDER_ENGINE_C_API int blunder_animation_player_get_time_scale(
    BlunderObjectId id, float* out_scale);
BLUNDER_ENGINE_C_API int blunder_animation_player_set_loop(BlunderObjectId id,
                                                           int loop);
BLUNDER_ENGINE_C_API int blunder_animation_player_get_playback_position(
    BlunderObjectId id, float* out_position);
BLUNDER_ENGINE_C_API int blunder_animation_player_get_clip_length(
    BlunderObjectId id, float* out_length);
BLUNDER_ENGINE_C_API int blunder_animation_player_add_pose_applied_listener(
    BlunderObjectId id, BlunderPoseAppliedHook hook, void* userdata);
BLUNDER_ENGINE_C_API int blunder_animation_player_clear_pose_applied_listeners(
    BlunderObjectId id);

BLUNDER_ENGINE_C_API int blunder_animation_tree_set_active(BlunderObjectId id,
                                                           int active);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_active(BlunderObjectId id,
                                                           int* out_active);
BLUNDER_ENGINE_C_API int blunder_animation_tree_travel(BlunderObjectId id,
                                                       const char* state_name);
BLUNDER_ENGINE_C_API int blunder_animation_tree_start(BlunderObjectId id,
                                                      const char* state_name);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_blend_space_scalar(
    BlunderObjectId id, const char* node_name, float scalar);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_blend_space_scalar(
    BlunderObjectId id, const char* node_name, float* out_scalar);
BLUNDER_ENGINE_C_API int blunder_animation_tree_request_one_shot(
    BlunderObjectId id, const char* clip_name);
BLUNDER_ENGINE_C_API int blunder_animation_tree_play(BlunderObjectId id,
                                                     const char* clip_name);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_add2_weight(
    BlunderObjectId id, float weight);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_add2_weight(
    BlunderObjectId id, float* out_weight);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_blend_space_2d_param(
    BlunderObjectId id, const char* node_name, float x, float y);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_blend_space_2d_param(
    BlunderObjectId id, const char* node_name, float* out_x, float* out_y);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_asset_guid(
    BlunderObjectId id, const char* guid);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_asset_guid(
    BlunderObjectId id, char* out_guid, int guid_capacity);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_tree_param_bool(
    BlunderObjectId id, const char* name, int value);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_tree_param_bool(
    BlunderObjectId id, const char* name, int* out_value);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_tree_param_float(
    BlunderObjectId id, const char* name, float value);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_tree_param_float(
    BlunderObjectId id, const char* name, float* out_value);

BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_count(BlunderObjectId id,
                                                         int* out_count);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_enabled(
    BlunderObjectId id, int index, int enabled);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_enabled(
    BlunderObjectId id, int index, int* out_enabled);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_move(BlunderObjectId id,
                                                        int from_index,
                                                        int to_index);

BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_paper_mouth_open_amount(
    BlunderObjectId id, int index, float open_amount);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_paper_mouth_open_amount(
    BlunderObjectId id, int index, float* out_open_amount);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_paper_mouth_bone_name(
    BlunderObjectId id, int index, const char* bone_name);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_paper_mouth_bone_name(
    BlunderObjectId id, int index, char* out_bone_name, int name_capacity);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_attach_bone_name(
    BlunderObjectId id, int index, const char* bone_name);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_attach_bone_name(
    BlunderObjectId id, int index, char* out_bone_name, int name_capacity);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_attach_child_object_id(
    BlunderObjectId id, int index, BlunderObjectId child_object_id);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_attach_child_object_id(
    BlunderObjectId id, int index, BlunderObjectId* out_child_object_id);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_look_at_target(
    BlunderObjectId id, int index, float x, float y, float z);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_look_at_target(
    BlunderObjectId id, int index, float* out_x, float* out_y, float* out_z);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_look_at_bone_name(
    BlunderObjectId id, int index, const char* bone_name);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_look_at_bone_name(
    BlunderObjectId id, int index, char* out_bone_name, int name_capacity);

/// Method-track query surface (Edit markers / tooling). Product dispatch uses Message.
BLUNDER_ENGINE_C_API int blunder_animation_player_get_method_key_count(
    BlunderObjectId id, const char* clip_name, int* out_count);
BLUNDER_ENGINE_C_API int blunder_animation_player_get_method_key(
    BlunderObjectId id, const char* clip_name, int index, char* out_name,
    int name_capacity, float* out_time);

typedef uint64_t BlunderSyncGroupId;

typedef struct BlunderSyncGroupFireInstruction {
  BlunderObjectId player_object_id;
  const char* clip_name;
  float seek_seconds;
  uint8_t has_seek;
  uint8_t _padding[3];
} BlunderSyncGroupFireInstruction;

BLUNDER_ENGINE_C_API BlunderSyncGroupId blunder_sync_group_create(void);
BLUNDER_ENGINE_C_API int blunder_sync_group_destroy(BlunderSyncGroupId id);
BLUNDER_ENGINE_C_API int blunder_sync_group_join(BlunderSyncGroupId id,
                                                 BlunderObjectId player_object_id);
BLUNDER_ENGINE_C_API int blunder_sync_group_leave(BlunderSyncGroupId id,
                                                 BlunderObjectId player_object_id);
BLUNDER_ENGINE_C_API int blunder_sync_group_fire(
    BlunderSyncGroupId id, const BlunderSyncGroupFireInstruction* instructions,
    int instruction_count);
BLUNDER_ENGINE_C_API int blunder_sync_group_fire_same_name(BlunderSyncGroupId id,
                                                          const char* clip_name);
BLUNDER_ENGINE_C_API int blunder_sync_group_fire_same_name_seek(
    BlunderSyncGroupId id, const char* clip_name, float seek_seconds);

BLUNDER_ENGINE_C_API int blunder_cine_enter(int suppress_gameplay_input);
BLUNDER_ENGINE_C_API int blunder_cine_end(void);
BLUNDER_ENGINE_C_API int blunder_cine_is_in_cine(int* out_value);
BLUNDER_ENGINE_C_API int blunder_cine_is_gameplay_input_suppressed(int* out_value);

/// Console severity for `blunder_log` (Log / Warning / Error).
enum BlunderLogSeverity {
  BLUNDER_LOG_SEVERITY_LOG = 0,
  BLUNDER_LOG_SEVERITY_WARNING = 1,
  BLUNDER_LOG_SEVERITY_ERROR = 2,
};

/// Append a Console Message (UTF-8 text; optional UTF-8 stack, may be null).
BLUNDER_ENGINE_C_API int blunder_log(int severity, const char* text,
                                     const char* stack);

enum BlunderPhysicsSweepShape {
  BLUNDER_PHYSICS_SWEEP_BOX = 0,
  BLUNDER_PHYSICS_SWEEP_SPHERE = 1,
  BLUNDER_PHYSICS_SWEEP_CAPSULE = 2,
};

typedef struct BlunderPhysicsRay {
  float ox;
  float oy;
  float oz;
  float dx;
  float dy;
  float dz;
  float max_distance;
  uint32_t mask;
  int collide_with_areas;
} BlunderPhysicsRay;

typedef struct BlunderPhysicsSweep {
  int shape;
  float ox;
  float oy;
  float oz;
  float qx;
  float qy;
  float qz;
  float qw;
  float hx;
  float hy;
  float hz;
  float sphere_radius;
  float capsule_radius;
  float capsule_half_height;
  float dx;
  float dy;
  float dz;
  float max_distance;
  uint32_t mask;
  int collide_with_areas;
} BlunderPhysicsSweep;

typedef struct BlunderPhysicsHit {
  BlunderObjectId object_id;
  float distance;
  float point_x;
  float point_y;
  float point_z;
  float normal_x;
  float normal_y;
  float normal_z;
  int hit;
  int is_area;
  char groups[256];
} BlunderPhysicsHit;

BLUNDER_ENGINE_C_API int blunder_physics_raycast(const BlunderPhysicsRay* ray,
                                                 BlunderPhysicsHit* out_hit);
BLUNDER_ENGINE_C_API int blunder_physics_shapecast(
    const BlunderPhysicsSweep* sweep, BlunderPhysicsHit* out_hit);

BLUNDER_ENGINE_C_API int blunder_object_add_group(BlunderObjectId id,
                                                  const char* name);
BLUNDER_ENGINE_C_API int blunder_object_remove_group(BlunderObjectId id,
                                                     const char* name);
BLUNDER_ENGINE_C_API int blunder_object_is_in_group(BlunderObjectId id,
                                                    const char* name,
                                                    int* out_value);
BLUNDER_ENGINE_C_API int blunder_object_group_count(BlunderObjectId id);
BLUNDER_ENGINE_C_API int blunder_object_group_at(BlunderObjectId id, int index,
                                                 char* out_name,
                                                 int name_capacity);
BLUNDER_ENGINE_C_API int blunder_find_objects_in_group(const char* name,
                                                       BlunderObjectId* out_ids,
                                                       int capacity,
                                                       int* out_count);

BLUNDER_ENGINE_C_API int blunder_object_has_character_controller(
    BlunderObjectId id, int* out_value);
BLUNDER_ENGINE_C_API int blunder_character_controller_move_and_slide(
    BlunderObjectId id);
BLUNDER_ENGINE_C_API int blunder_character_controller_set_velocity(
    BlunderObjectId id, float x, float y, float z);
BLUNDER_ENGINE_C_API int blunder_character_controller_get_velocity(
    BlunderObjectId id, float* x, float* y, float* z);
BLUNDER_ENGINE_C_API int blunder_character_controller_is_on_floor(
    BlunderObjectId id, int* out_value);
BLUNDER_ENGINE_C_API int blunder_character_controller_is_on_wall(
    BlunderObjectId id, int* out_value);
BLUNDER_ENGINE_C_API int blunder_character_controller_is_on_ceiling(
    BlunderObjectId id, int* out_value);

BLUNDER_ENGINE_C_API int blunder_scene_find_object(const char* name,
                                                   BlunderObjectId* out_id);
BLUNDER_ENGINE_C_API int blunder_object_get_name(BlunderObjectId id,
                                                 char* out_name,
                                                 int name_capacity);
BLUNDER_ENGINE_C_API int blunder_object_get_parent(
    BlunderObjectId id, BlunderObjectId* out_parent_id);
BLUNDER_ENGINE_C_API int blunder_object_child_count(BlunderObjectId id);
BLUNDER_ENGINE_C_API int blunder_object_child_at(BlunderObjectId id, int index,
                                                 BlunderObjectId* out_child_id);
BLUNDER_ENGINE_C_API int blunder_object_get_world_position(BlunderObjectId id,
                                                           float* x, float* y,
                                                           float* z);

BLUNDER_ENGINE_C_API int blunder_debug_draw_line(
    float ax, float ay, float az, float bx, float by, float bz, float r,
    float g, float b, float a, float duration_s, float width_px);
BLUNDER_ENGINE_C_API int blunder_debug_draw_ray(
    float ox, float oy, float oz, float dx, float dy, float dz, float r,
    float g, float b, float a, float duration_s, float width_px);
BLUNDER_ENGINE_C_API int blunder_debug_draw_arrow(
    float ax, float ay, float az, float bx, float by, float bz, float r,
    float g, float b, float a, float duration_s, float width_px);
BLUNDER_ENGINE_C_API int blunder_debug_draw_wire_box(
    float cx, float cy, float cz, float sx, float sy, float sz, float r,
    float g, float b, float a, float duration_s, float width_px);
BLUNDER_ENGINE_C_API int blunder_debug_draw_wire_sphere(
    float cx, float cy, float cz, float radius, float r, float g, float b,
    float a, float duration_s, float width_px);
BLUNDER_ENGINE_C_API int blunder_debug_draw_wire_capsule(
    float ax, float ay, float az, float bx, float by, float bz, float radius,
    float r, float g, float b, float a, float duration_s, float width_px);
BLUNDER_ENGINE_C_API int blunder_debug_draw_cross(
    float px, float py, float pz, float size, float r, float g, float b,
    float a, float duration_s, float width_px);
BLUNDER_ENGINE_C_API int blunder_debug_draw_set_ingame_enabled(int enabled);
BLUNDER_ENGINE_C_API int blunder_debug_draw_get_ingame_enabled(int* out_enabled);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_spring_bone_root_bone_name(
    BlunderObjectId id, int index, const char* bone_name);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_spring_bone_root_bone_name(
    BlunderObjectId id, int index, char* out_bone_name, int name_capacity);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_spring_bone_end_bone_name(
    BlunderObjectId id, int index, const char* bone_name);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_spring_bone_end_bone_name(
    BlunderObjectId id, int index, char* out_bone_name, int name_capacity);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_spring_bone_stiffness(
    BlunderObjectId id, int index, float stiffness);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_spring_bone_stiffness(
    BlunderObjectId id, int index, float* out_stiffness);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_spring_bone_drag(
    BlunderObjectId id, int index, float drag);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_spring_bone_drag(
    BlunderObjectId id, int index, float* out_drag);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_spring_bone_gravity(
    BlunderObjectId id, int index, float x, float y, float z);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_spring_bone_gravity(
    BlunderObjectId id, int index, float* out_x, float* out_y, float* out_z);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_set_spring_bone_end_length(
    BlunderObjectId id, int index, float length);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_get_spring_bone_end_length(
    BlunderObjectId id, int index, float* out_length);

BLUNDER_ENGINE_C_API int blunder_object_set_world_position(BlunderObjectId id, float x,
                                                           float y, float z);
BLUNDER_ENGINE_C_API int blunder_camera_set_view(BlunderObjectId id, float fov_degrees,
                                                 float near_clip, float far_clip,
                                                 int dof_enabled, float dof_near,
                                                 float dof_transition, float dof_amount);
BLUNDER_ENGINE_C_API int blunder_camera_get_view(BlunderObjectId id,
                                                 float* out_fov_degrees,
                                                 float* out_near_clip,
                                                 float* out_far_clip,
                                                 int* out_dof_enabled,
                                                 float* out_dof_near,
                                                 float* out_dof_transition,
                                                 float* out_dof_amount);
BLUNDER_ENGINE_C_API int blunder_camera_get_follow(
    BlunderObjectId id, float* out_floats_16, int* out_flags_2, char* out_mode,
    int mode_cap, char* out_primary_group, int primary_cap,
    char* out_secondary_group, int secondary_cap);
BLUNDER_ENGINE_C_API int blunder_tether_get_config(
    BlunderObjectId id, float* out_floats_7, int* out_flags_2,
    char* out_primary_group, int primary_cap, char* out_handler_group,
    int handler_cap, char* out_pivot_group, int pivot_cap,
    char* out_anchor_entity, int anchor_cap);
BLUNDER_ENGINE_C_API int blunder_gameplay_input_get_frame_id(
    uint64_t* out_frame_id);
BLUNDER_ENGINE_C_API int blunder_gameplay_input_get_settings(
    float* out_floats_4, char* out_cursor_mode, int mode_cap);
BLUNDER_ENGINE_C_API int blunder_scene_create_object(
    const char* name, float x, float y, float z, float qx, float qy, float qz, float qw,
    float sx, float sy, float sz, BlunderObjectId* out_id);
BLUNDER_ENGINE_C_API int blunder_label3d_show(BlunderObjectId id, const char* text,
                                              float height, float duration);
BLUNDER_ENGINE_C_API int blunder_character_controller_move_displacement(
    BlunderObjectId id, float x, float y, float z);
BLUNDER_ENGINE_C_API int blunder_game_shell_get_state(int* out_screen, int* out_ending,
                                                      float* out_blend);
BLUNDER_ENGINE_C_API int blunder_game_shell_command(int op, float dt);

BLUNDER_ENGINE_C_API int blunder_animation_tree_set_time_seek_request(
    BlunderObjectId id, float seconds);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_time_seek_request(
    BlunderObjectId id, float* out_seconds);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_time_seek_explicit_elapse(
    BlunderObjectId id, int enabled);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_time_seek_explicit_elapse(
    BlunderObjectId id, int* out_enabled);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_blend2_clips(
    BlunderObjectId id, const char* node_name, const char* clip_a,
    const char* clip_b);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_blend2_amount(
    BlunderObjectId id, const char* node_name, float amount);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_blend2_amount(
    BlunderObjectId id, const char* node_name, float* out_amount);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_blend2_bone_filter_enabled(
    BlunderObjectId id, const char* node_name, int enabled);
BLUNDER_ENGINE_C_API int blunder_animation_tree_add_blend2_bone_filter_bone(
    BlunderObjectId id, const char* node_name, const char* bone);
BLUNDER_ENGINE_C_API int blunder_animation_tree_clear_blend2_bone_filter(
    BlunderObjectId id, const char* node_name);
BLUNDER_ENGINE_C_API int blunder_animation_tree_add_blend_space_point(
    BlunderObjectId id, const char* node_name, const char* clip_name,
    float scalar);
BLUNDER_ENGINE_C_API int blunder_animation_tree_add_blend_space_2d_point(
    BlunderObjectId id, const char* node_name, const char* clip_name, float x,
    float y);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_state_clip(
    BlunderObjectId id, const char* state_name, const char* clip_name);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_state_blend_space(
    BlunderObjectId id, const char* state_name, const char* node_name);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_state_blend_space_2d(
    BlunderObjectId id, const char* state_name, const char* node_name);
BLUNDER_ENGINE_C_API int blunder_animation_tree_set_state_blend2(
    BlunderObjectId id, const char* state_name, const char* node_name);
BLUNDER_ENGINE_C_API int blunder_animation_tree_get_current_state(
    BlunderObjectId id, char* out_name, int name_capacity);
BLUNDER_ENGINE_C_API int blunder_skeleton_modifier_add(BlunderObjectId id,
                                                       const char* type_name,
                                                       int* out_index);

typedef struct BlunderWalkDrive {
  float follower_cap;
  float accel;
  float turn_angle;
  float turn_full;
  float walk_match;
  float run_factor;
  float move_gate;
  float tether_max;
  float sag_gone;
  float spring_power;
  float leader_walk;
  float pull_start;
  float pull_full;
  float leader_pull_cap;
  float slide_cap;
  float pull_back_past;
  float yank_fall;
  float catch_up_distance;
  float catch_up_ramp;
  float camera_close;
  float camera_far;
  float camera_zoom_near;
  float camera_tether_max;
  int pose;
  int ice;
  float stick_x;
  float stick_y;
  int use_stick;
  float stamina;
  int fallen;
  int use_stamina;
} BlunderWalkDrive;

BLUNDER_ENGINE_C_API int blunder_walk_submit(const BlunderWalkDrive* drive);
/// Generic polyline. `point_count` < 0 keeps the current points.
BLUNDER_ENGINE_C_API int blunder_line3d_set(BlunderObjectId id, int slot,
                                            int visible, float width, float r,
                                            float g, float b, float a,
                                            int point_count, const float* xyz);
BLUNDER_ENGINE_C_API int blunder_line3d_path_length(BlunderObjectId id, int slot,
                                                    float* out_length);

BLUNDER_ENGINE_C_API int blunder_audio_set_bus_volumes(float master, float music,
                                                       float ambience, float sfx,
                                                       float ui);
BLUNDER_ENGINE_C_API int blunder_audio_get_bus_volumes(float* out_master,
                                                       float* out_music,
                                                       float* out_ambience,
                                                       float* out_sfx,
                                                       float* out_ui);
BLUNDER_ENGINE_C_API int blunder_audio_get_stats(
    int* out_placed_sources, int* out_music_layers, int* out_music_zones,
    int* out_active_zone, int* out_playing_count);
BLUNDER_ENGINE_C_API int blunder_particles_get_stats(int* out_particles_alive,
                                                     int* out_multimesh_active,
                                                     int* out_collision_boxes);
BLUNDER_ENGINE_C_API int blunder_gpu_particle_configure(
    BlunderObjectId id, int amount, float lifetime, float base_size,
    float min_speed, float max_speed, float gravity_z);
BLUNDER_ENGINE_C_API int blunder_gpu_particle_set_emitting(BlunderObjectId id,
                                                           int emitting,
                                                           float amount_ratio);
BLUNDER_ENGINE_C_API int blunder_gpu_particle_set_collision_box(
    BlunderObjectId id, float hx, float hy, float hz, float ox, float oy,
    float oz);
BLUNDER_ENGINE_C_API int blunder_multimesh_configure(BlunderObjectId id,
                                                     int capacity,
                                                     float life_duration,
                                                     float y_offset);
BLUNDER_ENGINE_C_API int blunder_multimesh_stamp(BlunderObjectId id, float x,
                                                 float y, float z, float size,
                                                 float min_spacing);
BLUNDER_ENGINE_C_API int blunder_world_content_get_item_state(int item_id,
                                                              int* out_state);
BLUNDER_ENGINE_C_API int blunder_world_content_set_item_state(int item_id,
                                                              int state);
BLUNDER_ENGINE_C_API int blunder_world_content_get_gate_opened(int* out_opened);
BLUNDER_ENGINE_C_API int blunder_world_content_set_gate_opened(int opened);
BLUNDER_ENGINE_C_API int blunder_world_content_show_label(
    const char* entity_name, const char* text, float duration_s);
BLUNDER_ENGINE_C_API int blunder_game_shell_show_subtitle(
    const char* text_or_key, float duration_s);
BLUNDER_ENGINE_C_API int blunder_localization_tr(const char* key,
                                                 char* out_buf, int capacity);
typedef void (*BlunderFlowHook)(float delta_time);
/// Drive the existing player shell, fade, pause, and audio player.
/// Pause does not lock the editor fly camera.
BLUNDER_ENGINE_C_API int blunder_flow_set_hook(BlunderFlowHook hook);
BLUNDER_ENGINE_C_API int blunder_shell_active(int* out_active);
BLUNDER_ENGINE_C_API int blunder_shell_get_screen(int* out_screen);
BLUNDER_ENGINE_C_API int blunder_shell_set_screen(int screen);
BLUNDER_ENGINE_C_API int blunder_shell_set_fade(float alpha);
BLUNDER_ENGINE_C_API int blunder_shell_set_body(const char* text);
BLUNDER_ENGINE_C_API int blunder_shell_set_hold(int hold);
BLUNDER_ENGINE_C_API int blunder_shell_set_ending(int active);
BLUNDER_ENGINE_C_API int blunder_shell_set_subtitle(const char* text,
                                                   float seconds);
BLUNDER_ENGINE_C_API int blunder_shell_take_command(int* out_command);
BLUNDER_ENGINE_C_API int blunder_shell_set_quit_label(const char* text);
BLUNDER_ENGINE_C_API int blunder_shell_prefs_line(char* out, int capacity);
BLUNDER_ENGINE_C_API int blunder_shell_save_directory(char* out, int capacity);
BLUNDER_ENGINE_C_API int blunder_shell_quit(void);
BLUNDER_ENGINE_C_API int blunder_shell_set_flag(int kind, int value);
BLUNDER_ENGINE_C_API int blunder_shell_query(int kind, int* out_int, float* out_float);
BLUNDER_ENGINE_C_API int blunder_play_set_paused(int paused);
BLUNDER_ENGINE_C_API int blunder_audio_play(const char* key, int bus, float x,
                                            float y, float z, int spatial,
                                            int loop);
BLUNDER_ENGINE_C_API int blunder_object_get_bone_world_transform(
    BlunderObjectId id, const char* bone_name, float* out_pos_3,
    float* out_rot_4);
BLUNDER_ENGINE_C_API int blunder_object_get_bone_world_rest_transform(
    BlunderObjectId id, const char* bone_name, float* out_pos_3,
    float* out_rot_4);
BLUNDER_ENGINE_C_API int blunder_camera_cycle_debug_override(
    char* out_name, int name_cap, float* out_fov_degrees);
BLUNDER_ENGINE_C_API int blunder_camera_get_debug_override(
    int* out_active, char* out_name, int name_cap, float* out_fov_degrees);
BLUNDER_ENGINE_C_API int blunder_shell_play_video(const char* virtual_path,
                                                  int loop);
BLUNDER_ENGINE_C_API int blunder_shell_stop_video(void);
BLUNDER_ENGINE_C_API int blunder_shell_set_world_prompt(
    int slot, int visible, const char* texture_path,
    float wx, float wy, float wz, float size_px);
BLUNDER_ENGINE_C_API int blunder_shell_peek_requests(uint32_t* out_mask);
BLUNDER_ENGINE_C_API int blunder_shell_ack_request(uint32_t mask, int succeeded);
BLUNDER_ENGINE_C_API int blunder_shell_request_action(uint32_t mask);
BLUNDER_ENGINE_C_API int blunder_hud_is_dynamic(int* out_dynamic);
BLUNDER_ENGINE_C_API int blunder_hud_set_bool(const char* name, int value);
BLUNDER_ENGINE_C_API int blunder_hud_get_bool(const char* name, int* out_value);
BLUNDER_ENGINE_C_API int blunder_hud_set_int(const char* name, int value);
BLUNDER_ENGINE_C_API int blunder_hud_get_int(const char* name, int* out_value);
BLUNDER_ENGINE_C_API int blunder_hud_set_float(const char* name, float value);
BLUNDER_ENGINE_C_API int blunder_hud_get_float(const char* name, float* out_value);
BLUNDER_ENGINE_C_API int blunder_hud_set_string(const char* name, const char* value);
BLUNDER_ENGINE_C_API int blunder_hud_get_string(const char* name, char* out_buf,
                                                int capacity);
BLUNDER_ENGINE_C_API int blunder_hud_set_image(const char* name,
                                               const char* content_rel_path);
BLUNDER_ENGINE_C_API int blunder_hud_poll_callback(char* out_name, int name_cap,
                                                   char* out_arg, int arg_cap,
                                                   int* out_has_event);

typedef void (*BlunderPtrCallFn)(void* instance, const void** args, void* ret);
BLUNDER_ENGINE_C_API int blunder_ptrcall(const char* class_name,
                                         const char* method_name,
                                         BlunderObjectId id, const void** args,
                                         void* ret);

// Function-pointer table mirroring Blunder.Api NativeAbi.cs C-ABI v22 entry points.
// Hosts register this into ScriptHost so managed code shares one ObjectDB image.
typedef struct BlunderNativeAbi {
  int (*engine_abi_version)(void);
  BlunderObjectId (*object_create)(void);
  int (*object_destroy)(BlunderObjectId id);
  int (*object_is_valid)(BlunderObjectId id);
  int (*object_set_bool_property)(BlunderObjectId id, const char* class_name,
                                  const char* property_name, int value);
  int (*object_get_bool_property)(BlunderObjectId id, const char* class_name,
                                  const char* property_name, int* out_value);
  BlunderBehaviourId (*object_add_behaviour)(BlunderObjectId id,
                                             const char* type_name);
  int (*object_remove_behaviour)(BlunderObjectId id,
                                 BlunderBehaviourId behaviour_id);
  int (*object_behaviour_count)(BlunderObjectId id);
  BlunderBehaviourId (*object_behaviour_id_at)(BlunderObjectId id, int index);
  int (*object_set_behaviour_peer)(BlunderObjectId id,
                                   BlunderBehaviourId behaviour_id, void* peer);
  void* (*object_get_behaviour_peer)(BlunderObjectId id,
                                     BlunderBehaviourId behaviour_id);
  int (*object_set_vec3_property)(BlunderObjectId id, const char* class_name,
                                  const char* property_name, float x, float y,
                                  float z);
  int (*object_get_vec3_property)(BlunderObjectId id, const char* class_name,
                                  const char* property_name, float* x, float* y,
                                  float* z);
  int (*object_set_quat_property)(BlunderObjectId id, const char* class_name,
                                  const char* property_name, float x, float y,
                                  float z, float w);
  int (*object_get_quat_property)(BlunderObjectId id, const char* class_name,
                                  const char* property_name, float* x, float* y,
                                  float* z, float* w);
  int (*lifecycle_set_tick_hook)(const char* class_name, BlunderTickHook hook);
  int (*lifecycle_set_ready_hook)(const char* class_name, BlunderReadyHook hook);
  int (*lifecycle_clear_hooks)(void);
  int (*gameplay_input_get_move)(float* out_x, float* out_y);
  int (*gameplay_input_was_jump_pressed)(int* out_pressed);
  int (*message_register)(const char* name, BlunderMessageId* out_id);
  int (*message_send)(BlunderObjectId target, BlunderMessageId id,
                      const BlunderMessageArg* args, int argc);
  int (*message_set_hook)(BlunderMessageHook hook);
  int (*message_clear_hook)(void);
  int (*animation_player_play)(BlunderObjectId id, const char* clip_name);
  int (*animation_player_play_with_fade)(BlunderObjectId id,
                                         const char* clip_name,
                                         float fade_seconds);
  int (*animation_player_stop)(BlunderObjectId id);
  int (*animation_player_set_slot)(BlunderObjectId id, int slot_index,
                                   const char* clip_name);
  int (*animation_player_get_slot)(BlunderObjectId id, int slot_index,
                                   char* out_name, int name_capacity);
  int (*animation_player_set_blend_weight)(BlunderObjectId id, float weight);
  int (*animation_player_get_blend_weight)(BlunderObjectId id,
                                           float* out_weight);
  int (*animation_player_set_time_scale)(BlunderObjectId id, float scale);
  int (*animation_player_get_time_scale)(BlunderObjectId id, float* out_scale);
  int (*animation_player_set_loop)(BlunderObjectId id, int loop);
  int (*animation_player_get_playback_position)(BlunderObjectId id,
                                              float* out_position);
  int (*animation_player_get_clip_length)(BlunderObjectId id,
                                          float* out_length);
  int (*animation_player_add_pose_applied_listener)(
      BlunderObjectId id, BlunderPoseAppliedHook hook, void* userdata);
  int (*animation_player_clear_pose_applied_listeners)(BlunderObjectId id);
  int (*animation_tree_set_active)(BlunderObjectId id, int active);
  int (*animation_tree_get_active)(BlunderObjectId id, int* out_active);
  int (*animation_tree_travel)(BlunderObjectId id, const char* state_name);
  int (*animation_tree_start)(BlunderObjectId id, const char* state_name);
  int (*animation_tree_set_blend_space_scalar)(BlunderObjectId id,
                                               const char* node_name,
                                               float scalar);
  int (*animation_tree_get_blend_space_scalar)(BlunderObjectId id,
                                               const char* node_name,
                                               float* out_scalar);
  int (*animation_tree_request_one_shot)(BlunderObjectId id,
                                         const char* clip_name);
  int (*animation_tree_set_add2_weight)(BlunderObjectId id, float weight);
  int (*animation_tree_get_add2_weight)(BlunderObjectId id, float* out_weight);
  int (*animation_tree_set_blend_space_2d_param)(BlunderObjectId id,
                                                 const char* node_name, float x,
                                                 float y);
  int (*animation_tree_get_blend_space_2d_param)(BlunderObjectId id,
                                                 const char* node_name,
                                                 float* out_x, float* out_y);
  int (*animation_tree_set_asset_guid)(BlunderObjectId id, const char* guid);
  int (*animation_tree_get_asset_guid)(BlunderObjectId id, char* out_guid,
                                       int guid_capacity);
  int (*animation_tree_set_tree_param_bool)(BlunderObjectId id, const char* name,
                                            int value);
  int (*animation_tree_get_tree_param_bool)(BlunderObjectId id, const char* name,
                                            int* out_value);
  int (*animation_tree_set_tree_param_float)(BlunderObjectId id,
                                             const char* name, float value);
  int (*animation_tree_get_tree_param_float)(BlunderObjectId id,
                                             const char* name,
                                             float* out_value);
  int (*skeleton_modifier_count)(BlunderObjectId id, int* out_count);
  int (*skeleton_modifier_set_enabled)(BlunderObjectId id, int index,
                                       int enabled);
  int (*skeleton_modifier_get_enabled)(BlunderObjectId id, int index,
                                       int* out_enabled);
  int (*skeleton_modifier_move)(BlunderObjectId id, int from_index,
                                int to_index);
  int (*skeleton_modifier_set_paper_mouth_open_amount)(BlunderObjectId id,
                                                       int index,
                                                       float open_amount);
  int (*skeleton_modifier_get_paper_mouth_open_amount)(BlunderObjectId id,
                                                       int index,
                                                       float* out_open_amount);
  int (*skeleton_modifier_set_paper_mouth_bone_name)(BlunderObjectId id,
                                                     int index,
                                                     const char* bone_name);
  int (*skeleton_modifier_get_paper_mouth_bone_name)(BlunderObjectId id,
                                                     int index,
                                                     char* out_bone_name,
                                                     int name_capacity);
  int (*skeleton_modifier_set_attach_bone_name)(BlunderObjectId id, int index,
                                                const char* bone_name);
  int (*skeleton_modifier_get_attach_bone_name)(BlunderObjectId id, int index,
                                                char* out_bone_name,
                                                int name_capacity);
  int (*skeleton_modifier_set_attach_child_object_id)(
      BlunderObjectId id, int index, BlunderObjectId child_object_id);
  int (*skeleton_modifier_get_attach_child_object_id)(
      BlunderObjectId id, int index, BlunderObjectId* out_child_object_id);
  int (*skeleton_modifier_set_look_at_target)(BlunderObjectId id, int index,
                                            float x, float y, float z);
  int (*skeleton_modifier_get_look_at_target)(BlunderObjectId id, int index,
                                              float* out_x, float* out_y,
                                              float* out_z);
  int (*skeleton_modifier_set_look_at_bone_name)(BlunderObjectId id, int index,
                                                 const char* bone_name);
  int (*skeleton_modifier_get_look_at_bone_name)(BlunderObjectId id, int index,
                                                 char* out_bone_name,
                                                 int name_capacity);
  int (*animation_player_get_method_key_count)(BlunderObjectId id,
                                               const char* clip_name,
                                               int* out_count);
  int (*animation_player_get_method_key)(BlunderObjectId id,
                                         const char* clip_name, int index,
                                         char* out_name, int name_capacity,
                                         float* out_time);
  BlunderSyncGroupId (*sync_group_create)(void);
  int (*sync_group_destroy)(BlunderSyncGroupId id);
  int (*sync_group_join)(BlunderSyncGroupId id, BlunderObjectId player_object_id);
  int (*sync_group_leave)(BlunderSyncGroupId id, BlunderObjectId player_object_id);
  int (*sync_group_fire)(BlunderSyncGroupId id,
                         const BlunderSyncGroupFireInstruction* instructions,
                         int instruction_count);
  int (*sync_group_fire_same_name)(BlunderSyncGroupId id, const char* clip_name);
  int (*sync_group_fire_same_name_seek)(BlunderSyncGroupId id,
                                        const char* clip_name,
                                        float seek_seconds);
  int (*cine_enter)(int suppress_gameplay_input);
  int (*cine_end)(void);
  int (*cine_is_in_cine)(int* out_value);
  int (*cine_is_gameplay_input_suppressed)(int* out_value);
  int (*log)(int severity, const char* text, const char* stack);
  int (*animation_tree_play)(BlunderObjectId id, const char* clip_name);
  int (*physics_raycast)(const BlunderPhysicsRay* ray, BlunderPhysicsHit* out_hit);
  int (*physics_shapecast)(const BlunderPhysicsSweep* sweep,
                           BlunderPhysicsHit* out_hit);
  int (*object_add_group)(BlunderObjectId id, const char* name);
  int (*object_remove_group)(BlunderObjectId id, const char* name);
  int (*object_is_in_group)(BlunderObjectId id, const char* name, int* out_value);
  int (*object_group_count)(BlunderObjectId id);
  int (*object_group_at)(BlunderObjectId id, int index, char* out_name,
                         int name_capacity);
  int (*find_objects_in_group)(const char* name, BlunderObjectId* out_ids,
                               int capacity, int* out_count);
  int (*object_has_character_controller)(BlunderObjectId id, int* out_value);
  int (*character_controller_move_and_slide)(BlunderObjectId id);
  int (*character_controller_set_velocity)(BlunderObjectId id, float x, float y,
                                           float z);
  int (*character_controller_get_velocity)(BlunderObjectId id, float* x, float* y,
                                           float* z);
  int (*character_controller_is_on_floor)(BlunderObjectId id, int* out_value);
  int (*character_controller_is_on_wall)(BlunderObjectId id, int* out_value);
  int (*character_controller_is_on_ceiling)(BlunderObjectId id, int* out_value);
  int (*scene_find_object)(const char* name, BlunderObjectId* out_id);
  int (*object_get_name)(BlunderObjectId id, char* out_name, int name_capacity);
  int (*object_get_parent)(BlunderObjectId id, BlunderObjectId* out_parent_id);
  int (*object_child_count)(BlunderObjectId id);
  int (*object_child_at)(BlunderObjectId id, int index,
                         BlunderObjectId* out_child_id);
  int (*object_get_world_position)(BlunderObjectId id, float* x, float* y,
                                   float* z);
  int (*debug_draw_line)(float ax, float ay, float az, float bx, float by,
                         float bz, float r, float g, float b, float a,
                         float duration_s, float width_px);
  int (*debug_draw_ray)(float ox, float oy, float oz, float dx, float dy,
                        float dz, float r, float g, float b, float a,
                        float duration_s, float width_px);
  int (*debug_draw_arrow)(float ax, float ay, float az, float bx, float by,
                          float bz, float r, float g, float b, float a,
                          float duration_s, float width_px);
  int (*debug_draw_wire_box)(float cx, float cy, float cz, float sx, float sy,
                             float sz, float r, float g, float b, float a,
                             float duration_s, float width_px);
  int (*debug_draw_wire_sphere)(float cx, float cy, float cz, float radius,
                                float r, float g, float b, float a,
                                float duration_s, float width_px);
  int (*debug_draw_wire_capsule)(float ax, float ay, float az, float bx,
                                 float by, float bz, float radius, float r,
                                 float g, float b, float a, float duration_s,
                                 float width_px);
  int (*debug_draw_cross)(float px, float py, float pz, float size, float r,
                          float g, float b, float a, float duration_s,
                          float width_px);
  int (*debug_draw_set_ingame_enabled)(int enabled);
  int (*debug_draw_get_ingame_enabled)(int* out_enabled);
  int (*skeleton_modifier_set_spring_bone_root_bone_name)(
      BlunderObjectId id, int index, const char* bone_name);
  int (*skeleton_modifier_get_spring_bone_root_bone_name)(
      BlunderObjectId id, int index, char* out_bone_name, int name_capacity);
  int (*skeleton_modifier_set_spring_bone_end_bone_name)(
      BlunderObjectId id, int index, const char* bone_name);
  int (*skeleton_modifier_get_spring_bone_end_bone_name)(
      BlunderObjectId id, int index, char* out_bone_name, int name_capacity);
  int (*skeleton_modifier_set_spring_bone_stiffness)(BlunderObjectId id,
                                                     int index, float stiffness);
  int (*skeleton_modifier_get_spring_bone_stiffness)(BlunderObjectId id,
                                                     int index,
                                                     float* out_stiffness);
  int (*skeleton_modifier_set_spring_bone_drag)(BlunderObjectId id, int index,
                                                float drag);
  int (*skeleton_modifier_get_spring_bone_drag)(BlunderObjectId id, int index,
                                                float* out_drag);
  int (*skeleton_modifier_set_spring_bone_gravity)(BlunderObjectId id, int index,
                                                   float x, float y, float z);
  int (*skeleton_modifier_get_spring_bone_gravity)(BlunderObjectId id, int index,
                                                   float* out_x, float* out_y,
                                                   float* out_z);
  int (*skeleton_modifier_set_spring_bone_end_length)(BlunderObjectId id,
                                                      int index, float length);
  int (*skeleton_modifier_get_spring_bone_end_length)(BlunderObjectId id,
                                                      int index,
                                                      float* out_length);
  int (*object_set_world_position)(BlunderObjectId id, float x, float y, float z);
  int (*camera_set_view)(BlunderObjectId id, float fov_degrees, float near_clip,
                         float far_clip, int dof_enabled, float dof_near,
                         float dof_transition, float dof_amount);
  int (*line3d_set)(BlunderObjectId id, int slot, int visible, float width,
                    float r, float g, float b, float a, int point_count,
                    const float* xyz);
  int (*scene_create_object)(const char* name, float x, float y, float z, float qx,
                             float qy, float qz, float qw, float sx, float sy,
                             float sz, BlunderObjectId* out_id);
  int (*label3d_show)(BlunderObjectId id, const char* text, float height,
                      float duration);
  int (*character_controller_move_displacement)(BlunderObjectId id, float x, float y,
                                                float z);
  int (*game_shell_get_state)(int* out_screen, int* out_ending, float* out_blend);
  int (*game_shell_command)(int op, float dt);
  int (*animation_tree_set_time_seek_request)(BlunderObjectId id, float seconds);
  int (*animation_tree_get_time_seek_request)(BlunderObjectId id,
                                              float* out_seconds);
  int (*animation_tree_set_time_seek_explicit_elapse)(BlunderObjectId id,
                                                      int enabled);
  int (*animation_tree_get_time_seek_explicit_elapse)(BlunderObjectId id,
                                                      int* out_enabled);
  int (*animation_tree_set_blend2_clips)(BlunderObjectId id,
                                         const char* node_name,
                                         const char* clip_a, const char* clip_b);
  int (*animation_tree_set_blend2_amount)(BlunderObjectId id,
                                          const char* node_name, float amount);
  int (*animation_tree_get_blend2_amount)(BlunderObjectId id,
                                          const char* node_name,
                                          float* out_amount);
  int (*animation_tree_set_blend2_bone_filter_enabled)(BlunderObjectId id,
                                                       const char* node_name,
                                                       int enabled);
  int (*animation_tree_add_blend2_bone_filter_bone)(BlunderObjectId id,
                                                    const char* node_name,
                                                    const char* bone);
  int (*animation_tree_clear_blend2_bone_filter)(BlunderObjectId id,
                                                 const char* node_name);
  int (*animation_tree_add_blend_space_point)(BlunderObjectId id,
                                              const char* node_name,
                                              const char* clip_name,
                                              float scalar);
  int (*animation_tree_add_blend_space_2d_point)(BlunderObjectId id,
                                                 const char* node_name,
                                                 const char* clip_name, float x,
                                                 float y);
  int (*animation_tree_set_state_clip)(BlunderObjectId id,
                                       const char* state_name,
                                       const char* clip_name);
  int (*animation_tree_set_state_blend_space)(BlunderObjectId id,
                                              const char* state_name,
                                              const char* node_name);
  int (*animation_tree_set_state_blend_space_2d)(BlunderObjectId id,
                                                 const char* state_name,
                                                 const char* node_name);
  int (*animation_tree_set_state_blend2)(BlunderObjectId id,
                                         const char* state_name,
                                         const char* node_name);
  int (*animation_tree_get_current_state)(BlunderObjectId id, char* out_name,
                                          int name_capacity);
  int (*skeleton_modifier_add)(BlunderObjectId id, const char* type_name,
                               int* out_index);
  int (*walk_submit)(const BlunderWalkDrive* drive);
  int (*line3d_path_length)(BlunderObjectId id, int slot, float* out_length);
  /// Audio buses, particles, world content, and localization. Version 19 tables end above.
  int (*audio_set_bus_volumes)(float master, float music, float ambience,
                               float sfx, float ui);
  int (*audio_get_bus_volumes)(float* out_master, float* out_music,
                               float* out_ambience, float* out_sfx,
                               float* out_ui);
  int (*audio_get_stats)(int* out_placed_sources, int* out_music_layers,
                         int* out_music_zones, int* out_active_zone,
                         int* out_playing_count);
  int (*particles_get_stats)(int* out_particles_alive,
                             int* out_multimesh_active,
                             int* out_collision_boxes);
  int (*world_content_get_item_state)(int item_id, int* out_state);
  int (*world_content_set_item_state)(int item_id, int state);
  int (*world_content_get_gate_opened)(int* out_opened);
  int (*world_content_set_gate_opened)(int opened);
  int (*world_content_show_label)(const char* entity_name, const char* text,
                                  float duration_s);
  int (*game_shell_show_subtitle)(const char* text_or_key, float duration_s);
  int (*localization_tr)(const char* key, char* out_buf, int capacity);
  /// Shell, pause, audio playback, and mouse delta.
  int (*flow_set_hook)(BlunderFlowHook hook);
  int (*shell_active)(int* out_active);
  int (*shell_get_screen)(int* out_screen);
  int (*shell_set_screen)(int screen);
  int (*shell_set_fade)(float alpha);
  int (*shell_set_body)(const char* text);
  int (*shell_set_hold)(int hold);
  int (*shell_set_ending)(int active);
  int (*shell_set_subtitle)(const char* text, float seconds);
  int (*shell_take_command)(int* out_command);
  int (*shell_set_quit_label)(const char* text);
  int (*shell_prefs_line)(char* out, int capacity);
  int (*shell_quit)(void);
  int (*play_set_paused)(int paused);
  int (*audio_play)(const char* key, int bus, float x, float y, float z,
                    int spatial, int loop);
  int (*shell_set_flag)(int kind, int value);
  int (*shell_query)(int kind, int* out_int, float* out_float);
  int (*gameplay_input_get_mouse_delta)(float* out_x, float* out_y);
  int (*gameplay_input_get_pan)(float* out_x, float* out_y);
  int (*gameplay_input_get_pad)(float* out_x, float* out_y, int* out_active);
  int (*gameplay_input_set_locomotion)(float move_x, float move_y, float aim_x,
                                       float aim_y, int active);
  int (*camera_get_view)(BlunderObjectId id, float* out_fov_degrees,
                         float* out_near_clip, float* out_far_clip,
                         int* out_dof_enabled, float* out_dof_near,
                         float* out_dof_transition, float* out_dof_amount);
  int (*camera_get_follow)(BlunderObjectId id, float* out_floats_16,
                           int* out_flags_2, char* out_mode, int mode_cap,
                           char* out_primary_group, int primary_cap,
                           char* out_secondary_group, int secondary_cap);
  int (*tether_get_config)(BlunderObjectId id, float* out_floats_7,
                          int* out_flags_2, char* out_primary_group,
                          int primary_cap, char* out_handler_group,
                          int handler_cap, char* out_pivot_group, int pivot_cap,
                          char* out_anchor_entity, int anchor_cap);
  int (*gameplay_input_get_frame_id)(uint64_t* out_frame_id);
  int (*gameplay_input_get_settings)(float* out_floats_4,
                                     char* out_cursor_mode, int mode_cap);
  int (*object_get_bone_world_transform)(BlunderObjectId id,
                                         const char* bone_name,
                                         float* out_pos_3, float* out_rot_4);
  int (*camera_cycle_debug_override)(char* out_name, int name_cap,
                                     float* out_fov_degrees);
  int (*camera_get_debug_override)(int* out_active, char* out_name,
                                   int name_cap, float* out_fov_degrees);
  int (*shell_play_video)(const char* virtual_path, int loop);
  int (*shell_stop_video)(void);
  int (*shell_set_world_prompt)(int slot, int visible,
                                const char* texture_path,
                                float wx, float wy, float wz, float size_px);
  int (*object_get_bone_world_rest_transform)(BlunderObjectId id,
                                              const char* bone_name,
                                              float* out_pos_3,
                                              float* out_rot_4);
  int (*gameplay_input_is_key_down)(int sdl_scancode, int* out_down,
                                      int* out_virtual_active);
  int (*shell_save_directory)(char* out, int capacity);
  int (*gpu_particle_configure)(BlunderObjectId id, int amount, float lifetime,
                                float base_size, float min_speed,
                                float max_speed, float gravity_z);
  int (*gpu_particle_set_emitting)(BlunderObjectId id, int emitting,
                                   float amount_ratio);
  int (*gpu_particle_set_collision_box)(BlunderObjectId id, float hx, float hy,
                                        float hz, float ox, float oy, float oz);
  int (*multimesh_configure)(BlunderObjectId id, int capacity,
                             float life_duration, float y_offset);
  int (*multimesh_stamp)(BlunderObjectId id, float x, float y, float z,
                         float size, float min_spacing);
  int (*shell_peek_requests)(uint32_t* out_mask);
  int (*shell_ack_request)(uint32_t mask, int succeeded);
  int (*shell_request_action)(uint32_t mask);
  int (*hud_is_dynamic)(int* out_dynamic);
  int (*hud_set_bool)(const char* name, int value);
  int (*hud_get_bool)(const char* name, int* out_value);
  int (*hud_set_int)(const char* name, int value);
  int (*hud_get_int)(const char* name, int* out_value);
  int (*hud_set_float)(const char* name, float value);
  int (*hud_get_float)(const char* name, float* out_value);
  int (*hud_set_string)(const char* name, const char* value);
  int (*hud_get_string)(const char* name, char* out_buf, int capacity);
  int (*hud_set_image)(const char* name, const char* content_rel_path);
  int (*hud_poll_callback)(char* out_name, int name_cap, char* out_arg,
                           int arg_cap, int* out_has_event);
  int (*lifecycle_set_destroy_hook)(const char* class_name,
                                    BlunderDestroyHook hook);
} BlunderNativeAbi;

// Fill from process-loaded blunder_engine_c symbols.
BLUNDER_ENGINE_C_API void blunder_native_abi_fill_from_process(
    BlunderNativeAbi* out);

// Fill from a LoadLibrary'd / dlopen'd SHARED blunder_engine_c module (tests).
// module is HMODULE on Windows, void* handle elsewhere. Returns BLUNDER_ENGINE_OK
// when every Api entry resolves; otherwise BLUNDER_ENGINE_ERROR.
BLUNDER_ENGINE_C_API int blunder_native_abi_fill_from_module(
    BlunderNativeAbi* out, void* module);

#ifdef __cplusplus
}
#endif
