using System.Globalization;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using Blunder;

namespace Blunder.Api.NativeAbiTests;

/// <summary>
/// TDD harness for Native ABI registration (OpenSpec 2.1–2.2).
/// Exit 0 = all checks passed.
/// </summary>
static unsafe class Program
{
    static int s_failures;
    static float s_lastFadeSeconds;
    static int s_lastSlotIndex;
    static string s_lastSlotClip = "";
    static string s_slot0Clip = "";
    static string s_slot1Clip = "";
    static float s_blendWeight = 0.5f;
    static float s_timeScale = 1.0f;
    static int s_treeActive;
    static string s_lastTravelState = "";
    static string s_lastStartState = "";
    static string s_lastBlendNode = "";
    static float s_blendSpaceScalar;
    static float s_blendSpace2DX;
    static float s_blendSpace2DY;
    static string s_lastBlend2DNode = "";
    static string s_treeAssetGuid = "";
    static string s_lastOneShotClip = "";
    static string s_lastClipPlayClip = "";
    static float s_add2Weight;
    static int s_modifierCount;
    static bool[] s_modifierEnabled = [true, true];
    static string s_methodKeyName = "FootStep";
    static float s_methodKeyTime = 0.25f;

    static ulong s_syncGroupId = 100;
    static int s_lastSuppressFlag = -1;
    static int s_inCine;
    static int s_inputSuppressed;
    static ulong s_lastJoinGroupId;
    static ulong s_lastJoinPlayerId;
    static ulong s_lastLeaveGroupId;
    static ulong s_lastLeavePlayerId;
    static int s_lastFireCount;
    static string s_lastFireSameNameClip = "";
    static float s_lastFireSameNameSeek = -1f;

    static float s_paperMouthOpenAmount;
    static string s_paperMouthBoneName = "Jaw";
    static string s_attachBoneName = "Hand";
    static ulong s_attachChildObjectId;
    static string s_lookAtBoneName = "Head";
    static float s_lookAtTargetX;
    static float s_lookAtTargetY;
    static float s_lookAtTargetZ = 1.0f;
    static string s_springRootBoneName = "Root";
    static string s_springEndBoneName = "";
    static float s_springStiffness = 0.2f;
    static float s_springDrag = 0.2f;
    static float s_springGravityX;
    static float s_springGravityY;
    static float s_springGravityZ;
    static float s_springEndLength = 0.1f;
    static float s_timeSeek = -1f;
    static int s_timeSeekExplicit;
    static string s_blend2Node = "";
    static string s_blend2ClipA = "";
    static string s_blend2ClipB = "";
    static float s_blend2Amount;
    static int s_blend2FilterEnabled;
    static string s_blend2FilterBone = "";
    static string s_lastStateName = "";
    static string s_lastStateClip = "";
    static string s_currentTreeState = "";
    static string s_lastAddedModifierType = "";
    static int s_addedModifierIndex = 3;

    static int s_lastLogSeverity = -1;
    static string s_lastLogText = "";
    static string s_lastLogStack = "";
    static string s_lastDebugDraw = "";
    static int s_debugDrawInGame;

    static float s_quatX;
    static float s_quatY;
    static float s_quatZ;
    static float s_quatW = 1f;

    static readonly List<string> s_groups = [];
    static float s_cctVelX;
    static float s_cctVelY;
    static float s_cctVelZ;
    static int s_cctOnFloor;
    static int s_cctOnWall;
    static int s_cctOnCeiling;
    static int s_hasCct = 1;
    static int s_moveAndSlideCalls;
    static float s_lastRayOx;
    static float s_audioMaster = 1f;
    static float s_audioMusic = 1f;
    static float s_audioAmbience = 1f;
    static float s_audioSfx = 1f;
    static float s_audioUi = 1f;
    static int s_shellScreen;
    static uint s_shellRequests;
    static uint s_lastShellAckMask;
    static int s_lastShellAckOk;
    static int s_hudBool;
    static int s_hudInt;
    static float s_hudFloat;
    static string s_hudString = "";
    static string s_hudImage = "";
    static bool s_hudHasCallback;
    static int s_line3dSetCalls;
    static ulong s_leashEntityId;
    static string s_leashPrimaryGroup = "";
    static string s_leashHandlerGroup = "";
    static string s_leashPivotGroup = "";
    static readonly Dictionary<string, ulong[]> s_groupObjects = new();
    static readonly Dictionary<ulong, Vec3> s_objectPositions = new();

    static int Main()
    {
        if (Environment.GetEnvironmentVariable("BLUNDER_PLAYTEST_SELFTEST") == "1")
        {
            RunPlaytestReadingsSelfTests();
            if (s_failures == 0)
            {
                Console.WriteLine("Blunder.Api.NativeAbiTests (playtest selftest): OK");
                return 0;
            }

            Console.Error.WriteLine($"Blunder.Api.NativeAbiTests (playtest selftest): {s_failures} failure(s)");
            return 1;
        }

        RunPlaytestReadingsSelfTests();
        Expect(LeashSim.StaminaBridgeHolds(), "empty stamina drags and does not pull");
        Expect(LeashSim.FrameStepHoldsStraightRun(), "straight run is not braked inside the leash");
        Expect(
            sizeof(BlunderNativeAbi) == 223 * sizeof(nint),
            "BlunderNativeAbi layout size is 223 pointers");

        Native.ClearRegistrationForTests();

        bool threw = false;
        try
        {
            _ = Native.blunder_engine_abi_version();
        }
        catch (InvalidOperationException ex)
        {
            threw = true;
            Expect(
                ex.Message.Contains("not registered", StringComparison.OrdinalIgnoreCase),
                "exception mentions not registered");
        }
        catch (Exception ex)
        {
            Fail($"before register: expected InvalidOperationException, got {ex.GetType().Name}: {ex.Message}");
        }

        Expect(threw, "call before Register must throw InvalidOperationException (no DllImport fallback)");

        BlunderNativeAbi abi = default;
        abi.engine_abi_version = &StubAbiVersion;
        abi.object_create = &StubObjectCreate;
        abi.object_destroy = &StubObjectDestroy;
        abi.object_is_valid = &StubObjectIsValid;
        abi.object_set_bool_property = &StubSetBool;
        abi.object_get_bool_property = &StubGetBool;
        abi.object_add_behaviour = &StubAddBehaviour;
        abi.object_remove_behaviour = &StubRemoveBehaviour;
        abi.object_behaviour_count = &StubBehaviourCount;
        abi.object_behaviour_id_at = &StubBehaviourIdAt;
        abi.object_set_behaviour_peer = &StubSetPeer;
        abi.object_get_behaviour_peer = &StubGetPeer;
        abi.object_set_vec3_property = &StubSetVec3;
        abi.object_get_vec3_property = &StubGetVec3;
        abi.object_set_quat_property = &StubSetQuat;
        abi.object_get_quat_property = &StubGetQuat;
        abi.lifecycle_set_tick_hook = &StubSetTickHook;
        abi.lifecycle_set_ready_hook = &StubSetReadyHook;
        abi.lifecycle_clear_hooks = &StubClearHooks;
        abi.lifecycle_set_destroy_hook = &StubSetDestroyHook;
        abi.gameplay_input_get_move = &StubGetMove;
        abi.gameplay_input_was_jump_pressed = &StubWasJump;
        abi.message_register = &StubMessageRegister;
        abi.message_send = &StubMessageSend;
        abi.message_set_hook = &StubMessageSetHook;
        abi.message_clear_hook = &StubMessageClearHook;
        abi.animation_player_play = &StubAnimationPlay;
        abi.animation_player_play_with_fade = &StubAnimationPlayWithFade;
        abi.animation_player_stop = &StubAnimationStop;
        abi.animation_player_set_slot = &StubAnimationSetSlot;
        abi.animation_player_get_slot = &StubAnimationGetSlot;
        abi.animation_player_set_blend_weight = &StubAnimationSetBlendWeight;
        abi.animation_player_get_blend_weight = &StubAnimationGetBlendWeight;
        abi.animation_player_set_time_scale = &StubAnimationSetTimeScale;
        abi.animation_player_get_time_scale = &StubAnimationGetTimeScale;
        abi.animation_player_set_loop = &StubAnimationSetLoop;
        abi.animation_player_get_playback_position = &StubAnimationGetPosition;
        abi.animation_player_get_clip_length = &StubAnimationGetLength;
        abi.animation_player_add_pose_applied_listener = &StubAnimationAddPoseListener;
        abi.animation_player_clear_pose_applied_listeners = &StubAnimationClearPoseListeners;
        abi.animation_tree_set_active = &StubAnimationTreeSetActive;
        abi.animation_tree_get_active = &StubAnimationTreeGetActive;
        abi.animation_tree_travel = &StubAnimationTreeTravel;
        abi.animation_tree_start = &StubAnimationTreeStart;
        abi.animation_tree_set_blend_space_scalar = &StubAnimationTreeSetBlendSpaceScalar;
        abi.animation_tree_get_blend_space_scalar = &StubAnimationTreeGetBlendSpaceScalar;
        abi.animation_tree_request_one_shot = &StubAnimationTreeRequestOneShot;
        abi.animation_tree_set_add2_weight = &StubAnimationTreeSetAdd2Weight;
        abi.animation_tree_get_add2_weight = &StubAnimationTreeGetAdd2Weight;
        abi.animation_tree_set_blend_space_2d_param = &StubAnimationTreeSetBlendSpace2DParam;
        abi.animation_tree_get_blend_space_2d_param = &StubAnimationTreeGetBlendSpace2DParam;
        abi.animation_tree_set_asset_guid = &StubAnimationTreeSetAssetGuid;
        abi.animation_tree_get_asset_guid = &StubAnimationTreeGetAssetGuid;
        abi.animation_tree_set_tree_param_bool = &StubAnimationTreeSetTreeParamBool;
        abi.animation_tree_get_tree_param_bool = &StubAnimationTreeGetTreeParamBool;
        abi.animation_tree_set_tree_param_float = &StubAnimationTreeSetTreeParamFloat;
        abi.animation_tree_get_tree_param_float = &StubAnimationTreeGetTreeParamFloat;
        abi.skeleton_modifier_count = &StubSkeletonModifierCount;
        abi.skeleton_modifier_set_enabled = &StubSkeletonModifierSetEnabled;
        abi.skeleton_modifier_get_enabled = &StubSkeletonModifierGetEnabled;
        abi.skeleton_modifier_move = &StubSkeletonModifierMove;
        abi.skeleton_modifier_set_paper_mouth_open_amount =
            &StubSkeletonModifierSetPaperMouthOpenAmount;
        abi.skeleton_modifier_get_paper_mouth_open_amount =
            &StubSkeletonModifierGetPaperMouthOpenAmount;
        abi.skeleton_modifier_set_paper_mouth_bone_name =
            &StubSkeletonModifierSetPaperMouthBoneName;
        abi.skeleton_modifier_get_paper_mouth_bone_name =
            &StubSkeletonModifierGetPaperMouthBoneName;
        abi.skeleton_modifier_set_attach_bone_name = &StubSkeletonModifierSetAttachBoneName;
        abi.skeleton_modifier_get_attach_bone_name = &StubSkeletonModifierGetAttachBoneName;
        abi.skeleton_modifier_set_attach_child_object_id =
            &StubSkeletonModifierSetAttachChildObjectId;
        abi.skeleton_modifier_get_attach_child_object_id =
            &StubSkeletonModifierGetAttachChildObjectId;
        abi.skeleton_modifier_set_look_at_target = &StubSkeletonModifierSetLookAtTarget;
        abi.skeleton_modifier_get_look_at_target = &StubSkeletonModifierGetLookAtTarget;
        abi.skeleton_modifier_set_look_at_bone_name = &StubSkeletonModifierSetLookAtBoneName;
        abi.skeleton_modifier_get_look_at_bone_name = &StubSkeletonModifierGetLookAtBoneName;
        abi.animation_player_get_method_key_count = &StubAnimationGetMethodKeyCount;
        abi.animation_player_get_method_key = &StubAnimationGetMethodKey;
        abi.sync_group_create = &StubSyncGroupCreate;
        abi.sync_group_destroy = &StubSyncGroupDestroy;
        abi.sync_group_join = &StubSyncGroupJoin;
        abi.sync_group_leave = &StubSyncGroupLeave;
        abi.sync_group_fire = &StubSyncGroupFire;
        abi.sync_group_fire_same_name = &StubSyncGroupFireSameName;
        abi.sync_group_fire_same_name_seek = &StubSyncGroupFireSameNameSeek;
        abi.cine_enter = &StubCineEnter;
        abi.cine_end = &StubCineEnd;
        abi.cine_is_in_cine = &StubCineIsInCine;
        abi.cine_is_gameplay_input_suppressed = &StubCineIsGameplayInputSuppressed;
        abi.log = &StubLog;
        abi.animation_tree_play = &StubAnimationTreePlay;
        abi.physics_raycast = &StubPhysicsRaycast;
        abi.physics_shapecast = &StubPhysicsShapecast;
        abi.object_add_group = &StubObjectAddGroup;
        abi.object_remove_group = &StubObjectRemoveGroup;
        abi.object_is_in_group = &StubObjectIsInGroup;
        abi.object_group_count = &StubObjectGroupCount;
        abi.object_group_at = &StubObjectGroupAt;
        abi.find_objects_in_group = &StubFindObjectsInGroup;
        abi.object_has_character_controller = &StubObjectHasCharacterController;
        abi.character_controller_move_and_slide = &StubCharacterControllerMoveAndSlide;
        abi.character_controller_set_velocity = &StubCharacterControllerSetVelocity;
        abi.character_controller_get_velocity = &StubCharacterControllerGetVelocity;
        abi.character_controller_is_on_floor = &StubCharacterControllerIsOnFloor;
        abi.character_controller_is_on_wall = &StubCharacterControllerIsOnWall;
        abi.character_controller_is_on_ceiling = &StubCharacterControllerIsOnCeiling;
        abi.scene_find_object = &StubSceneFindObject;
        abi.object_get_name = &StubObjectGetName;
        abi.object_get_parent = &StubObjectGetParent;
        abi.object_child_count = &StubObjectChildCount;
        abi.object_child_at = &StubObjectChildAt;
        abi.object_get_world_position = &StubObjectGetWorldPosition;
        abi.debug_draw_line = &StubDebugDrawLine;
        abi.debug_draw_ray = &StubDebugDrawRay;
        abi.debug_draw_arrow = &StubDebugDrawArrow;
        abi.debug_draw_wire_box = &StubDebugDrawWireBox;
        abi.debug_draw_wire_sphere = &StubDebugDrawWireSphere;
        abi.debug_draw_wire_capsule = &StubDebugDrawWireCapsule;
        abi.debug_draw_cross = &StubDebugDrawCross;
        abi.debug_draw_set_ingame_enabled = &StubDebugDrawSetInGame;
        abi.debug_draw_get_ingame_enabled = &StubDebugDrawGetInGame;
        abi.skeleton_modifier_set_spring_bone_root_bone_name =
            &StubSkeletonModifierSetSpringBoneRootBoneName;
        abi.skeleton_modifier_get_spring_bone_root_bone_name =
            &StubSkeletonModifierGetSpringBoneRootBoneName;
        abi.skeleton_modifier_set_spring_bone_end_bone_name =
            &StubSkeletonModifierSetSpringBoneEndBoneName;
        abi.skeleton_modifier_get_spring_bone_end_bone_name =
            &StubSkeletonModifierGetSpringBoneEndBoneName;
        abi.skeleton_modifier_set_spring_bone_stiffness =
            &StubSkeletonModifierSetSpringBoneStiffness;
        abi.skeleton_modifier_get_spring_bone_stiffness =
            &StubSkeletonModifierGetSpringBoneStiffness;
        abi.skeleton_modifier_set_spring_bone_drag = &StubSkeletonModifierSetSpringBoneDrag;
        abi.skeleton_modifier_get_spring_bone_drag = &StubSkeletonModifierGetSpringBoneDrag;
        abi.skeleton_modifier_set_spring_bone_gravity =
            &StubSkeletonModifierSetSpringBoneGravity;
        abi.skeleton_modifier_get_spring_bone_gravity =
            &StubSkeletonModifierGetSpringBoneGravity;
        abi.skeleton_modifier_set_spring_bone_end_length =
            &StubSkeletonModifierSetSpringBoneEndLength;
        abi.skeleton_modifier_get_spring_bone_end_length =
            &StubSkeletonModifierGetSpringBoneEndLength;
        abi.object_set_world_position = &StubObjectSetWorldPosition;
        abi.camera_set_view = &StubCameraSetView;
        abi.line3d_set = &StubLine3DSet;
        abi.scene_create_object = &StubSceneCreateObject;
        abi.label3d_show = &StubLabel3DShow;
        abi.character_controller_move_displacement = &StubMoveDisplacement;
        abi.game_shell_get_state = &StubGameShellGetState;
        abi.game_shell_command = &StubGameShellCommand;
        abi.animation_tree_set_time_seek_request = &StubAnimationTreeSetTimeSeek;
        abi.animation_tree_get_time_seek_request = &StubAnimationTreeGetTimeSeek;
        abi.animation_tree_set_time_seek_explicit_elapse = &StubAnimationTreeSetTimeSeekExplicit;
        abi.animation_tree_get_time_seek_explicit_elapse = &StubAnimationTreeGetTimeSeekExplicit;
        abi.animation_tree_set_blend2_clips = &StubAnimationTreeSetBlend2Clips;
        abi.animation_tree_set_blend2_amount = &StubAnimationTreeSetBlend2Amount;
        abi.animation_tree_get_blend2_amount = &StubAnimationTreeGetBlend2Amount;
        abi.animation_tree_set_blend2_bone_filter_enabled = &StubAnimationTreeSetBlend2Filter;
        abi.animation_tree_add_blend2_bone_filter_bone = &StubAnimationTreeAddBlend2FilterBone;
        abi.animation_tree_clear_blend2_bone_filter = &StubAnimationTreeClearBlend2Filter;
        abi.animation_tree_add_blend_space_point = &StubAnimationTreeAddBlendSpacePoint;
        abi.animation_tree_add_blend_space_2d_point = &StubAnimationTreeAddBlendSpace2DPoint;
        abi.animation_tree_set_state_clip = &StubAnimationTreeSetStateClip;
        abi.animation_tree_set_state_blend_space = &StubAnimationTreeSetStateBlendSpace;
        abi.animation_tree_set_state_blend_space_2d = &StubAnimationTreeSetStateBlendSpace2D;
        abi.animation_tree_set_state_blend2 = &StubAnimationTreeSetStateBlend2;
        abi.animation_tree_get_current_state = &StubAnimationTreeGetCurrentState;
        abi.skeleton_modifier_add = &StubSkeletonModifierAdd;
        abi.walk_submit = &StubWalkSubmit;
        abi.line3d_path_length = &StubLine3DPathLength;
        abi.audio_set_bus_volumes = &StubAudioSetBusVolumes;
        abi.audio_get_bus_volumes = &StubAudioGetBusVolumes;
        abi.audio_get_dogwalk_stats = &StubAudioGetDogWalkStats;
        abi.particles_get_stats = &StubParticlesGetStats;
        abi.world_content_get_item_state = &StubWorldContentGetItemState;
        abi.world_content_set_item_state = &StubWorldContentSetItemState;
        abi.world_content_get_gate_opened = &StubWorldContentGetGateOpened;
        abi.world_content_set_gate_opened = &StubWorldContentSetGateOpened;
        abi.world_content_show_label = &StubWorldContentShowLabel;
        abi.game_shell_show_subtitle = &StubGameShellShowSubtitle;
        abi.localization_tr = &StubLocalizationTr;
        abi.flow_set_hook = &StubFlowSetHook;
        abi.shell_active = &StubShellActive;
        abi.shell_get_screen = &StubShellGetScreen;
        abi.shell_set_screen = &StubShellSetScreen;
        abi.shell_set_fade = &StubShellSetFade;
        abi.shell_set_body = &StubShellSetBody;
        abi.shell_set_hold = &StubShellSetHold;
        abi.shell_set_ending = &StubShellSetEnding;
        abi.shell_set_subtitle = &StubShellSetSubtitle;
        abi.shell_take_command = &StubShellTakeCommand;
        abi.shell_set_quit_label = &StubShellSetQuitLabel;
        abi.shell_prefs_line = &StubShellPrefsLine;
        abi.shell_save_directory = &StubShellSaveDirectory;
        abi.shell_quit = &StubShellQuit;
        abi.shell_set_flag = &StubShellSetFlag;
        abi.shell_query = &StubShellQuery;
        abi.play_set_paused = &StubPlaySetPaused;
        abi.audio_play = &StubAudioPlay;
        abi.gameplay_input_get_mouse_delta = &StubMouseDelta;
        abi.gameplay_input_get_pan = &StubGetPan;
        abi.gameplay_input_get_pad = &StubGetPad;
        abi.gameplay_input_set_locomotion = &StubSetLocomotion;
        abi.camera_get_view = &StubCameraGetView;
        abi.camera_get_follow = &StubCameraGetFollow;
        abi.leash_get_config = &StubLeashGetConfig;
        abi.gameplay_input_get_frame_id = &StubGameplayInputGetFrameId;
        abi.gameplay_input_get_settings = &StubGameplayInputGetSettings;
        abi.object_get_bone_world_transform = &StubObjectGetBoneWorldTransform;
        abi.camera_cycle_debug_override = &StubCameraCycleDebugOverride;
        abi.camera_get_debug_override = &StubCameraGetDebugOverride;
        abi.shell_play_video = &StubShellPlayVideo;
        abi.shell_stop_video = &StubShellStopVideo;
        abi.shell_set_world_prompt = &StubShellSetWorldPrompt;
        abi.object_get_bone_world_rest_transform = &StubObjectGetBoneWorldTransform;
        abi.gameplay_input_is_key_down = &StubIsKeyDown;
        abi.gpu_particle_configure = &StubGpuParticleConfigure;
        abi.gpu_particle_set_emitting = &StubGpuParticleSetEmitting;
        abi.gpu_particle_set_collision_box = &StubGpuParticleSetCollisionBox;
        abi.multimesh_configure = &StubMultiMeshConfigure;
        abi.multimesh_stamp = &StubMultiMeshStamp;
        abi.shell_peek_requests = &StubShellPeekRequests;
        abi.shell_ack_request = &StubShellAckRequest;
        abi.shell_request_action = &StubShellRequestAction;
        abi.hud_is_dynamic = &StubHudIsDynamic;
        abi.hud_set_bool = &StubHudSetBool;
        abi.hud_get_bool = &StubHudGetBool;
        abi.hud_set_int = &StubHudSetInt;
        abi.hud_get_int = &StubHudGetInt;
        abi.hud_set_float = &StubHudSetFloat;
        abi.hud_get_float = &StubHudGetFloat;
        abi.hud_set_string = &StubHudSetString;
        abi.hud_get_string = &StubHudGetString;
        abi.hud_set_image = &StubHudSetImage;
        abi.hud_poll_callback = &StubHudPollCallback;

        Native.Register(in abi);

        Expect(Native.blunder_engine_abi_version() == 42, "version after register");
        Expect(Native.blunder_object_create() == 7UL, "create after register");
        Expect(Native.blunder_object_is_valid(7) == 1, "is_valid after register");
        Expect(
            Native.blunder_object_set_bool_property(1, "Object", "flag", 1) == Native.Ok,
            "set_bool after register");

        Vec2 pan = Input.GetPan();
        Expect(pan.X == 0.3f && pan.Y == -0.4f, "Input.GetPan via stub");
        Expect(Input.WasJumpPressed(), "Input.WasJumpPressed via stub");
        InputController.ResetMovementInput();
        InputController.CurrentMode = InputController.InputMode.Mouse;
        s_mouseDx = 0f;
        s_mouseDy = 0f;
        InputController.SampleFrame();
        Vec2 keyed = Input.GetMove();
        Expect(keyed.X == 0f && keyed.Y == 0f, "pan keys do not walk the dog");
        // Small delta stays inside 0.3 inner deadzone.
        s_mouseDx = 192f;
        InputController.SampleFrame();
        Vec2 insideDz = Input.GetMove();
        Expect(insideDz.X == 0f && insideDz.Y == 0f, "mouse delta inside 0.3 deadzone stays zero");
        s_mouseDx = 960f;
        InputController.SampleFrame();
        Vec2 stick = Input.GetMove();
        Expect(Math.Abs(stick.X - 1f) < 1e-4f && Math.Abs(stick.Y) < 1e-4f,
            "relative mouse builds the virtual stick");
        s_mouseDx = 0f;

        // WASD pan keeps +Y = up (no Y inversion) and preserves CameraRig.PanLimit.
        CameraRig.PanLimit = 0.5f;
        InputController.TickPan(1f);
        Expect(Math.Abs(CameraRig.PanX - 0.3f) < 1e-4f && Math.Abs(CameraRig.PanY - (-0.4f)) < 1e-4f,
            "TickPan preserves pan sign for CameraRig PanOffset");
        Expect(Math.Abs(CameraRig.PanLimit - 0.5f) < 1e-4f,
            "TickPan does not crush CameraRig.PanLimit to 0.1");

        // F6 modes must produce distinct camera poses (not only window title changes).
        CameraRig.EvaluatePose(default, 0f, CameraFollowMode.Follow, 0f, 0f,
            out Vec3 eyeFollow, out _, out float fovFollow, out float dofNearFollow);
        CameraRig.EvaluatePose(default, 0f, CameraFollowMode.Action, 0f, 0f,
            out Vec3 eyeAction, out _, out float fovAction, out _);
        CameraRig.EvaluatePose(default, 0f, CameraFollowMode.Pan, 0f, 0f,
            out Vec3 eyePan, out _, out float fovPan, out _);
        Expect(Math.Abs(eyeAction.Y - eyeFollow.Y) > 1f && Math.Abs(fovAction - fovFollow) > 1f,
            "F6 Action mode changes camera framing");
        Expect(Math.Abs(eyePan.Z - eyeFollow.Z) > 1f && Math.Abs(eyePan.Y - eyeFollow.Y) > 1f,
            "F6 Pan mode changes camera framing");
        Expect(dofNearFollow > 6.9f && fovPan > 0f,
            "Follow DoF near plane covers foreground ground in front of the dog");

        RunObjectHandleRotationSmokeTests();
        RunDebugLogSmokeTests();

        Expect(Native.AbiVersion == 24, "Native.AbiVersion is 24");

        BlunderNativeAbi missingVersion = default;
        bool rejectedMissingVersion = false;
        try
        {
            Native.Register(in missingVersion);
        }
        catch (ArgumentException ex)
        {
            rejectedMissingVersion = ex.Message.Contains("incomplete", StringComparison.Ordinal);
        }
        Expect(rejectedMissingVersion, "Register must reject null engine_abi_version");

        BlunderNativeAbi oldVersion = default;
        oldVersion.engine_abi_version = &StubAbiVersion23;
        bool rejectedOldVersion = false;
        try
        {
            Native.Register(in oldVersion);
        }
        catch (ArgumentException ex)
        {
            rejectedOldVersion =
                ex.Message.Contains("version 23 is older than 24", StringComparison.Ordinal);
        }
        Expect(rejectedOldVersion,
            "Register must reject v23 ABI before completeness check reads appended slots");

        BlunderNativeAbi incomplete = default;
        incomplete.engine_abi_version = &StubAbiVersion;
        bool rejected = false;
        try
        {
            Native.Register(in incomplete);
        }
        catch (ArgumentException ex)
        {
            rejected = ex.Message.Contains("incomplete", StringComparison.Ordinal);
        }

        Expect(rejected, "Register must reject incomplete (null) tables");

        RunAnimationPlayerSmokeTests();
        RunAnimationTreeSmokeTests();
        RunSkeletonModifierProductFacadeSmokeTests();
        RunSyncGroupAndCineSmokeTests();
        RunSyncFireOneShotSmokeTests();
        RunPhysicsGroupsAndCctSmokeTests();
        RunSceneQuerySmokeTests();
        RunDecemberGameplaySmokeTests();
        RunShellAutoSaveSyncTests();
        RunLeashWrapAndResetTests();
        RunResetForReloadTests();
        RunDebugDrawSmokeTests();
        RunTypedMessageTests(in abi);
        RunGenericPublicApiTests(in abi);
        RunGameplayHostStageHookTests(in abi);

        if (s_failures == 0)
        {
            Console.WriteLine("Blunder.Api.NativeAbiTests: OK");
            return 0;
        }

        Console.Error.WriteLine($"Blunder.Api.NativeAbiTests: {s_failures} failure(s)");
        return 1;
    }

    static void RunResetForReloadTests()
    {
        Expect(Native.IsRegistered, "ResetForReload pre: Native.IsRegistered is true");

        bool subtitleCalled = false;
        bool labelCalled = false;
        bool saveCalled = false;
        bool toppleCalled = false;
        bool wiggleCalled = false;
        bool audioCalled = false;
        bool tickHookCalled = false;
        bool resetHookCalled = false;

        WorldContent.SetTestSinks(
            (_, _) => subtitleCalled = true,
            (_, _, _) => labelCalled = true);
        Func<string> save = () => { saveCalled = true; return "{}"; };
        Action<string> load = _ => { };
        Persist.Register(save, load);
        Action<float> topple = _ => toppleCalled = true;
        Action<float> wiggle = _ => wiggleCalled = true;
        Topple.Register(topple);
        Wiggle.Register(wiggle);
        Audio.SetBusVolumeSinkForTests(_ => audioCalled = true);
        GameplayHost.SetTickHook((_, _) => tickHookCalled = true);
        GameplayHost.SetResetHook(() => resetHookCalled = true);
        GameplayHost.SetPlaytestStatusProvider(() => "custom");
        GameplayHost.PrimaryActorGroup = "CustomPrimary";
        PlayShell.SetHook(_ => { });
        _ = ObjectHandle.GetOrCreate(42);

        GameplayAutoloads.ResetForReload();

        Expect(resetHookCalled, "ResetForReload invokes GameplayHost reset hook");
        Expect(Native.IsRegistered, "ResetForReload preserves Native.IsRegistered");
        Expect(GameplayHost.GetPlaytestStatus() == null, "ResetForReload clears playtest provider");
        Expect(GameplayHost.PrimaryActorGroup == "Player", "ResetForReload restores PrimaryActorGroup");
        Expect(!Topple.IsRegistered(topple), "ResetForReload clears Topple registrations");
        Expect(!Wiggle.IsRegistered(wiggle), "ResetForReload clears Wiggle registrations");

        WorldContent.ShowSubtitle("hello");
        WorldContent.ShowLabel("Actor", "hi");
        Expect(!subtitleCalled, "ResetForReload clears WorldContent subtitle sink");
        Expect(!labelCalled, "ResetForReload clears WorldContent label sink");

        Audio.SetBusVolumes(0.5f, 0.5f, 0.5f, 0.5f, 0.5f);
        Expect(!audioCalled, "ResetForReload clears Audio test sink");

        Topple.Tick(0.016f);
        Wiggle.Tick(0.016f);
        Expect(!toppleCalled && !wiggleCalled, "ResetForReload cleared Topple/Wiggle delegates");

        Persist.Unregister(save, load);
        Expect(!saveCalled, "ResetForReload leaves no stale Persist save delegate");

        GameplayHost.SetTickHook((_, _) => { });
        GameplayHost.SetTickHook(null);
        Expect(!tickHookCalled, "ResetForReload cleared previous GameplayHost tick hook");
    }

    static void RunPlaytestReadingsSelfTests()
    {
        string fixedSample = PlaytestReadings.Format(
            WalkTerrain.Ice, 5.4f, 0.0f, 5.8f, 6f, 3.2f, 1.0f, true, 2,
            CameraFollowMode.Pan, true, false);
        Expect(
            fixedSample == "Ice d5.4 k0.0 L5.8/6 s3.2 drag p2 | pan dof1 mag0",
            $"playtest format fixed sample (got '{fixedSample}')");

        string snowPull = PlaytestReadings.Format(
            WalkTerrain.Snow, 1.2f, 0.5f, 5.5f, 6f, 8.0f, 1.0f, false, 1,
            CameraFollowMode.Follow, false, true);
        Expect(
            snowPull == "Snow d1.2 k0.5 L5.5/6 s8.0 pull p1 | follow dof0 mag1",
            $"playtest format snow pull (got '{snowPull}')");

        string gndSlack = PlaytestReadings.Format(
            WalkTerrain.None, 0.0f, 2.3f, 2.1f, 6f, 10.0f, 0.5f, false, 0,
            CameraFollowMode.Action, true, false);
        Expect(
            gndSlack == "Gnd d0.0 k2.3 L2.1/6 s10.0 slack p0 | action dof1 mag0",
            $"playtest format gnd slack (got '{gndSlack}')");

        Expect(
            PlaytestReadings.CycleCameraMode(CameraFollowMode.Follow) == CameraFollowMode.Action,
            "F6 cycle Follow -> Action");
        Expect(
            PlaytestReadings.CycleCameraMode(CameraFollowMode.Action) == CameraFollowMode.Pan,
            "F6 cycle Action -> Pan");
        Expect(
            PlaytestReadings.CycleCameraMode(CameraFollowMode.Pan) == CameraFollowMode.Follow,
            "F6 cycle Pan -> Follow");

        PlaytestReadings.SpeedSample sample = default;
        Expect(
            PlaytestReadings.MeasureHorizontalSpeed(ref sample, 1UL, new Vec3(0f, 0f, 0f), 0.1f) == 0f,
            "speed first frame is 0");
        float measured = PlaytestReadings.MeasureHorizontalSpeed(
            ref sample, 1UL, new Vec3(0.3f, 0.4f, 9f), 0.1f);
        Expect(MathF.Abs(measured - 5.0f) < 1e-3f, $"speed horizontal delta/dt (got {measured})");
        float capped = PlaytestReadings.MeasureHorizontalSpeed(
            ref sample, 1UL, new Vec3(100f, 0.4f, 0f), 0.1f);
        Expect(MathF.Abs(capped - 20.0f) < 1e-3f, $"speed capped at 20 (got {capped})");
        Expect(
            PlaytestReadings.MeasureHorizontalSpeed(ref sample, 2UL, new Vec3(0f, 0f, 0f), 0.1f) == 0f,
            "speed resets to 0 on entity id change");

        Expect(LeashSim.Stamina >= 0f, "LeashSim.Stamina readable");
    }

    static void RunObjectHandleRotationSmokeTests()
    {
        s_quatX = 0f;
        s_quatY = 0f;
        s_quatZ = 0f;
        s_quatW = 1f;

        ObjectHandle handle = ObjectHandle.GetOrCreate(7);
        Expect(handle.Rotation == Quat.Identity, "ObjectHandle.Rotation default identity");

        Quat written = new(0f, 0f, 0.70710677f, 0.70710677f);
        handle.Rotation = written;
        Expect(handle.Rotation == written, "ObjectHandle.Rotation round-trip");

        Expect(
            Native.blunder_object_set_quat_property(
                7, "Object", "rotation", 0f, 0.5f, 0f, 0.8660254f) == Native.Ok,
            "Native set_quat after register");
        Expect(
            Native.blunder_object_get_quat_property(
                7, "Object", "rotation", out float x, out float y, out float z, out float w) ==
            Native.Ok &&
            x == 0f && y == 0.5f && z == 0f && w == 0.8660254f,
            "Native get_quat after register");
    }

    static void RunDebugLogSmokeTests()
    {
        s_lastLogSeverity = -1;
        s_lastLogText = "";
        s_lastLogStack = "";
        Blunder.Debug.Log("hello-console");
        Expect(s_lastLogSeverity == Blunder.Debug.SeverityLog, "Debug.Log severity");
        Expect(s_lastLogText == "hello-console", "Debug.Log text");
        Expect(!string.IsNullOrEmpty(s_lastLogStack), "Debug.Log captured stack");
    }

    static void RunAnimationPlayerSmokeTests()
    {
        s_lastFadeSeconds = 0f;
        s_lastSlotIndex = -1;
        s_lastSlotClip = "";
        s_slot0Clip = "idle";
        s_slot1Clip = "";
        s_blendWeight = 0.25f;
        s_timeScale = 1.5f;

        ObjectHandle handle = ObjectHandle.GetOrCreate(7);
        AnimationPlayer player = handle.EnsureAnimationPlayer();

        Expect(player.Play("walk"), "AnimationPlayer.Play");
        Expect(player.Play("run", 0.35f), "AnimationPlayer.Play with fade");
        Expect(Math.Abs(s_lastFadeSeconds - 0.35f) < 0.0001f, "Play fade forwarded to native");

        Expect(player.SetSlot(0, "idle"), "AnimationPlayer.SetSlot");
        Expect(s_lastSlotIndex == 0 && s_lastSlotClip == "idle", "SetSlot forwarded to native");
        Expect(player.GetSlot(0) == "idle", "AnimationPlayer.GetSlot");

        player.BlendWeight = 0.75f;
        Expect(Math.Abs(s_blendWeight - 0.75f) < 0.0001f, "BlendWeight set");
        Expect(Math.Abs(player.BlendWeight - 0.75f) < 0.0001f, "BlendWeight get");

        player.TimeScale = 2.0f;
        Expect(Math.Abs(s_timeScale - 2.0f) < 0.0001f, "TimeScale set");
        Expect(Math.Abs(player.TimeScale - 2.0f) < 0.0001f, "TimeScale get");

        Expect(
            Native.blunder_animation_player_set_slot(7, 1, "walk") == Native.Ok,
            "Native set_slot after register");
        Expect(
            Native.blunder_animation_player_get_slot(7, 1, out string slotClip) == Native.Ok &&
            slotClip == "walk",
            "Native get_slot after register");
        Expect(
            Native.blunder_animation_player_set_blend_weight(7, 0.1f) == Native.Ok,
            "Native set_blend_weight after register");
        Expect(
            Native.blunder_animation_player_get_blend_weight(7, out float weight) == Native.Ok &&
            Math.Abs(weight - 0.1f) < 0.0001f,
            "Native get_blend_weight after register");
        Expect(
            Native.blunder_animation_player_set_time_scale(7, 0.5f) == Native.Ok,
            "Native set_time_scale after register");
        Expect(
            Native.blunder_animation_player_get_time_scale(7, out float scale) == Native.Ok &&
            Math.Abs(scale - 0.5f) < 0.0001f,
            "Native get_time_scale after register");
        Expect(
            Native.blunder_animation_player_play_with_fade(7, "trot", 1.25f) == Native.Ok,
            "Native play_with_fade after register");

        Expect(player.GetMethodKeyCount("walk") == 1, "AnimationPlayer.GetMethodKeyCount");
        Expect(
            player.TryGetMethodKey("walk", 0, out string methodName, out float methodTime) &&
            methodName == "FootStep" &&
            Math.Abs(methodTime - 0.25f) < 0.0001f,
            "AnimationPlayer.TryGetMethodKey");
    }

    static void RunAnimationTreeSmokeTests()
    {
        s_treeActive = 0;
        s_lastTravelState = "";
        s_lastStartState = "";
        s_lastBlendNode = "";
        s_blendSpaceScalar = 0.5f;
        s_lastBlend2DNode = "";
        s_blendSpace2DX = 0.1f;
        s_blendSpace2DY = 0.2f;
        s_treeAssetGuid = "";
        s_lastOneShotClip = "";
        s_lastClipPlayClip = "";
        s_add2Weight = 0.25f;
        s_modifierCount = 2;
        s_modifierEnabled = [true, true];

        ObjectHandle handle = ObjectHandle.GetOrCreate(7);
        AnimationTree tree = handle.EnsureAnimationTree();

        tree.Active = true;
        Expect(s_treeActive == 1, "AnimationTree.Active set");
        Expect(tree.Active, "AnimationTree.Active get");

        Expect(tree.Travel("Locomotion"), "AnimationTree.Travel");
        Expect(s_lastTravelState == "Locomotion", "Travel forwarded to native");
        Expect(tree.Start("Locomotion"), "AnimationTree.Start");
        Expect(s_lastStartState == "Locomotion", "Start forwarded to native");

        tree.SetBlendSpaceScalar("Locomotion", 0.75f);
        Expect(s_lastBlendNode == "Locomotion" &&
               Math.Abs(s_blendSpaceScalar - 0.75f) < 0.0001f,
            "SetBlendSpaceScalar forwarded");
        Expect(Math.Abs(tree.GetBlendSpaceScalar("Locomotion") - 0.75f) < 0.0001f,
            "GetBlendSpaceScalar forwarded");

        tree.SetBlendSpace2DParam("Locomotion2D", 0.4f, 0.6f);
        Expect(s_lastBlend2DNode == "Locomotion2D" &&
               Math.Abs(s_blendSpace2DX - 0.4f) < 0.0001f &&
               Math.Abs(s_blendSpace2DY - 0.6f) < 0.0001f,
            "SetBlendSpace2DParam forwarded");
        (float bx, float by) = tree.GetBlendSpace2DParam("Locomotion2D");
        Expect(Math.Abs(bx - 0.4f) < 0.0001f && Math.Abs(by - 0.6f) < 0.0001f,
            "GetBlendSpace2DParam forwarded");

        tree.AssetGuid = "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa";
        Expect(s_treeAssetGuid == "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa",
            "AssetGuid set forwarded");
        Expect(tree.AssetGuid == "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa",
            "AssetGuid get forwarded");

        Expect(tree.RequestOneShot("trip"), "AnimationTree.RequestOneShot");
        Expect(s_lastOneShotClip == "trip", "RequestOneShot forwarded");

        Expect(tree.Play("Hit"), "AnimationTree.Play");
        Expect(s_lastClipPlayClip == "Hit", "Play forwarded");

        tree.Add2Weight = 0.9f;
        Expect(Math.Abs(s_add2Weight - 0.9f) < 0.0001f, "Add2Weight set");
        Expect(Math.Abs(tree.Add2Weight - 0.9f) < 0.0001f, "Add2Weight get");

        Expect(handle.SkeletonModifierCount == 2, "ObjectHandle.SkeletonModifierCount");
        Expect(handle.SetSkeletonModifierEnabled(1, false), "SetSkeletonModifierEnabled");
        Expect(!handle.IsSkeletonModifierEnabled(1), "IsSkeletonModifierEnabled false");
        Expect(handle.MoveSkeletonModifier(0, 1), "MoveSkeletonModifier");
        Expect(handle.IsSkeletonModifierEnabled(0) == false, "Move preserves enabled flags");
        Expect(handle.IsSkeletonModifierEnabled(1), "Move swaps enabled flags");

        tree.SetTimeSeekRequest(0.25f);
        Expect(Math.Abs(s_timeSeek - 0.25f) < 0.0001f, "SetTimeSeekRequest forwarded");
        Expect(Math.Abs(tree.GetTimeSeekRequest() - 0.25f) < 0.0001f, "GetTimeSeekRequest forwarded");
        tree.TimeSeekExplicitElapse = true;
        Expect(s_timeSeekExplicit == 1, "TimeSeekExplicitElapse set");
        Expect(tree.TimeSeekExplicitElapse, "TimeSeekExplicitElapse get");
        Expect(tree.SetBlend2Clips("is_right", "POSE-actor-turn_left", "POSE-actor-turn_right"),
            "SetBlend2Clips");
        tree.SetBlend2Amount("is_right", 0.4f);
        Expect(Math.Abs(tree.GetBlend2Amount("is_right") - 0.4f) < 0.0001f, "Blend2 amount");
        tree.SetBlend2BoneFilterEnabled("Bark Blending", true);
        Expect(tree.AddBlend2BoneFilterBone("Bark Blending", "P-ear-1-L"), "Blend2 bone filter");
        Expect(tree.SetStateClip("Idle", "LOOP-actor-idle"), "SetStateClip Idle");
        Expect(tree.CurrentState == "Idle", "CurrentState Idle");

        s_paperMouthOpenAmount = 0.0f;
        Expect(
            Native.blunder_skeleton_modifier_set_paper_mouth_open_amount(7, 0, 0.8f) ==
            Native.Ok,
            "Native set paper mouth open amount after register");
        Expect(
            Native.blunder_skeleton_modifier_get_paper_mouth_open_amount(
                7, 0, out float openAmount) == Native.Ok &&
            Math.Abs(openAmount - 0.8f) < 0.0001f,
            "Native get paper mouth open amount after register");
        Expect(
            Native.blunder_skeleton_modifier_set_attach_child_object_id(7, 1, 42UL) ==
            Native.Ok,
            "Native set attach child object id after register");
        Expect(
            Native.blunder_skeleton_modifier_get_attach_child_object_id(
                7, 1, out ulong childId) == Native.Ok &&
            childId == 42UL,
            "Native get attach child object id after register");
        Expect(
            Native.blunder_skeleton_modifier_set_look_at_target(7, 2, 1.0f, 2.0f, 3.0f) ==
            Native.Ok,
            "Native set look at target after register");

        Expect(
            Native.blunder_animation_tree_set_active(7, 0) == Native.Ok,
            "Native animation_tree_set_active after register");
        Expect(
            Native.blunder_animation_tree_get_active(7, out int active) == Native.Ok &&
            active == 0,
            "Native animation_tree_get_active after register");
    }

    static void RunSkeletonModifierProductFacadeSmokeTests()
    {
        s_paperMouthOpenAmount = 0.0f;
        s_paperMouthBoneName = "Jaw";
        s_attachBoneName = "Hand";
        s_attachChildObjectId = 0;
        s_lookAtBoneName = "Head";
        s_lookAtTargetX = 0.0f;
        s_lookAtTargetY = 0.0f;
        s_lookAtTargetZ = 1.0f;
        s_springRootBoneName = "Root";
        s_springEndBoneName = "";
        s_springStiffness = 0.2f;
        s_springDrag = 0.2f;
        s_springGravityX = 0.0f;
        s_springGravityY = 0.0f;
        s_springGravityZ = 0.0f;
        s_springEndLength = 0.1f;

        ObjectHandle host = ObjectHandle.GetOrCreate(7);
        ObjectHandle child = ObjectHandle.GetOrCreate(42);

        PaperMouth paperMouth = host.PaperMouthAt(0);
        Expect(paperMouth.Index == 0, "PaperMouth.Index");
        paperMouth.OpenAmount = 0.8f;
        Expect(
            Math.Abs(s_paperMouthOpenAmount - 0.8f) < 0.0001f,
            "PaperMouth.OpenAmount set forwarded");
        Expect(
            Math.Abs(paperMouth.OpenAmount - 0.8f) < 0.0001f,
            "PaperMouth.OpenAmount get forwarded");
        paperMouth.BoneName = "LowerJaw";
        Expect(s_paperMouthBoneName == "LowerJaw", "PaperMouth.BoneName set forwarded");
        Expect(paperMouth.BoneName == "LowerJaw", "PaperMouth.BoneName get forwarded");

        SkeletonAttachModifier attach = host.AttachAt(1);
        Expect(attach.Index == 1, "SkeletonAttachModifier.Index");
        attach.BoneName = "PropSocket";
        Expect(s_attachBoneName == "PropSocket", "SkeletonAttachModifier.BoneName set forwarded");
        Expect(attach.BoneName == "PropSocket", "SkeletonAttachModifier.BoneName get forwarded");
        attach.Child = child;
        Expect(s_attachChildObjectId == 42UL, "SkeletonAttachModifier.Child set forwarded");
        Expect(attach.Child != null && attach.Child.Id == 42UL,
            "SkeletonAttachModifier.Child get forwarded");

        LookAt lookAt = host.LookAtAt(2);
        Expect(lookAt.Index == 2, "LookAt.Index");
        lookAt.Target = new Vec3(1.0f, 2.0f, 3.0f);
        Expect(
            Math.Abs(s_lookAtTargetX - 1.0f) < 0.0001f &&
            Math.Abs(s_lookAtTargetY - 2.0f) < 0.0001f &&
            Math.Abs(s_lookAtTargetZ - 3.0f) < 0.0001f,
            "LookAt.Target set forwarded");
        Expect(lookAt.Target == new Vec3(1.0f, 2.0f, 3.0f), "LookAt.Target get forwarded");
        lookAt.BoneName = "Neck";
        Expect(s_lookAtBoneName == "Neck", "LookAt.BoneName set forwarded");
        Expect(lookAt.BoneName == "Neck", "LookAt.BoneName get forwarded");

        SpringBone spring = host.SpringBoneAt(3);
        Expect(spring.Index == 3, "SpringBone.Index");
        spring.RootBoneName = "Logo";
        Expect(s_springRootBoneName == "Logo", "SpringBone.RootBoneName set forwarded");
        Expect(spring.RootBoneName == "Logo", "SpringBone.RootBoneName get forwarded");
        spring.EndBoneName = "LogoTip";
        Expect(s_springEndBoneName == "LogoTip", "SpringBone.EndBoneName set forwarded");
        Expect(spring.EndBoneName == "LogoTip", "SpringBone.EndBoneName get forwarded");
        spring.Stiffness = 0.45f;
        Expect(Math.Abs(s_springStiffness - 0.45f) < 0.0001f, "SpringBone.Stiffness set forwarded");
        Expect(Math.Abs(spring.Stiffness - 0.45f) < 0.0001f, "SpringBone.Stiffness get forwarded");
        spring.Drag = 0.3f;
        Expect(Math.Abs(s_springDrag - 0.3f) < 0.0001f, "SpringBone.Drag set forwarded");
        Expect(Math.Abs(spring.Drag - 0.3f) < 0.0001f, "SpringBone.Drag get forwarded");
        spring.Gravity = new Vec3(0.0f, 1.0f, -9.8f);
        Expect(
            Math.Abs(s_springGravityY - 1.0f) < 0.0001f &&
            Math.Abs(s_springGravityZ - -9.8f) < 0.0001f,
            "SpringBone.Gravity set forwarded");
        Expect(spring.Gravity == new Vec3(0.0f, 1.0f, -9.8f), "SpringBone.Gravity get forwarded");
        spring.EndBoneLength = 0.25f;
        Expect(Math.Abs(s_springEndLength - 0.25f) < 0.0001f, "SpringBone.EndBoneLength set forwarded");
        Expect(Math.Abs(spring.EndBoneLength - 0.25f) < 0.0001f, "SpringBone.EndBoneLength get forwarded");

        s_addedModifierIndex = 4;
        SpringBone letterD = host.AddSpringBone();
        Expect(s_lastAddedModifierType == "SpringBone", "AddSpringBone type forwarded");
        letterD.RootBoneName = "letter_D";
        letterD.EndBoneName = "GEO-logo-letter_W";
        Expect(letterD.RootBoneName == "letter_D", "logo letter_D root");
        Expect(letterD.EndBoneName == "GEO-logo-letter_W", "logo letter_D end");
        SpringBone ear = host.AddSpringBone();
        ear.RootBoneName = "P-ear-1-L";
        Expect(ear.RootBoneName == "P-ear-1-L", "CloudRig ear root");
    }

    static void RunDecemberGameplaySmokeTests()
    {
        GameplayAutoloads.ResetForTests();
        GameStatus.SetState(GameState.Gameplay);
        Expect(GameStatus.AllowsGameplayInput, "GameStatus gameplay input");
        GameSettings.Apply("auto_save", false);
        Expect(!GameSettings.AutoSave, "GameSettings auto_save");
        GameSettings.Apply("auto_save", true);
        GameSettings.MasterVolume = 0.6f;
        GameSettings.MusicVolume = 0.4f;
        GameSettings.AmbienceVolume = 0.5f;
        GameSettings.SfxVolume = 0.7f;
        GameSettings.UiVolume = 0.8f;
        Expect(Audio.TryGetBusVolumes(out AudioBusVolumes vols) &&
               Math.Abs(vols.Master - 0.6f) < 0.001f &&
               Math.Abs(vols.Music - 0.4f) < 0.001f &&
               Math.Abs(vols.Ambience - 0.5f) < 0.001f &&
               Math.Abs(vols.Sfx - 0.7f) < 0.001f &&
               Math.Abs(vols.Ui - 0.8f) < 0.001f,
            "GameSettings pushes all 5 volumes to Audio bus C-ABI");
        Expect(Audio.TryGetDogWalkStats(out DogWalkAudioStats audioStats) &&
               audioStats.PlacedSources >= 137 &&
               audioStats.MusicLayers == 14 &&
               audioStats.MusicZones >= 8,
            "Audio.TryGetDogWalkStats returns placed sources / layers / zones");
        Expect(Audio.TryGetParticleStats(out WorldParticleStats fxStats) &&
               fxStats.SnowAlive > 0 &&
               fxStats.FootprintsActive > 0 &&
               fxStats.CollisionBoxes >= 1,
            "Audio.TryGetParticleStats returns snow / footprints / boxes");
        int toppleTicks = 0;
        Topple.Register(_ => toppleTicks++);
        Wiggle.Register(_ => { });
        Topple.Tick(0.016f);
        Expect(toppleTicks == 1, "Topple ticks");
        Expect(Wiggle.Count == 1, "Wiggle registered");
        int hostReady = 0;
        int hostReset = 0;
        int hostPostCamera = 0;
        int hostTicks = 0;
        bool hostLastPaused = false;
        string origPrimary = GameplayHost.PrimaryActorGroup;
        string origSecondary = GameplayHost.SecondaryActorGroup;
        string origSubdir = GameplayHost.DefaultSaveSubdir;
        bool origInInteraction = Persist.ActorInInteraction;
        GameState origState = GameStatus.Current;
        bool origBlockAutoSave = Persist.BlockAutoSave;
        bool origSequenceGate = Persist.SequenceGateActive;
        try
        {
            GameplayHost.PrimaryActorGroup = "TestPrimary";
            GameplayHost.SecondaryActorGroup = "TestSecondary";
            GameplayHost.DefaultSaveSubdir = "TestGame";
            Expect(GameplayHost.PrimaryActorGroup == "TestPrimary" &&
                   GameplayHost.SecondaryActorGroup == "TestSecondary" &&
                   GameplayHost.DefaultSaveSubdir == "TestGame",
                "GameplayHost actor/save defaults round-trip");
            Expect(GameplayHost.IsNativeRegistered, "GameplayHost.IsNativeRegistered matches ABI state");

            GameplayHost.SetReadyHook(() => hostReady++);
            GameplayHost.SetResetHook(() => hostReset++);
            GameplayHost.SetPostCameraTickHook((dt, paused) =>
            {
                if (dt > 0f && !paused)
                {
                    hostPostCamera++;
                    return true;
                }

                return false;
            });
            Expect(GameplayHost.InvokePostCameraTick(0.016f, paused: false) && hostPostCamera == 1,
                "GameplayHost post-camera tick hook returns dirty");
            Expect(!GameplayHost.InvokePostCameraTick(0.016f, paused: true) && hostPostCamera == 1,
                "GameplayHost post-camera tick hook paused branch");
            GameplayHost.InvokeReady();
            GameplayHost.InvokeReset();
            Expect(hostReady == 1 && hostReset == 1, "GameplayHost ready/reset hooks");

            GameStatus.SetState(GameState.Gameplay);
            Persist.BlockAutoSave = false;
            Persist.SequenceGateActive = false;
            Persist.ActorInInteraction = true;
            Expect(!Persist.CanSave, "Persist.ActorInInteraction blocks CanSave");
            Persist.ActorInInteraction = false;
            Expect(Persist.CanSave, "Persist.CanSave restores after ActorInInteraction clears");

            GameplayHost.SetPlaytestStatusProvider(() => "fsm custom loco 1 msg Custom");
            Expect(GameplayHost.GetPlaytestStatus() == "fsm custom loco 1 msg Custom",
                "GameplayHost playtest status provider");
            GameplayHost.SetTickHook((dt, paused) =>
            {
                if (dt > 0f)
                {
                    hostTicks++;
                }

                hostLastPaused = paused;
            });
            GameplayHost.Tick(0.016f, paused: true);
            Expect(hostTicks == 1 && hostLastPaused, "GameplayHost tick hook");
        }
        finally
        {
            GameplayHost.PrimaryActorGroup = origPrimary;
            GameplayHost.SecondaryActorGroup = origSecondary;
            GameplayHost.DefaultSaveSubdir = origSubdir;
            Persist.ActorInInteraction = origInInteraction;
            Persist.BlockAutoSave = origBlockAutoSave;
            Persist.SequenceGateActive = origSequenceGate;
            GameStatus.SetState(origState);
            GameplayHost.SetReadyHook(null);
            GameplayHost.SetResetHook(null);
            GameplayHost.SetPostCameraTickHook(null);
            GameplayHost.SetTickHook(null);
            GameplayHost.SetPlaytestStatusProvider(null);
        }
        Expect(GameplayHost.GetPlaytestStatus() == null, "GameplayHost status cleared");
        GameplayAutoloads.ResetForTests();
    }

    static void RunShellAutoSaveSyncTests()
    {
        string origSaveDir = Persist.SaveDirectory;
        string? origSettingsDir = GameSettings.SettingsDirectory;
        string tmp = Path.Combine(Path.GetTempPath(), "blunder-shell-autosave-sync-" + Guid.NewGuid().ToString("N"));
        try
        {
            Directory.CreateDirectory(tmp);
            GameplayAutoloads.ResetForTests();
            Persist.SaveDirectory = tmp;
            GameSettings.SettingsDirectory = null;
            GameStatus.SetState(GameState.Gameplay);
            GameSettings.AutoSave = true;
            GameSettings.Save();

            // Simulate native GameShell::applySettings() disabling Auto-Save in the same session.
            s_shellRequests = 0u;
            File.WriteAllText(GameSettings.SettingsPath, "auto_save=0\ndof=0\n");
            PlayShell.RequestAction(PlayShell.ReqSettingsReload);

            // RequestAutoSave must reload before checking GameSettings.AutoSave.
            Persist.RequestAutoSave();
            Expect(!GameSettings.AutoSave, "RequestAutoSave syncs native auto_save=0");
            Expect(!GameSettings.Dof, "RequestAutoSave syncs native dof=0");
            Expect(PlayShell.PeekRequests() == 0u, "RequestAutoSave acks ReqSettingsReload");
            Expect(Persist.SaveCount == 0 && !Persist.SaveExists(), "RequestAutoSave skips save when auto_save=0");

            // Persist.Tick must also reload before deciding whether to auto-save.
            GameSettings.AutoSave = true;
            File.WriteAllText(GameSettings.SettingsPath, "auto_save=0\ndof=0\n");
            PlayShell.RequestAction(PlayShell.ReqSettingsReload);
            Persist.Tick(Persist.AutoSaveInterval + 1f);
            Expect(!GameSettings.AutoSave, "Persist.Tick syncs native auto_save=0");
            Expect(Persist.SaveCount == 0 && !Persist.SaveExists(), "Persist.Tick skips save when auto_save=0");

            // A later managed GameSettings.Store must not restore the stale auto_save=1 value.
            GameSettings.AutoSave = true;
            File.WriteAllText(GameSettings.SettingsPath, "auto_save=0\ndof=0\n");
            s_shellRequests = 0u;
            PlayShell.RequestAction(PlayShell.ReqSettingsReload);
            GameSettings.Store("mouse_sensitivity", 1.5f);
            Expect(!GameSettings.AutoSave, "GameSettings.Store keeps native auto_save=0");
            Expect(PlayShell.PeekRequests() == 0u && s_lastShellAckMask == PlayShell.ReqSettingsReload &&
                s_lastShellAckOk == 1,
                "GameSettings.Store acks ReqSettingsReload over C-ABI");
            string storedBody = File.ReadAllText(GameSettings.SettingsPath);
            Expect(storedBody.Contains("auto_save=0", StringComparison.Ordinal),
                "settings.cfg preserves auto_save=0 after managed Store");
            Expect(storedBody.Contains("mouse_sensitivity=1.5", StringComparison.Ordinal),
                "settings.cfg writes managed mouse_sensitivity");

            // Simulate native GameShell::resetSettingsToDefaults() re-enabling Auto-Save.
            File.WriteAllText(GameSettings.SettingsPath, "auto_save=1\ndof=1\n");
            PlayShell.RequestAction(PlayShell.ReqSettingsReload);
            Persist.ProcessShellMarkers();
            Expect(GameSettings.AutoSave, "ProcessShellMarkers reloads auto_save=1");
            Expect(GameSettings.Dof, "ProcessShellMarkers reloads dof=1");
            Expect(PlayShell.PeekRequests() == 0u, "ProcessShellMarkers acks ReqSettingsReload");
            Persist.RequestAutoSave();
            Expect(Persist.SaveCount == 1 && Persist.SaveExists(),
                "RequestAutoSave writes save once auto_save is re-enabled");

            // ManualSave request writes save and acks over C-ABI without creating disk marker files.
            PlayShell.RequestAction(PlayShell.ReqManualSave);
            Persist.ProcessShellMarkers();
            Expect(Persist.SaveCount == 2 && PlayShell.PeekRequests() == 0u &&
                s_lastShellAckMask == PlayShell.ReqManualSave && s_lastShellAckOk == 1,
                "ProcessShellMarkers handles and acks ReqManualSave");

            // ContinueLoad request loads save and acks over C-ABI without creating disk marker files.
            PlayShell.RequestAction(PlayShell.ReqContinueLoad);
            Persist.ProcessShellMarkers();
            Expect(PlayShell.PeekRequests() == 0u &&
                s_lastShellAckMask == PlayShell.ReqContinueLoad && s_lastShellAckOk == 1,
                "ProcessShellMarkers handles and acks ReqContinueLoad");

            // GameplayAutoloads.Tick syncs ReqSettingsReload before auto-save logic.
            File.WriteAllText(GameSettings.SettingsPath, "auto_save=0\ndof=0\n");
            PlayShell.RequestAction(PlayShell.ReqSettingsReload);
            GameplayAutoloads.Tick(0.016f);
            Expect(!GameSettings.AutoSave, "GameplayAutoloads.Tick syncs auto_save=0");
            Expect(PlayShell.PeekRequests() == 0u,
                "GameplayAutoloads.Tick acks ReqSettingsReload");
            Expect(!File.Exists(Path.Combine(tmp, "pending_settings_reload")) &&
                !File.Exists(Path.Combine(tmp, "pending_manual_save")) &&
                !File.Exists(Path.Combine(tmp, "pending_continue")),
                "C-ABI shell request flow creates zero pending_* marker files");

            Expect(PlayHud.IsDynamic, "PlayHud.IsDynamic via stub");
            Expect(PlayHud.SetBool("subtitle-visible", true) &&
                PlayHud.TryGetBool("subtitle-visible", out bool hb) && hb,
                "PlayHud bool round-trip");
            Expect(PlayHud.SetInt("prompt-count", 4) &&
                PlayHud.TryGetInt("prompt-count", out int hi) && hi == 4,
                "PlayHud int round-trip");
            Expect(PlayHud.SetFloat("prompt-x", 12.5f) &&
                PlayHud.TryGetFloat("prompt-x", out float hf) && Math.Abs(hf - 12.5f) < 1e-3f,
                "PlayHud float round-trip");
            Expect(PlayHud.SetString("subtitle-text", "Dynamic") &&
                PlayHud.TryGetString("subtitle-text", out string hs) && hs == "Dynamic",
                "PlayHud string round-trip");
            Expect(PlayHud.SetImage("prompt-icon", "Assets/UI/icon.png") &&
                s_hudImage == "Assets/UI/icon.png",
                "PlayHud SetImage forwarded");
            s_hudHasCallback = true;
            Expect(PlayHud.TryPollCallback(out string cbName, out string cbArg) &&
                cbName == "start-clicked" && cbArg == "ok",
                "PlayHud TryPollCallback returns queued event");
            Expect(!PlayHud.TryPollCallback(out _, out _),
                "PlayHud TryPollCallback returns false when queue empty");
        }
        finally
        {
            GameplayAutoloads.ResetForTests();
            Persist.SaveDirectory = origSaveDir;
            GameSettings.SettingsDirectory = origSettingsDir;
            if (Directory.Exists(tmp))
            {
                Directory.Delete(tmp, recursive: true);
            }
        }
    }

    static void RunLeashWrapAndResetTests()
    {
        List<(ulong Id, Vec3 Position)> singlePivot = [(101UL, new Vec3(0f, 0f, 0f))];

        // 1. Wrap around pivot on the Side.Right -> Side.Left crossing, verify it stays wrapped,
        //    then verify it unwraps cleanly when the dog returns to the original side.
        LeashSim.ResetTopology();
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, -0.5f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 0, "leash starts unwrapped");

        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, 2f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 1, "leash wraps when crossing pivot");
        float wrappedLen = LeashSim.PathLength;
        float expectedWrapped =
            MathF.Sqrt(4.25f) + MathF.Sqrt(8f);
        Expect(MathF.Abs(wrappedLen - expectedWrapped) < 0.01f,
            $"wrapped path bends through pivot (got {wrappedLen:F3}, expected {expectedWrapped:F3})");

        // Still bent around the same side -> must remain wrapped.
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(1f, 2f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 1, "legitimate obstacle wrap is preserved");

        // Swing back to the original side -> pivot must release and path becomes straight.
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, -0.5f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 0, "leash unwraps when swinging back across pivot");
        Expect(MathF.Abs(LeashSim.PathLength - 4f) < 0.01f,
            $"unwrapped path returns to direct distance (got {LeashSim.PathLength:F3})");

        // 2. Mirror orientation (Side.Left -> Side.Right crossing) also wraps and unwraps.
        LeashSim.ResetTopology();
        LeashSim.Wrap(new Vec3(-2f, 0.5f, 0f), new Vec3(2f, 0.5f, 0f), singlePivot);
        LeashSim.Wrap(new Vec3(-2f, 0.5f, 0f), new Vec3(2f, -2f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 1, "mirror wrap snaps pivot");
        LeashSim.Wrap(new Vec3(-2f, 0.5f, 0f), new Vec3(2f, 0.5f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 0, "mirror wrap unwraps pivot");

        // 3. StuckDot hairpin release (matches intro-to-gameplay telemetry: both actors
        //    end up on the same side of the snowman pivot at (0,0), ~0.26m apart).
        LeashSim.ResetTopology();
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, -0.5f, 0f), singlePivot);
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(3.5f, 2.7f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 1, "pivot wraps before handler approaches dog");

        LeashSim.Wrap(new Vec3(3.3f, 2.5f, 0f), new Vec3(3.5f, 2.7f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 0, "hairpin wrap releases via StuckDot");
        Expect(LeashSim.PathLength < 0.5f,
            $"hairpin release restores direct path length (got {LeashSim.PathLength:F3})");

        // 4. Degenerate length release: handler moving onto the snapped pivot releases it.
        LeashSim.ResetTopology();
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, -0.5f, 0f), singlePivot);
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, 2f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 1, "pivot wraps before handler reaches it");
        LeashSim.Wrap(new Vec3(0f, 0f, 0f), new Vec3(2f, 2f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 0, "zero-length segment releases snapped pivot");

        // 5. Multiple pivots wrap and unwind cleanly in reverse order.
        List<(ulong Id, Vec3 Position)> twoPivots =
        [
            (201UL, new Vec3(-1f, 0f, 0f)),
            (202UL, new Vec3(1f, 0f, 0f)),
        ];
        LeashSim.ResetTopology();
        LeashSim.Wrap(new Vec3(-3f, -0.5f, 0f), new Vec3(3f, -0.5f, 0f), twoPivots);
        LeashSim.Wrap(new Vec3(-3f, -0.5f, 0f), new Vec3(3f, 2.5f, 0f), twoPivots);
        Expect(LeashSim.SnappedPivots >= 1, "multi-pivot crossing wraps");
        LeashSim.Wrap(new Vec3(-3f, -0.5f, 0f), new Vec3(3f, -0.5f, 0f), twoPivots);
        Expect(LeashSim.SnappedPivots == 0, "multi-pivot unwind releases all pivots");
        Expect(MathF.Abs(LeashSim.PathLength - 6f) < 0.01f,
            $"multi-pivot unwind restores straight length (got {LeashSim.PathLength:F3})");

        // 6. Anchor state changes reset stale topology; tiny jitter while secured preserves it.
        LeashSim.ClearFixedAnchor();
        LeashSim.ResetTopology();
        LeashSim.SetFixedAnchor(true, new Vec3(-2f, -0.5f, 0f));
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, -0.5f, 0f), singlePivot);
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, 2f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 1, "secured anchor wraps pivot");
        LeashSim.SetFixedAnchor(true, new Vec3(-2.05f, -0.5f, 0f));
        Expect(LeashSim.SnappedPivots == 1, "small anchor jitter preserves wrap");
        LeashSim.ClearFixedAnchor();
        Expect(LeashSim.SnappedPivots == 0 && LeashSim.PathLength == 0f,
            "clearing fixed anchor resets stale leash topology");

        // 7. Moving fixed anchor to a distant anchor resets stale topology.
        LeashSim.SetFixedAnchor(true, new Vec3(-2f, -0.5f, 0f));
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, -0.5f, 0f), singlePivot);
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, 2f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 1, "first fixed anchor wraps pivot");
        LeashSim.SetFixedAnchor(true, new Vec3(10f, 10f, 0f));
        Expect(LeashSim.SnappedPivots == 0 && LeashSim.PathLength == 0f,
            "switching fixed anchor resets stale leash topology");

        // 8. GameplayAutoloads preserves wrap across pause (screen 2) and resets on return to title (screen 0).
        GameplayAutoloads.ResetForTests();
        s_shellScreen = 1;
        GameplayAutoloads.Tick(0.016f, paused: false);
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, -0.5f, 0f), singlePivot);
        LeashSim.Wrap(new Vec3(-2f, -0.5f, 0f), new Vec3(2f, 2f, 0f), singlePivot);
        Expect(LeashSim.SnappedPivots == 1, "active session has wrapped pivot");

        s_shellScreen = 2;
        GameplayAutoloads.Tick(0.016f, paused: true);
        Expect(LeashSim.SnappedPivots == 1, "pause screen preserves wrapped pivot");

        s_shellScreen = 1;
        GameplayAutoloads.Tick(0.016f, paused: false);
        Expect(LeashSim.SnappedPivots == 1, "resuming from pause preserves wrapped pivot");

        s_shellScreen = 0;
        GameplayAutoloads.Tick(0.016f, paused: true);
        Expect(LeashSim.SnappedPivots == 0 && LeashSim.PathLength == 0f,
            "returning to title screen resets stale leash topology");

        // 9. Title-screen visual-only ribbon updates may wrap on the backdrop without
        //    leaking stale wrap topology into gameplay — both on initial title and when
        //    returning to title — while preserving live ribbon rendering and normal
        //    gameplay wrapping.
        const ulong leashId = 9000UL;
        const ulong dogId = 9001UL;
        const ulong handlerId = 9002UL;
        const ulong pivotId = 9003UL;
        const string primaryGroup = "TestPrimary";
        const string handlerGroup = "TestHandler";
        const string pivotGroup = "TestPivots";
        float expectedDirectLen = MathF.Sqrt(16f + 6.25f);
        try
        {
            s_leashEntityId = leashId;
            s_leashPrimaryGroup = primaryGroup;
            s_leashHandlerGroup = handlerGroup;
            s_leashPivotGroup = pivotGroup;
            s_groupObjects[primaryGroup] = [dogId];
            s_groupObjects[handlerGroup] = [handlerId];
            s_groupObjects[pivotGroup] = [pivotId];
            s_objectPositions[pivotId] = new Vec3(0f, 0f, 0f);

            // 9a. Initial title screen creates a visual wrap, which is cleared on entering gameplay.
            GameplayAutoloads.ResetForTests();
            s_shellScreen = 0;
            s_line3dSetCalls = 0;
            s_objectPositions[handlerId] = new Vec3(-2f, -0.5f, 0f);
            s_objectPositions[dogId] = new Vec3(2f, -0.5f, 0f);
            GameplayAutoloads.Tick(0.016f, paused: true);
            Expect(s_line3dSetCalls == 1 && LeashSim.SnappedPivots == 0,
                "initial title screen renders live leash ribbon");

            s_objectPositions[dogId] = new Vec3(2f, 2f, 0f);
            GameplayAutoloads.Tick(0.016f, paused: true);
            Expect(s_line3dSetCalls == 2 && LeashSim.SnappedPivots == 1,
                "initial title backdrop renders live visual wrap across pivot");

            s_shellScreen = 1;
            GameplayAutoloads.Tick(0.016f, paused: false);
            Expect(LeashSim.SnappedPivots == 0 &&
                   MathF.Abs(LeashSim.PathLength - expectedDirectLen) < 0.01f,
                $"entering gameplay from initial title clears menu wrap (snapped={LeashSim.SnappedPivots}, len={LeashSim.PathLength:F3})");

            // 9b. Normal gameplay wrapping still works across active ticks.
            s_objectPositions[dogId] = new Vec3(2f, -0.5f, 0f);
            GameplayAutoloads.Tick(0.016f, paused: false);
            Expect(LeashSim.SnappedPivots == 1, "active gameplay wraps pivot normally");
            GameplayAutoloads.Tick(0.016f, paused: false);
            Expect(LeashSim.SnappedPivots == 1, "active gameplay preserves wrap across ticks");

            // 9c. Returning to title screen clears gameplay wrap, keeps title ribbon live,
            //     and clears any new title-created wrap before resuming gameplay.
            s_shellScreen = 0;
            s_line3dSetCalls = 0;
            s_objectPositions[dogId] = new Vec3(2f, -0.5f, 0f);
            GameplayAutoloads.Tick(0.016f, paused: true);
            Expect(s_line3dSetCalls == 1 && LeashSim.SnappedPivots == 0,
                "returning to title clears gameplay wrap while rendering live ribbon");

            s_objectPositions[dogId] = new Vec3(2f, 2f, 0f);
            GameplayAutoloads.Tick(0.016f, paused: true);
            Expect(s_line3dSetCalls == 2 && LeashSim.SnappedPivots == 1,
                "returned title backdrop keeps live visual ribbon across pivot");

            s_shellScreen = 1;
            GameplayAutoloads.Tick(0.016f, paused: false);
            Expect(LeashSim.SnappedPivots == 0 &&
                   MathF.Abs(LeashSim.PathLength - expectedDirectLen) < 0.01f,
                $"resuming gameplay from returned title clears menu wrap (snapped={LeashSim.SnappedPivots}, len={LeashSim.PathLength:F3})");
        }
        finally
        {
            s_leashEntityId = 0;
            s_leashPrimaryGroup = "";
            s_leashHandlerGroup = "";
            s_leashPivotGroup = "";
            s_groupObjects.Clear();
            s_objectPositions.Clear();
            s_line3dSetCalls = 0;
            GameplayAutoloads.ResetForTests();
            s_shellScreen = 0;
        }
    }

    static void RunSyncFireOneShotSmokeTests()
    {
        s_treeActive = 1;
        s_lastOneShotClip = "";

        AnimationSyncGroup group = AnimationSyncGroup.Create();
        ObjectHandle player = ObjectHandle.GetOrCreate(7);
        Expect(group.Join(player), "Sync Fire OneShot group join");

        SyncGroupFireInstruction[] instructions =
        [
            new SyncGroupFireInstruction
            {
                Player = player,
                ClipName = "trip",
            },
        ];
        Expect(group.Fire(instructions), "Sync Fire on active-tree member");
        Expect(s_lastOneShotClip == "trip", "Sync Fire routes to native OneShot path");
        Expect(s_treeActive == 1, "Sync Fire keeps tree active");

        Expect(group.Destroy(), "Sync Fire OneShot group destroy");
    }

    static void RunSyncGroupAndCineSmokeTests()
    {
        s_syncGroupId = 100;
        s_lastSuppressFlag = -1;
        s_inCine = 0;
        s_inputSuppressed = 0;
        s_lastFireCount = 0;
        s_lastFireSameNameClip = "";
        s_lastFireSameNameSeek = -1f;

        AnimationSyncGroup group = AnimationSyncGroup.Create();
        Expect(group.GroupId == 101UL, "AnimationSyncGroup.Create");

        ObjectHandle player = ObjectHandle.GetOrCreate(7);
        Expect(group.Join(player), "AnimationSyncGroup.Join");
        Expect(s_lastJoinGroupId == 101UL && s_lastJoinPlayerId == 7UL, "Join forwarded");

        SyncGroupFireInstruction[] instructions =
        [
            new SyncGroupFireInstruction
            {
                Player = player,
                ClipName = "walk",
                SeekSeconds = 0.25f,
            },
        ];
        Expect(group.Fire(instructions), "AnimationSyncGroup.Fire");
        Expect(s_lastFireCount == 1, "Fire forwarded instruction count");
        Expect(
            !group.Fire(ReadOnlySpan<SyncGroupFireInstruction>.Empty),
            "AnimationSyncGroup.Fire empty");

        Expect(group.FireSameName("idle"), "AnimationSyncGroup.FireSameName");
        Expect(s_lastFireSameNameClip == "idle", "FireSameName clip forwarded");
        Expect(group.FireSameName("run", 0.5f), "AnimationSyncGroup.FireSameName seek");
        Expect(
            s_lastFireSameNameClip == "run" &&
            Math.Abs(s_lastFireSameNameSeek - 0.5f) < 0.0001f,
            "FireSameName seek forwarded");

        Expect(group.Leave(player), "AnimationSyncGroup.Leave");
        Expect(s_lastLeaveGroupId == 101UL && s_lastLeavePlayerId == 7UL, "Leave forwarded");
        Expect(group.Destroy(), "AnimationSyncGroup.Destroy");

        Expect(CineSegment.Enter(), "CineSegment.Enter");
        Expect(s_lastSuppressFlag == 0, "Enter default suppress flag");
        Expect(CineSegment.IsInCine, "CineSegment.IsInCine");
        Expect(!CineSegment.IsGameplayInputSuppressed, "CineSegment not suppressed");
        Expect(CineSegment.Enter(suppressGameplayInput: true), "CineSegment.Enter suppress");
        Expect(s_lastSuppressFlag == 1, "Enter suppress forwarded");
        Expect(CineSegment.IsGameplayInputSuppressed, "CineSegment suppressed");
        Expect(CineSegment.End(), "CineSegment.End");
        Expect(!CineSegment.IsInCine, "CineSegment not in cine after End");

        Expect(
            Native.blunder_sync_group_create() == 102UL,
            "Native sync_group_create after register");
        Expect(
            Native.blunder_cine_enter(1) == Native.Ok,
            "Native cine_enter after register");
    }

    static void RunPhysicsGroupsAndCctSmokeTests()
    {
        s_groups.Clear();
        s_cctVelX = 0f;
        s_cctVelY = 0f;
        s_cctVelZ = 0f;
        s_cctOnFloor = 0;
        s_cctOnWall = 0;
        s_cctOnCeiling = 0;
        s_hasCct = 1;
        s_moveAndSlideCalls = 0;
        s_lastRayOx = 0f;

        ObjectHandle handle = ObjectHandle.GetOrCreate(7);
        handle.AddGroup("TerrainIce");
        Expect(handle.IsInGroup("TerrainIce"), "ObjectHandle.IsInGroup");
        Expect(handle.Groups.Length == 1 && handle.Groups[0] == "TerrainIce",
            "ObjectHandle.Groups");
        ObjectHandle[] found = ObjectHandle.FindObjectsInGroup("TerrainIce");
        Expect(found.Length == 1 && found[0].Id == 7UL, "FindObjectsInGroup via stub");
        handle.RemoveGroup("TerrainIce");
        Expect(!handle.IsInGroup("TerrainIce"), "RemoveGroup");

        Expect(
            Physics.Raycast(
                new Vec3(0f, 0f, 5f), new Vec3(0f, 0f, -1f), 20f, 0xFFFFFFFFu, false,
                out PhysicsHit hit) &&
            hit.Hit &&
            hit.Distance == 4f &&
            hit.Groups.Length == 1 &&
            hit.Groups[0] == "TerrainIce",
            "Physics.Raycast via stub");
        Expect(s_lastRayOx == 0f, "Raycast origin forwarded");

        Expect(
            Physics.CapsuleCast(
                new Vec3(0f, 0f, 6f), Quat.Identity, 0.5f, 1f, new Vec3(0f, 0f, -1f),
                20f, 0xFFFFFFFFu, false, out PhysicsHit sweep) &&
            sweep.Hit,
            "Physics.CapsuleCast via stub");

        CharacterController? cct = handle.CharacterController;
        Expect(cct != null, "CharacterController façade present");
        if (cct != null)
        {
            cct.Velocity = new Vec3(1f, 0f, -9.81f);
            Expect(
                Math.Abs(cct.Velocity.X - 1f) < 0.0001f &&
                Math.Abs(cct.Velocity.Z + 9.81f) < 0.0001f,
                "CharacterController.Velocity round-trip");
            Expect(cct.MoveAndSlide(), "CharacterController.MoveAndSlide via stub");
            Expect(s_moveAndSlideCalls == 1, "MoveAndSlide forwarded once");
            Expect(cct.IsOnFloor, "IsOnFloor via stub");
        }

        Expect(
            Native.blunder_physics_raycast(
                new BlunderPhysicsRay
                {
                    oz = 5f,
                    dz = -1f,
                    max_distance = 20f,
                    mask = 0xFFFFFFFFu,
                },
                out BlunderPhysicsHit nativeHit) == Native.Ok &&
            nativeHit.hit != 0,
            "Native raycast after register (no DllImport)");
    }

    static void RunSceneQuerySmokeTests()
    {
        Expect(ObjectHandle.Find("") == null, "Find empty name is null");
        Expect(ObjectHandle.Find("Missing") == null, "Find missing name is null");

        ObjectHandle? pivot = ObjectHandle.Find("Pivot");
        Expect(pivot != null && pivot.Id == 11UL && pivot.Name == "Pivot", "Find Pivot");
        if (pivot == null)
        {
            return;
        }

        Expect(
            pivot.Parent != null && pivot.Parent.Id == 10UL && pivot.Parent.Name == "Root",
            "Parent is Root");
        Expect(pivot.Parent!.Children.Length == 1 && pivot.Parent.Children[0].Id == pivot.Id,
            "Root children are one level");
        Expect(
            pivot.WorldPosition.X == 10f && pivot.WorldPosition.Y == 2f &&
            pivot.WorldPosition.Z == 4f,
            "WorldPosition via stub");
        Expect(
            pivot.Position.X == 1f && pivot.Position.Y == 2f && pivot.Position.Z == 3f,
            "Position stays the local property");
    }

    static void RunDebugDrawSmokeTests()
    {
        s_lastDebugDraw = "";
        Draw.Line(new Vec3(1f, 2f, 3f), new Vec3(4f, 5f, 6f), new Vec3(1f, 0f, 0f),
            0.25f);
        Expect(s_lastDebugDraw == "line:1,2,3,4,5,6,1,0,0,1,0.25,1",
            "Draw.Line via stub");

        Draw.SetInGameEnabled(true);
        Expect(Draw.IsInGameEnabled(), "Draw InGame switch");

        Native.ClearRegistrationForTests();
        bool threw = false;
        try
        {
            Draw.Line(new Vec3(0f, 0f, 0f), new Vec3(1f, 0f, 0f), new Vec3(1f, 1f, 1f));
        }
        catch
        {
            threw = true;
        }

        Expect(!threw, "Draw.Line no-ops without ABI");
    }

    static void Expect(bool condition, string label)
    {
        if (condition)
        {
            Console.WriteLine($"OK: {label}");
            return;
        }

        Fail(label);
    }

    static void Fail(string label)
    {
        Console.Error.WriteLine($"FAIL: {label}");
        ++s_failures;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAbiVersion() => 42;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAbiVersion23() => 23;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static ulong StubObjectCreate() => 7;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectDestroy(ulong id) => id == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectIsValid(ulong id) => id == 0 ? 0 : 1;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSetBool(ulong id, byte* className, byte* propertyName, int value) =>
        id == 0 || className == null || propertyName == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGetBool(ulong id, byte* className, byte* propertyName, int* outValue)
    {
        if (outValue == null || id == 0 || className == null || propertyName == null)
        {
            return Native.Error;
        }

        *outValue = 1;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static ulong StubAddBehaviour(ulong id, byte* typeName) =>
        id == 0 || typeName == null ? 0UL : 99UL;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubRemoveBehaviour(ulong id, ulong behaviourId) =>
        id == 0 || behaviourId == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubBehaviourCount(ulong id) => id == 0 ? 0 : 1;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static ulong StubBehaviourIdAt(ulong id, int index) =>
        id == 0 || index < 0 ? 0UL : 99UL;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSetPeer(ulong id, ulong behaviourId, void* peer) =>
        id == 0 || behaviourId == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static void* StubGetPeer(ulong id, ulong behaviourId) =>
        id == 0 || behaviourId == 0 ? null : (void*)0x1;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSetVec3(
        ulong id, byte* className, byte* propertyName, float x, float y, float z) =>
        id == 0 || className == null || propertyName == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGetVec3(
        ulong id, byte* className, byte* propertyName, float* x, float* y, float* z)
    {
        if (outMissing(id, className, propertyName, x, y, z))
        {
            return Native.Error;
        }

        *x = 1;
        *y = 2;
        *z = 3;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSetQuat(
        ulong id,
        byte* className,
        byte* propertyName,
        float x,
        float y,
        float z,
        float w)
    {
        if (id == 0 || className == null || propertyName == null)
        {
            return Native.Error;
        }

        s_quatX = x;
        s_quatY = y;
        s_quatZ = z;
        s_quatW = w;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGetQuat(
        ulong id,
        byte* className,
        byte* propertyName,
        float* x,
        float* y,
        float* z,
        float* w)
    {
        if (id == 0 || className == null || propertyName == null || x == null ||
            y == null || z == null || w == null)
        {
            return Native.Error;
        }

        *x = s_quatX;
        *y = s_quatY;
        *z = s_quatZ;
        *w = s_quatW;
        return Native.Ok;
    }

    static bool outMissing(
        ulong id, byte* className, byte* propertyName, float* x, float* y, float* z) =>
        id == 0 || className == null || propertyName == null || x == null || y == null ||
        z == null;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSetTickHook(byte* className, void* hook) =>
        className == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSetReadyHook(byte* className, void* hook) =>
        className == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSetDestroyHook(byte* className, void* hook) =>
        className == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubClearHooks() => Native.Ok;

    static float s_locoX;
    static float s_locoY;
    static float s_mouseDx;
    static float s_mouseDy;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGetMove(float* x, float* y)
    {
        *x = s_locoX;
        *y = s_locoY;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGetPan(float* x, float* y)
    {
        *x = 0.3f;
        *y = -0.4f;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGetPad(float* x, float* y, int* active)
    {
        if (x != null)
        {
            *x = 0f;
        }

        if (y != null)
        {
            *y = 0f;
        }

        if (active != null)
        {
            *active = 0;
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSetLocomotion(float moveX, float moveY, float aimX, float aimY, int active)
    {
        _ = aimX;
        _ = aimY;
        _ = active;
        s_locoX = moveX;
        s_locoY = moveY;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubWasJump(int* pressed)
    {
        *pressed = 1;
        return Native.Ok;
    }

    static int s_msgRegCalls;
    static uint s_nextMsgId = 100;
    static readonly List<(ulong Target, uint Id, MessageArg[] Args)> s_sentMessages = new();

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubMessageRegister(byte* name, uint* outId)
    {
        if (name == null || outId == null)
        {
            return Native.Error;
        }

        ++s_msgRegCalls;
        *outId = s_nextMsgId++;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubMessageSend(ulong target, uint id, BlunderMessageArg* args, int argc)
    {
        if (target == 0 || id == 0)
        {
            return Native.Error;
        }

        MessageArg[] copy = argc > 0 && args != null ? new MessageArg[argc] : [];
        for (int i = 0; i < copy.Length; ++i)
        {
            copy[i] = MessageArg.FromNative(in args[i]);
        }

        s_sentMessages.Add((target, id, copy));
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubMessageSetHook(
        delegate* unmanaged[Cdecl]<void*, uint, BlunderMessageArg*, int, void> hook) =>
        hook == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubMessageClearHook() => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationPlay(ulong id, byte* clipName) =>
        id == 0 || clipName == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationPlayWithFade(ulong id, byte* clipName, float fadeSeconds)
    {
        if (id == 0 || clipName == null)
        {
            return Native.Error;
        }

        s_lastFadeSeconds = fadeSeconds;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationStop(ulong id) => id == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationSetSlot(ulong id, int slotIndex, byte* clipName)
    {
        if (id == 0 || clipName == null || slotIndex < 0 || slotIndex > 1)
        {
            return Native.Error;
        }

        s_lastSlotIndex = slotIndex;
        s_lastSlotClip = Utf8ToString(clipName);
        if (slotIndex == 0)
        {
            s_slot0Clip = s_lastSlotClip;
        }
        else
        {
            s_slot1Clip = s_lastSlotClip;
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationGetSlot(ulong id, int slotIndex, byte* outName, int nameCapacity)
    {
        if (id == 0 || outName == null || nameCapacity <= 0 || slotIndex < 0 || slotIndex > 1)
        {
            return Native.Error;
        }

        string clip = slotIndex == 0 ? s_slot0Clip : s_slot1Clip;
        WriteUtf8(clip, outName, nameCapacity);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationSetBlendWeight(ulong id, float weight)
    {
        if (id == 0)
        {
            return Native.Error;
        }

        s_blendWeight = weight;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationGetBlendWeight(ulong id, float* outWeight)
    {
        if (id == 0 || outWeight == null)
        {
            return Native.Error;
        }

        *outWeight = s_blendWeight;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationSetTimeScale(ulong id, float scale)
    {
        if (id == 0)
        {
            return Native.Error;
        }

        s_timeScale = scale;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationGetTimeScale(ulong id, float* outScale)
    {
        if (id == 0 || outScale == null)
        {
            return Native.Error;
        }

        *outScale = s_timeScale;
        return Native.Ok;
    }

    static string Utf8ToString(byte* utf8)
    {
        if (utf8 == null)
        {
            return "";
        }

        int length = 0;
        while (utf8[length] != 0)
        {
            ++length;
        }

        return length == 0 ? "" : System.Text.Encoding.UTF8.GetString(utf8, length);
    }

    static void WriteUtf8(string value, byte* outBuffer, int capacity)
    {
        outBuffer[0] = 0;
        if (capacity <= 0)
        {
            return;
        }

        byte[] bytes = System.Text.Encoding.UTF8.GetBytes(value);
        int copyLen = bytes.Length < capacity - 1 ? bytes.Length : capacity - 1;
        for (int i = 0; i < copyLen; ++i)
        {
            outBuffer[i] = bytes[i];
        }

        outBuffer[copyLen] = 0;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationSetLoop(ulong id, int loop) =>
        id == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationGetPosition(ulong id, float* position)
    {
        if (id == 0 || position == null)
        {
            return Native.Error;
        }

        *position = 0.5f;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationGetLength(ulong id, float* length)
    {
        if (id == 0 || length == null)
        {
            return Native.Error;
        }

        *length = 2.0f;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationAddPoseListener(
        ulong id,
        delegate* unmanaged[Cdecl]<ulong, void*, void> hook,
        void* userdata) =>
        id == 0 || hook == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationClearPoseListeners(ulong id) =>
        id == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetActive(ulong id, int active)
    {
        if (id == 0)
        {
            return Native.Error;
        }

        s_treeActive = active;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetActive(ulong id, int* outActive)
    {
        if (id == 0 || outActive == null)
        {
            return Native.Error;
        }

        *outActive = s_treeActive;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeTravel(ulong id, byte* stateName)
    {
        if (id == 0 || stateName == null)
        {
            return Native.Error;
        }

        s_lastTravelState = Utf8ToString(stateName);
        s_currentTreeState = s_lastTravelState;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeStart(ulong id, byte* stateName)
    {
        if (id == 0 || stateName == null)
        {
            return Native.Error;
        }

        s_lastStartState = Utf8ToString(stateName);
        s_currentTreeState = s_lastStartState;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetBlendSpaceScalar(ulong id, byte* nodeName, float scalar)
    {
        if (id == 0 || nodeName == null)
        {
            return Native.Error;
        }

        s_lastBlendNode = Utf8ToString(nodeName);
        s_blendSpaceScalar = scalar;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetBlendSpaceScalar(ulong id, byte* nodeName, float* outScalar)
    {
        if (id == 0 || nodeName == null || outScalar == null)
        {
            return Native.Error;
        }

        *outScalar = s_blendSpaceScalar;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeRequestOneShot(ulong id, byte* clipName)
    {
        if (id == 0 || clipName == null)
        {
            return Native.Error;
        }

        s_lastOneShotClip = Utf8ToString(clipName);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreePlay(ulong id, byte* clipName)
    {
        if (id == 0 || clipName == null)
        {
            return Native.Error;
        }

        s_lastClipPlayClip = Utf8ToString(clipName);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetAdd2Weight(ulong id, float weight)
    {
        if (id == 0)
        {
            return Native.Error;
        }

        s_add2Weight = weight;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetAdd2Weight(ulong id, float* outWeight)
    {
        if (id == 0 || outWeight == null)
        {
            return Native.Error;
        }

        *outWeight = s_add2Weight;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetBlendSpace2DParam(
        ulong id, byte* nodeName, float x, float y)
    {
        if (id == 0 || nodeName == null)
        {
            return Native.Error;
        }

        s_lastBlend2DNode = Utf8ToString(nodeName);
        s_blendSpace2DX = x;
        s_blendSpace2DY = y;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetBlendSpace2DParam(
        ulong id, byte* nodeName, float* outX, float* outY)
    {
        if (id == 0 || nodeName == null || outX == null || outY == null)
        {
            return Native.Error;
        }

        *outX = s_blendSpace2DX;
        *outY = s_blendSpace2DY;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetAssetGuid(ulong id, byte* guid)
    {
        if (id == 0 || guid == null)
        {
            return Native.Error;
        }

        s_treeAssetGuid = Utf8ToString(guid);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetAssetGuid(ulong id, byte* outGuid, int capacity)
    {
        if (id == 0 || outGuid == null || capacity <= 0)
        {
            return Native.Error;
        }

        WriteUtf8(s_treeAssetGuid, outGuid, capacity);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetTreeParamBool(ulong id, byte* name, int value)
    {
        if (id == 0 || name == null)
        {
            return Native.Error;
        }

        _ = value;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetTreeParamBool(ulong id, byte* name, int* outValue)
    {
        if (id == 0 || name == null || outValue == null)
        {
            return Native.Error;
        }

        *outValue = 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetTreeParamFloat(ulong id, byte* name, float value)
    {
        if (id == 0 || name == null)
        {
            return Native.Error;
        }

        _ = value;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetTreeParamFloat(ulong id, byte* name, float* outValue)
    {
        if (id == 0 || name == null || outValue == null)
        {
            return Native.Error;
        }

        *outValue = 0f;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierCount(ulong id, int* outCount)
    {
        if (id == 0 || outCount == null)
        {
            return Native.Error;
        }

        *outCount = s_modifierCount;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetEnabled(ulong id, int index, int enabled)
    {
        if (id == 0 || index < 0 || index >= s_modifierEnabled.Length)
        {
            return Native.Error;
        }

        s_modifierEnabled[index] = enabled != 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetEnabled(ulong id, int index, int* outEnabled)
    {
        if (id == 0 || outEnabled == null || index < 0 ||
            index >= s_modifierEnabled.Length)
        {
            return Native.Error;
        }

        *outEnabled = s_modifierEnabled[index] ? 1 : 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierMove(ulong id, int fromIndex, int toIndex)
    {
        if (id == 0 || fromIndex < 0 || toIndex < 0 ||
            fromIndex >= s_modifierEnabled.Length ||
            toIndex >= s_modifierEnabled.Length)
        {
            return Native.Error;
        }

        (s_modifierEnabled[fromIndex], s_modifierEnabled[toIndex]) =
            (s_modifierEnabled[toIndex], s_modifierEnabled[fromIndex]);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetPaperMouthOpenAmount(ulong id, int index, float openAmount)
    {
        if (id == 0 || index != 0)
        {
            return Native.Error;
        }

        s_paperMouthOpenAmount = openAmount;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetPaperMouthOpenAmount(
        ulong id, int index, float* outOpenAmount)
    {
        if (id == 0 || index != 0 || outOpenAmount == null)
        {
            return Native.Error;
        }

        *outOpenAmount = s_paperMouthOpenAmount;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetPaperMouthBoneName(ulong id, int index, byte* boneName)
    {
        if (id == 0 || index != 0 || boneName == null)
        {
            return Native.Error;
        }

        s_paperMouthBoneName = Utf8ToString(boneName);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetPaperMouthBoneName(
        ulong id, int index, byte* outBoneName, int nameCapacity)
    {
        if (id == 0 || index != 0 || outBoneName == null || nameCapacity <= 0)
        {
            return Native.Error;
        }

        WriteUtf8(s_paperMouthBoneName, outBoneName, nameCapacity);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetAttachBoneName(ulong id, int index, byte* boneName)
    {
        if (id == 0 || index != 1 || boneName == null)
        {
            return Native.Error;
        }

        s_attachBoneName = Utf8ToString(boneName);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetAttachBoneName(
        ulong id, int index, byte* outBoneName, int nameCapacity)
    {
        if (id == 0 || index != 1 || outBoneName == null || nameCapacity <= 0)
        {
            return Native.Error;
        }

        WriteUtf8(s_attachBoneName, outBoneName, nameCapacity);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetAttachChildObjectId(
        ulong id, int index, ulong childObjectId)
    {
        if (id == 0 || index != 1)
        {
            return Native.Error;
        }

        s_attachChildObjectId = childObjectId;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetAttachChildObjectId(
        ulong id, int index, ulong* outChildObjectId)
    {
        if (id == 0 || index != 1 || outChildObjectId == null)
        {
            return Native.Error;
        }

        *outChildObjectId = s_attachChildObjectId;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetLookAtTarget(
        ulong id, int index, float x, float y, float z)
    {
        if (id == 0 || index != 2)
        {
            return Native.Error;
        }

        s_lookAtTargetX = x;
        s_lookAtTargetY = y;
        s_lookAtTargetZ = z;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetLookAtTarget(
        ulong id, int index, float* outX, float* outY, float* outZ)
    {
        if (id == 0 || index != 2 || outX == null || outY == null || outZ == null)
        {
            return Native.Error;
        }

        *outX = s_lookAtTargetX;
        *outY = s_lookAtTargetY;
        *outZ = s_lookAtTargetZ;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetLookAtBoneName(ulong id, int index, byte* boneName)
    {
        if (id == 0 || index != 2 || boneName == null)
        {
            return Native.Error;
        }

        s_lookAtBoneName = Utf8ToString(boneName);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetLookAtBoneName(
        ulong id, int index, byte* outBoneName, int nameCapacity)
    {
        if (id == 0 || index != 2 || outBoneName == null || nameCapacity <= 0)
        {
            return Native.Error;
        }

        WriteUtf8(s_lookAtBoneName, outBoneName, nameCapacity);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetSpringBoneRootBoneName(ulong id, int index, byte* boneName)
    {
        if (id == 0 || index < 3 || boneName == null)
        {
            return Native.Error;
        }

        s_springRootBoneName = Utf8ToString(boneName);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetSpringBoneRootBoneName(
        ulong id, int index, byte* outBoneName, int nameCapacity)
    {
        if (id == 0 || index < 3 || outBoneName == null || nameCapacity <= 0)
        {
            return Native.Error;
        }

        WriteUtf8(s_springRootBoneName, outBoneName, nameCapacity);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetSpringBoneEndBoneName(ulong id, int index, byte* boneName)
    {
        if (id == 0 || index < 3 || boneName == null)
        {
            return Native.Error;
        }

        s_springEndBoneName = Utf8ToString(boneName);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetSpringBoneEndBoneName(
        ulong id, int index, byte* outBoneName, int nameCapacity)
    {
        if (id == 0 || index < 3 || outBoneName == null || nameCapacity <= 0)
        {
            return Native.Error;
        }

        WriteUtf8(s_springEndBoneName, outBoneName, nameCapacity);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetSpringBoneStiffness(ulong id, int index, float stiffness)
    {
        if (id == 0 || index < 3)
        {
            return Native.Error;
        }

        s_springStiffness = stiffness;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetSpringBoneStiffness(ulong id, int index, float* outStiffness)
    {
        if (id == 0 || index < 3 || outStiffness == null)
        {
            return Native.Error;
        }

        *outStiffness = s_springStiffness;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetSpringBoneDrag(ulong id, int index, float drag)
    {
        if (id == 0 || index < 3)
        {
            return Native.Error;
        }

        s_springDrag = drag;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetSpringBoneDrag(ulong id, int index, float* outDrag)
    {
        if (id == 0 || index < 3 || outDrag == null)
        {
            return Native.Error;
        }

        *outDrag = s_springDrag;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetSpringBoneGravity(
        ulong id, int index, float x, float y, float z)
    {
        if (id == 0 || index < 3)
        {
            return Native.Error;
        }

        s_springGravityX = x;
        s_springGravityY = y;
        s_springGravityZ = z;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetSpringBoneGravity(
        ulong id, int index, float* outX, float* outY, float* outZ)
    {
        if (id == 0 || index < 3 || outX == null || outY == null || outZ == null)
        {
            return Native.Error;
        }

        *outX = s_springGravityX;
        *outY = s_springGravityY;
        *outZ = s_springGravityZ;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierSetSpringBoneEndLength(ulong id, int index, float length)
    {
        if (id == 0 || index < 3)
        {
            return Native.Error;
        }

        s_springEndLength = length;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierGetSpringBoneEndLength(ulong id, int index, float* outLength)
    {
        if (id == 0 || index < 3 || outLength == null)
        {
            return Native.Error;
        }

        *outLength = s_springEndLength;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectSetWorldPosition(ulong id, float x, float y, float z) =>
        id == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCameraSetView(
        ulong id, float fov, float nearClip, float farClip, int dof, float dofNear,
        float dofTransition, float dofAmount) =>
        id == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSceneCreateObject(
        byte* name, float x, float y, float z, float qx, float qy, float qz, float qw,
        float sx, float sy, float sz, ulong* outId)
    {
        if (outId != null)
        {
            *outId = 1;
        }

        return name == null ? Native.Error : Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubLabel3DShow(ulong id, byte* text, float height, float duration) =>
        id == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubMoveDisplacement(ulong id, float x, float y, float z) =>
        id == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGameShellGetState(int* screen, int* ending, float* blend)
    {
        if (screen == null || ending == null || blend == null)
        {
            return Native.Error;
        }

        *screen = 1;
        *ending = 0;
        *blend = 0f;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGameShellCommand(int op, float dt) => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetTimeSeek(ulong id, float seconds)
    {
        if (id == 0)
        {
            return Native.Error;
        }

        s_timeSeek = seconds;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetTimeSeek(ulong id, float* outSeconds)
    {
        if (id == 0 || outSeconds == null)
        {
            return Native.Error;
        }

        *outSeconds = s_timeSeek;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetTimeSeekExplicit(ulong id, int enabled)
    {
        if (id == 0)
        {
            return Native.Error;
        }

        s_timeSeekExplicit = enabled;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetTimeSeekExplicit(ulong id, int* outEnabled)
    {
        if (id == 0 || outEnabled == null)
        {
            return Native.Error;
        }

        *outEnabled = s_timeSeekExplicit;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetBlend2Clips(ulong id, byte* node, byte* clipA, byte* clipB)
    {
        if (id == 0 || node == null || clipA == null || clipB == null)
        {
            return Native.Error;
        }

        s_blend2Node = Utf8ToString(node);
        s_blend2ClipA = Utf8ToString(clipA);
        s_blend2ClipB = Utf8ToString(clipB);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetBlend2Amount(ulong id, byte* node, float amount)
    {
        if (id == 0 || node == null)
        {
            return Native.Error;
        }

        s_blend2Node = Utf8ToString(node);
        s_blend2Amount = amount;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetBlend2Amount(ulong id, byte* node, float* outAmount)
    {
        if (id == 0 || node == null || outAmount == null)
        {
            return Native.Error;
        }

        *outAmount = s_blend2Amount;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetBlend2Filter(ulong id, byte* node, int enabled)
    {
        if (id == 0 || node == null)
        {
            return Native.Error;
        }

        s_blend2FilterEnabled = enabled;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeAddBlend2FilterBone(ulong id, byte* node, byte* bone)
    {
        if (id == 0 || node == null || bone == null)
        {
            return Native.Error;
        }

        s_blend2FilterBone = Utf8ToString(bone);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeClearBlend2Filter(ulong id, byte* node) =>
        id == 0 || node == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeAddBlendSpacePoint(
        ulong id, byte* node, byte* clip, float scalar) =>
        id == 0 || node == null || clip == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeAddBlendSpace2DPoint(
        ulong id, byte* node, byte* clip, float x, float y) =>
        id == 0 || node == null || clip == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetStateClip(ulong id, byte* state, byte* clip)
    {
        if (id == 0 || state == null || clip == null)
        {
            return Native.Error;
        }

        s_lastStateName = Utf8ToString(state);
        s_lastStateClip = Utf8ToString(clip);
        s_currentTreeState = s_lastStateName;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetStateBlendSpace(ulong id, byte* state, byte* node)
    {
        if (id == 0 || state == null || node == null)
        {
            return Native.Error;
        }

        s_lastStateName = Utf8ToString(state);
        s_currentTreeState = s_lastStateName;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetStateBlendSpace2D(ulong id, byte* state, byte* node)
    {
        if (id == 0 || state == null || node == null)
        {
            return Native.Error;
        }

        s_lastStateName = Utf8ToString(state);
        s_currentTreeState = s_lastStateName;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeSetStateBlend2(ulong id, byte* state, byte* node)
    {
        if (id == 0 || state == null || node == null)
        {
            return Native.Error;
        }

        s_lastStateName = Utf8ToString(state);
        s_currentTreeState = s_lastStateName;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationTreeGetCurrentState(ulong id, byte* outName, int capacity)
    {
        if (id == 0 || outName == null || capacity <= 0)
        {
            return Native.Error;
        }

        WriteUtf8(s_currentTreeState, outName, capacity);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubWalkSubmit(WalkDriveValues* drive) =>
        drive == null ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubLine3DSet(
        ulong id, int slot, int visible, float width, float r, float g, float b, float a,
        int pointCount, float* xyz)
    {
        if (id == 0 || slot < 0)
        {
            return Native.Error;
        }

        ++s_line3dSetCalls;
        _ = visible;
        _ = width;
        _ = r;
        _ = g;
        _ = b;
        _ = a;
        _ = pointCount;
        _ = xyz;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubLine3DPathLength(ulong id, int slot, float* outLength)
    {
        if (id == 0 || slot < 0 || outLength == null)
        {
            return Native.Error;
        }

        *outLength = 0f;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubFlowSetHook(delegate* unmanaged[Cdecl]<float, void> hook)
    {
        _ = hook;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellActive(int* outActive)
    {
        if (outActive != null)
        {
            *outActive = 0;
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellGetScreen(int* outScreen)
    {
        if (outScreen != null)
        {
            *outScreen = s_shellScreen;
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellSetScreen(int screen)
    {
        _ = screen;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellSetFade(float alpha)
    {
        _ = alpha;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellSetBody(byte* text)
    {
        _ = text;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellSetHold(int hold)
    {
        _ = hold;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellSetEnding(int active)
    {
        _ = active;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellSetSubtitle(byte* text, float seconds)
    {
        _ = text;
        _ = seconds;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellTakeCommand(int* outCommand)
    {
        if (outCommand != null)
        {
            *outCommand = 0;
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellSetQuitLabel(byte* text)
    {
        _ = text;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellPrefsLine(byte* text, int capacity)
    {
        if (text != null && capacity > 0)
        {
            text[0] = 0;
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellSaveDirectory(byte* text, int capacity)
    {
        if (text != null && capacity > 0)
        {
            text[0] = 0;
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellQuit() => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellSetFlag(int kind, int value)
    {
        _ = kind;
        _ = value;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellQuery(int kind, int* number, float* scalar)
    {
        _ = kind;
        if (number != null)
        {
            *number = 0;
        }

        if (scalar != null)
        {
            *scalar = 0f;
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubPlaySetPaused(int paused)
    {
        _ = paused;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubIsKeyDown(int sdlScancode, int* outDown, int* outVirtualActive)
    {
        if (outDown != null) *outDown = 0;
        if (outVirtualActive != null) *outVirtualActive = 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubMouseDelta(float* x, float* y)
    {
        if (x != null)
        {
            *x = s_mouseDx;
        }

        if (y != null)
        {
            *y = s_mouseDy;
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAudioPlay(
        byte* key, int bus, float x, float y, float z, int spatial, int loop)
    {
        _ = key;
        _ = bus;
        _ = x;
        _ = y;
        _ = z;
        _ = spatial;
        _ = loop;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSkeletonModifierAdd(ulong id, byte* typeName, int* outIndex)
    {
        if (id == 0 || typeName == null || outIndex == null)
        {
            return Native.Error;
        }

        s_lastAddedModifierType = Utf8ToString(typeName);
        *outIndex = s_addedModifierIndex;
        s_addedModifierIndex++;
        s_modifierCount = s_addedModifierIndex;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationGetMethodKeyCount(ulong id, byte* clipName, int* outCount)
    {
        if (id == 0 || clipName == null || outCount == null)
        {
            return Native.Error;
        }

        *outCount = 1;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAnimationGetMethodKey(
        ulong id, byte* clipName, int index, byte* outName, int nameCapacity, float* outTime)
    {
        if (id == 0 || clipName == null || outName == null || outTime == null ||
            nameCapacity <= 0 || index != 0)
        {
            return Native.Error;
        }

        WriteUtf8(s_methodKeyName, outName, nameCapacity);
        *outTime = s_methodKeyTime;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static ulong StubSyncGroupCreate()
    {
        ++s_syncGroupId;
        return s_syncGroupId;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSyncGroupDestroy(ulong id) => id == 0 ? Native.Error : Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSyncGroupJoin(ulong groupId, ulong playerObjectId)
    {
        if (groupId == 0 || playerObjectId == 0)
        {
            return Native.Error;
        }

        s_lastJoinGroupId = groupId;
        s_lastJoinPlayerId = playerObjectId;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSyncGroupLeave(ulong groupId, ulong playerObjectId)
    {
        if (groupId == 0 || playerObjectId == 0)
        {
            return Native.Error;
        }

        s_lastLeaveGroupId = groupId;
        s_lastLeavePlayerId = playerObjectId;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSyncGroupFire(
        ulong groupId, BlunderSyncGroupFireInstruction* instructions, int instructionCount)
    {
        if (groupId == 0 || instructionCount < 0 ||
            (instructionCount > 0 && instructions == null))
        {
            return Native.Error;
        }

        s_lastFireCount = instructionCount;
        if (s_treeActive != 0 && instructionCount > 0 && instructions != null)
        {
            s_lastOneShotClip = Utf8ToString(instructions[0].clip_name);
        }
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSyncGroupFireSameName(ulong groupId, byte* clipName)
    {
        if (groupId == 0 || clipName == null)
        {
            return Native.Error;
        }

        s_lastFireSameNameClip = Utf8ToString(clipName);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSyncGroupFireSameNameSeek(ulong groupId, byte* clipName, float seekSeconds)
    {
        if (groupId == 0 || clipName == null)
        {
            return Native.Error;
        }

        s_lastFireSameNameClip = Utf8ToString(clipName);
        s_lastFireSameNameSeek = seekSeconds;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCineEnter(int suppressGameplayInput)
    {
        s_lastSuppressFlag = suppressGameplayInput;
        s_inCine = 1;
        s_inputSuppressed = suppressGameplayInput;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCineEnd()
    {
        if (s_inCine == 0)
        {
            return Native.Error;
        }

        s_inCine = 0;
        s_inputSuppressed = 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCineIsInCine(int* outValue)
    {
        if (outValue == null)
        {
            return Native.Error;
        }

        *outValue = s_inCine;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCineIsGameplayInputSuppressed(int* outValue)
    {
        if (outValue == null)
        {
            return Native.Error;
        }

        *outValue = s_inputSuppressed;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubLog(int severity, byte* text, byte* stack)
    {
        s_lastLogSeverity = severity;
        s_lastLogText = Utf8ToString(text);
        s_lastLogStack = Utf8ToString(stack);
        return Native.Ok;
    }

    static void FillStubHit(BlunderPhysicsHit* outHit)
    {
        if (outHit == null)
        {
            return;
        }

        *outHit = default;
        outHit->object_id = 7;
        outHit->distance = 4f;
        outHit->point_z = 1f;
        outHit->normal_z = 1f;
        outHit->hit = 1;
        byte[] bytes = System.Text.Encoding.UTF8.GetBytes("TerrainIce");
        int copyLen = bytes.Length < 255 ? bytes.Length : 255;
        for (int i = 0; i < copyLen; ++i)
        {
            outHit->groups[i] = bytes[i];
        }

        outHit->groups[copyLen] = 0;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubPhysicsRaycast(BlunderPhysicsRay* ray, BlunderPhysicsHit* outHit)
    {
        if (ray == null || outHit == null)
        {
            return Native.Error;
        }

        s_lastRayOx = ray->ox;
        FillStubHit(outHit);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubPhysicsShapecast(BlunderPhysicsSweep* sweep, BlunderPhysicsHit* outHit)
    {
        if (sweep == null || outHit == null)
        {
            return Native.Error;
        }

        FillStubHit(outHit);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectAddGroup(ulong id, byte* name)
    {
        if (id == 0 || name == null)
        {
            return Native.Error;
        }

        string group = Utf8ToString(name);
        if (!s_groups.Contains(group))
        {
            s_groups.Add(group);
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectRemoveGroup(ulong id, byte* name)
    {
        if (id == 0 || name == null)
        {
            return Native.Error;
        }

        s_groups.Remove(Utf8ToString(name));
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectIsInGroup(ulong id, byte* name, int* outValue)
    {
        if (id == 0 || name == null || outValue == null)
        {
            return Native.Error;
        }

        *outValue = s_groups.Contains(Utf8ToString(name)) ? 1 : 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectGroupCount(ulong id) => id == 0 ? 0 : s_groups.Count;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectGroupAt(ulong id, int index, byte* outName, int nameCapacity)
    {
        if (id == 0 || outName == null || nameCapacity <= 0 || index < 0 ||
            index >= s_groups.Count)
        {
            return Native.Error;
        }

        WriteUtf8(s_groups[index], outName, nameCapacity);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubFindObjectsInGroup(byte* name, ulong* outIds, int capacity, int* outCount)
    {
        if (name == null || outCount == null)
        {
            return Native.Error;
        }

        string group = Utf8ToString(name);
        if (s_groupObjects.TryGetValue(group, out ulong[]? ids))
        {
            *outCount = ids.Length;
            if (outIds != null && capacity > 0)
            {
                int copyCount = Math.Min(ids.Length, capacity);
                for (int i = 0; i < copyCount; ++i)
                {
                    outIds[i] = ids[i];
                }
            }

            return Native.Ok;
        }

        int count = s_groups.Contains(group) ? 1 : 0;
        *outCount = count;
        if (outIds == null || capacity <= 0)
        {
            return Native.Ok;
        }

        if (count > 0)
        {
            outIds[0] = 7;
        }

        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectHasCharacterController(ulong id, int* outValue)
    {
        if (id == 0 || outValue == null)
        {
            return Native.Error;
        }

        *outValue = s_hasCct;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCharacterControllerMoveAndSlide(ulong id)
    {
        if (id == 0)
        {
            return Native.Error;
        }

        ++s_moveAndSlideCalls;
        s_cctOnFloor = 1;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCharacterControllerSetVelocity(ulong id, float x, float y, float z)
    {
        if (id == 0)
        {
            return Native.Error;
        }

        s_cctVelX = x;
        s_cctVelY = y;
        s_cctVelZ = z;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCharacterControllerGetVelocity(
        ulong id, float* x, float* y, float* z)
    {
        if (id == 0 || x == null || y == null || z == null)
        {
            return Native.Error;
        }

        *x = s_cctVelX;
        *y = s_cctVelY;
        *z = s_cctVelZ;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCharacterControllerIsOnFloor(ulong id, int* outValue)
    {
        if (id == 0 || outValue == null)
        {
            return Native.Error;
        }

        *outValue = s_cctOnFloor;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCharacterControllerIsOnWall(ulong id, int* outValue)
    {
        if (id == 0 || outValue == null)
        {
            return Native.Error;
        }

        *outValue = s_cctOnWall;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCharacterControllerIsOnCeiling(ulong id, int* outValue)
    {
        if (id == 0 || outValue == null)
        {
            return Native.Error;
        }

        *outValue = s_cctOnCeiling;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubSceneFindObject(byte* name, ulong* outId)
    {
        if (name == null || outId == null)
        {
            return Native.Error;
        }

        *outId = 0;
        string target = Utf8ToString(name);
        if (s_leashEntityId != 0 && target == "Leash")
        {
            *outId = s_leashEntityId;
            return Native.Ok;
        }

        if (target != "Pivot")
        {
            return Native.Error;
        }

        *outId = 11;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectGetName(ulong id, byte* outName, int nameCapacity)
    {
        if (id == 0 || outName == null || nameCapacity <= 0)
        {
            return Native.Error;
        }

        if (id == 11)
        {
            WriteUtf8("Pivot", outName, nameCapacity);
            return Native.Ok;
        }

        if (id == 10)
        {
            WriteUtf8("Root", outName, nameCapacity);
            return Native.Ok;
        }

        return Native.Error;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectGetParent(ulong id, ulong* outParentId)
    {
        if (id == 0 || outParentId == null)
        {
            return Native.Error;
        }

        *outParentId = id == 11 ? 10UL : 0UL;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectChildCount(ulong id) => id == 10 ? 1 : 0;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectChildAt(ulong id, int index, ulong* outChildId)
    {
        if (outChildId == null)
        {
            return Native.Error;
        }

        *outChildId = 0;
        if (id != 10 || index != 0)
        {
            return Native.Error;
        }

        *outChildId = 11;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectGetWorldPosition(ulong id, float* x, float* y, float* z)
    {
        if (id == 0 || x == null || y == null || z == null)
        {
            return Native.Error;
        }

        if (s_objectPositions.TryGetValue(id, out Vec3 pos))
        {
            *x = pos.X;
            *y = pos.Y;
            *z = pos.Z;
            return Native.Ok;
        }

        *x = 10f;
        *y = 2f;
        *z = 4f;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubDebugDrawLine(
        float ax, float ay, float az, float bx, float by, float bz,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        s_lastDebugDraw = string.Format(
            CultureInfo.InvariantCulture,
            "line:{0},{1},{2},{3},{4},{5},{6},{7},{8},{9},{10},{11}",
            ax, ay, az, bx, by, bz, r, g, b, a, durationS, widthPx);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubDebugDrawRay(
        float ox, float oy, float oz, float dx, float dy, float dz,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        s_lastDebugDraw = "ray";
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubDebugDrawArrow(
        float ax, float ay, float az, float bx, float by, float bz,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        s_lastDebugDraw = "arrow";
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubDebugDrawWireBox(
        float cx, float cy, float cz, float sx, float sy, float sz,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        s_lastDebugDraw = "box";
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubDebugDrawWireSphere(
        float cx, float cy, float cz, float radius,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        s_lastDebugDraw = "sphere";
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubDebugDrawWireCapsule(
        float ax, float ay, float az, float bx, float by, float bz, float radius,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        s_lastDebugDraw = "capsule";
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubDebugDrawCross(
        float px, float py, float pz, float size,
        float r, float g, float b, float a, float durationS, float widthPx)
    {
        s_lastDebugDraw = "cross";
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubDebugDrawSetInGame(int enabled)
    {
        s_debugDrawInGame = enabled;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubDebugDrawGetInGame(int* outEnabled)
    {
        if (outEnabled == null)
        {
            return Native.Error;
        }

        *outEnabled = s_debugDrawInGame;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAudioSetBusVolumes(
        float master, float music, float ambience, float sfx, float ui)
    {
        s_audioMaster = master;
        s_audioMusic = music;
        s_audioAmbience = ambience;
        s_audioSfx = sfx;
        s_audioUi = ui;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAudioGetBusVolumes(
        float* outMaster, float* outMusic, float* outAmbience, float* outSfx, float* outUi)
    {
        if (outMaster != null) *outMaster = s_audioMaster;
        if (outMusic != null) *outMusic = s_audioMusic;
        if (outAmbience != null) *outAmbience = s_audioAmbience;
        if (outSfx != null) *outSfx = s_audioSfx;
        if (outUi != null) *outUi = s_audioUi;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubAudioGetDogWalkStats(
        int* outPlaced, int* outLayers, int* outZones, int* outActiveZone, int* outPlaying)
    {
        if (outPlaced != null) *outPlaced = 248;
        if (outLayers != null) *outLayers = 14;
        if (outZones != null) *outZones = 24;
        if (outActiveZone != null) *outActiveZone = 1;
        if (outPlaying != null) *outPlaying = 3;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubParticlesGetStats(
        int* outSnowAlive, int* outFootprintsActive, int* outCollisionBoxes)
    {
        if (outSnowAlive != null) *outSnowAlive = 12;
        if (outFootprintsActive != null) *outFootprintsActive = 4;
        if (outCollisionBoxes != null) *outCollisionBoxes = 1;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubWorldContentGetItemState(int itemId, int* outState)
    {
        if (outState != null) *outState = -1;
        return itemId > 0 ? Native.Ok : Native.Error;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubWorldContentSetItemState(int itemId, int state) =>
        itemId > 0 ? Native.Ok : Native.Error;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubWorldContentGetGateOpened(int* outOpened)
    {
        if (outOpened != null) *outOpened = 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubWorldContentSetGateOpened(int opened) => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubWorldContentShowLabel(byte* entityName, byte* text, float durationSeconds) =>
        entityName != null && text != null ? Native.Ok : Native.Error;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGameShellShowSubtitle(byte* textOrKey, float durationSeconds) =>
        textOrKey != null ? Native.Ok : Native.Error;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubLocalizationTr(byte* key, byte* outBuf, int capacity)
    {
        if (key == null || outBuf == null || capacity <= 0)
        {
            return Native.Error;
        }

        string k = Utf8ToString(key);
        byte[] bytes = System.Text.Encoding.UTF8.GetBytes(k);
        int copy = Math.Min(bytes.Length, capacity - 1);
        for (int i = 0; i < copy; ++i)
        {
            outBuf[i] = bytes[i];
        }

        outBuf[copy] = 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCameraGetView(
        ulong id, float* fov, float* nearClip, float* farClip,
        int* dofEnabled, float* dofNear, float* dofTransition, float* dofAmount)
    {
        if (fov != null) *fov = 45f;
        if (nearClip != null) *nearClip = 0.1f;
        if (farClip != null) *farClip = 100f;
        if (dofEnabled != null) *dofEnabled = 0;
        if (dofNear != null) *dofNear = 5.25f;
        if (dofTransition != null) *dofTransition = 2f;
        if (dofAmount != null) *dofAmount = 0.55f;
        return id != 0 ? Native.Ok : Native.Error;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCameraGetFollow(
        ulong id, float* floats16, int* flags2, byte* mode, int modeCap,
        byte* primary, int primaryCap, byte* secondary, int secondaryCap)
    {
        return Native.Error;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubLeashGetConfig(
        ulong id, float* floats7, int* flags2,
        byte* primary, int primaryCap, byte* handler, int handlerCap,
        byte* pivot, int pivotCap, byte* anchor, int anchorCap)
    {
        if (id == 0 || id != s_leashEntityId || floats7 == null || flags2 == null)
        {
            return Native.Error;
        }

        floats7[0] = LeashSim.MaxLength;
        floats7[1] = LeashSim.LockingThreshold;
        floats7[2] = 0.03f;
        floats7[3] = 0f;
        floats7[4] = 1f;
        floats7[5] = 0.2f;
        floats7[6] = 0.1f;
        flags2[0] = 1;
        flags2[1] = 0;
        if (primary != null && primaryCap > 0) WriteUtf8(s_leashPrimaryGroup, primary, primaryCap);
        if (handler != null && handlerCap > 0) WriteUtf8(s_leashHandlerGroup, handler, handlerCap);
        if (pivot != null && pivotCap > 0) WriteUtf8(s_leashPivotGroup, pivot, pivotCap);
        if (anchor != null && anchorCap > 0) anchor[0] = 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGameplayInputGetFrameId(ulong* outFrameId)
    {
        if (outFrameId != null) *outFrameId = 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGameplayInputGetSettings(
        float* floats4, byte* cursorMode, int modeCap)
    {
        if (floats4 != null)
        {
            floats4[0] = 0.3f;
            floats4[1] = 0.75f;
            floats4[2] = 1.0f;
            floats4[3] = 5.0f;
        }
        if (cursorMode != null && modeCap > 0) cursorMode[0] = 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubObjectGetBoneWorldTransform(
        ulong id, byte* boneName, float* pos3, float* rot4)
    {
        return Native.Error;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCameraCycleDebugOverride(
        byte* name, int nameCap, float* fovDegrees)
    {
        return Native.Error;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubCameraGetDebugOverride(
        int* active, byte* name, int nameCap, float* fovDegrees)
    {
        if (active != null) *active = 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellPlayVideo(byte* path, int loop) => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellStopVideo() => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellSetWorldPrompt(
        int slot, int visible, byte* tex, float wx, float wy, float wz, float sizePx)
        => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGpuParticleConfigure(
        ulong id, int amount, float lifetime, float baseSize,
        float minSpeed, float maxSpeed, float gravityZ) => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGpuParticleSetEmitting(ulong id, int emitting, float amountRatio)
        => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubGpuParticleSetCollisionBox(
        ulong id, float hx, float hy, float hz, float ox, float oy, float oz)
        => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubMultiMeshConfigure(
        ulong id, int capacity, float lifeDuration, float yOffset) => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubMultiMeshStamp(
        ulong id, float x, float y, float z, float size, float minSpacing) => Native.Ok;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellPeekRequests(uint* outMask)
    {
        if (outMask == null) return Native.Error;
        *outMask = s_shellRequests;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellAckRequest(uint mask, int succeeded)
    {
        s_shellRequests &= ~mask;
        s_lastShellAckMask = mask;
        s_lastShellAckOk = succeeded;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubShellRequestAction(uint mask)
    {
        s_shellRequests |= mask;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudIsDynamic(int* outDynamic)
    {
        if (outDynamic == null) return Native.Error;
        *outDynamic = 1;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudSetBool(byte* name, int value)
    {
        s_hudBool = value;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudGetBool(byte* name, int* outValue)
    {
        if (outValue == null) return Native.Error;
        *outValue = s_hudBool;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudSetInt(byte* name, int value)
    {
        s_hudInt = value;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudGetInt(byte* name, int* outValue)
    {
        if (outValue == null) return Native.Error;
        *outValue = s_hudInt;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudSetFloat(byte* name, float value)
    {
        s_hudFloat = value;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudGetFloat(byte* name, float* outValue)
    {
        if (outValue == null) return Native.Error;
        *outValue = s_hudFloat;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudSetString(byte* name, byte* value)
    {
        s_hudString = value == null ? "" : (Marshal.PtrToStringUTF8((nint)value) ?? "");
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudGetString(byte* name, byte* outBuf, int capacity)
    {
        if (outBuf == null || capacity < 1) return Native.Error;
        byte[] bytes = System.Text.Encoding.UTF8.GetBytes(s_hudString);
        int copy = Math.Min(bytes.Length, capacity - 1);
        for (int i = 0; i < copy; ++i) outBuf[i] = bytes[i];
        outBuf[copy] = 0;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudSetImage(byte* name, byte* contentRelPath)
    {
        s_hudImage = contentRelPath == null ? "" : (Marshal.PtrToStringUTF8((nint)contentRelPath) ?? "");
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int StubHudPollCallback(byte* outName, int nameCap, byte* outArg, int argCap, int* outHasEvent)
    {
        if (outHasEvent == null) return Native.Error;
        if (!s_hudHasCallback)
        {
            *outHasEvent = 0;
            return Native.Ok;
        }

        s_hudHasCallback = false;
        *outHasEvent = 1;
        WriteUtf8(outName, nameCap, "start-clicked");
        WriteUtf8(outArg, argCap, "ok");
        return Native.Ok;
    }

    static void WriteUtf8(byte* dst, int cap, string text)
    {
        if (dst == null || cap < 1) return;
        byte[] bytes = System.Text.Encoding.UTF8.GetBytes(text);
        int copy = Math.Min(bytes.Length, cap - 1);
        for (int i = 0; i < copy; ++i) dst[i] = bytes[i];
        dst[copy] = 0;
    }

    static void RunTypedMessageTests(in BlunderNativeAbi abi)
    {
        // 1. Lazy registration: constructing before Native.Register must not throw.
        Native.ClearRegistrationForTests();
        var lazyMsg = new TypedMessage("LazyPing");
        Native.Register(in abi);

        s_msgRegCalls = 0;
        s_nextMsgId = 500;
        s_sentMessages.Clear();

        MessageId firstId = lazyMsg.Id;
        Expect(firstId.IsValid && firstId.Value == 500, "TypedMessage lazy register returns stub id");
        Expect(s_msgRegCalls == 1, "TypedMessage registers once on first Id access");
        Expect(lazyMsg.Id == firstId && s_msgRegCalls == 1, "TypedMessage caches Id across calls");

        lazyMsg.Send(11);
        Expect(s_msgRegCalls == 1 && s_sentMessages.Count == 1 && s_sentMessages[0].Target == 11,
            "TypedMessage.Send uses cached Id without re-registering");

        // 2. Cache invalidation triggers re-registration.
        Message.InvalidateCache();
        MessageId afterInvalidate = lazyMsg.Id;
        Expect(afterInvalidate.Value == 501 && s_msgRegCalls == 2,
            "Message.InvalidateCache invalidates TypedMessage cache");

        GameplayAutoloads.ResetForReload();
        MessageId afterReload = lazyMsg.Id;
        Expect(afterReload.Value == 502 && s_msgRegCalls == 3,
            "GameplayAutoloads.ResetForReload invalidates TypedMessage cache");

        Native.Register(in abi);
        MessageId afterReRegister = lazyMsg.Id;
        Expect(afterReRegister.Value == 503 && s_msgRegCalls == 4,
            "Native.Register invalidates TypedMessage cache");

        // 3. Unsupported payload type fails fast in constructor.
        bool badThrew = false;
        try
        {
            _ = new TypedMessage<string>("Bad");
        }
        catch (NotSupportedException)
        {
            badThrew = true;
        }
        Expect(badThrew, "TypedMessage<string> throws NotSupportedException");

        // 4. All arities and payload types round-trip through native MessageArg encoding.
        var m0 = new TypedMessage("M0");
        var m1 = new TypedMessage<bool>("M1");
        var m2 = new TypedMessage<int, float>("M2");
        var m3 = new TypedMessage<long, ulong, ObjectHandle?>("M3");
        var m4 = new TypedMessage<int, bool, float, MessageArg>("M4");

        ObjectHandle.ClearRegistry();
        ObjectHandle targetA = ObjectHandle.GetOrCreate(101);
        ObjectHandle targetB = ObjectHandle.GetOrCreate(202);

        s_sentMessages.Clear();
        m0.Send(targetA);
        Expect(m0.TryMatch(m0.Id, s_sentMessages[^1].Args), "M0 TryMatch");

        m1.Send(101, true);
        Expect(m1.TryMatch(m1.Id, s_sentMessages[^1].Args, out bool b1) && b1, "M1 TryMatch bool");

        m2.Send(101, 42, 3.5f);
        Expect(
            m2.TryMatch(m2.Id, s_sentMessages[^1].Args, out int i2, out float f2) &&
            i2 == 42 && Math.Abs(f2 - 3.5f) < 0.001f,
            "M2 TryMatch int+float");

        m3.Send(101, 9_000_000_000L, 999UL, targetB);
        Expect(
            m3.TryMatch(m3.Id, s_sentMessages[^1].Args, out long l3, out ulong u3, out ObjectHandle? h3) &&
            l3 == 9_000_000_000L && u3 == 999UL && h3 != null && h3.Id == 202,
            "M3 TryMatch long+ulong+ObjectHandle");

        m3.Send(101, -5L, 0UL, null);
        Expect(
            m3.TryMatch(m3.Id, s_sentMessages[^1].Args, out long l3n, out ulong u3n, out ObjectHandle? h3n) &&
            l3n == -5L && u3n == 0UL && h3n == null,
            "M3 TryMatch null ObjectHandle encodes as Nil");

        MessageArg rawArg = MessageArg.FromInt(77);
        m4.Send(101, 7, false, -1.25f, rawArg);
        Expect(
            m4.TryMatch(m4.Id, s_sentMessages[^1].Args, out int i4, out bool b4, out float f4, out MessageArg r4) &&
            i4 == 7 && !b4 && Math.Abs(f4 + 1.25f) < 0.001f &&
            r4.Kind == MessageArgKind.Int && r4.IntValue == 77,
            "M4 TryMatch 4 args incl MessageArg passthrough");

        // 5. Negative matching cases.
        Expect(!m0.Matches(default), "Matches rejects default(MessageId)");
        Expect(!m0.Matches(m1.Id), "Matches rejects different MessageId");
        Expect(!m2.TryMatch(m2.Id, new[] { MessageArg.FromInt(1) }, out _, out _),
            "TryMatch rejects wrong arg count");
        Expect(!m2.TryMatch(m2.Id, new[] { MessageArg.FromFloat(1f), MessageArg.FromFloat(2f) }, out _, out _),
            "TryMatch rejects wrong MessageArgKind");
        Expect(!m2.TryMatch(m2.Id, new[] { MessageArg.FromInt(long.MaxValue), MessageArg.FromFloat(2f) }, out _, out _),
            "TryMatch rejects int decode overflow");

        // 6. SendToGroup, SendToMany, Broadcast.
        s_groupObjects["Dogs"] = [101UL, 202UL];
        s_sentMessages.Clear();
        int groupCount = m2.SendToGroup("Dogs", 1, 2f);
        Expect(groupCount == 2 && s_sentMessages.Count == 2, "SendToGroup delivers to group");

        s_sentMessages.Clear();
        int manyIdCount = m0.SendToMany([10UL, 20UL, 30UL]);
        Expect(manyIdCount == 3 && s_sentMessages.Count == 3, "SendToMany(ulong) delivers");

        s_sentMessages.Clear();
        int manyHandleCount = m0.SendToMany([targetA, targetB]);
        Expect(manyHandleCount == 2 && s_sentMessages.Count == 2, "SendToMany(ObjectHandle) delivers");

        s_sentMessages.Clear();
        int broadcastCount = m1.Broadcast(false);
        Expect(broadcastCount == 2 && s_sentMessages.Count == 2, "Broadcast delivers to registered handles");

        // 7. Existing Message.Register + Message.Send compatibility.
        MessageId rawId = Message.Register("RawCompat");
        s_sentMessages.Clear();
        Message.Send(101, rawId, MessageArg.FromInt(12));
        Expect(s_sentMessages.Count == 1 && s_sentMessages[0].Id == rawId.Value &&
               s_sentMessages[0].Args.Length == 1 && s_sentMessages[0].Args[0].IntValue == 12,
            "Legacy Message.Register + Message.Send unchanged");

        s_groupObjects.Remove("Dogs");
        ObjectHandle.ClearRegistry();
    }

    static Vec3 s_testScale = new(1f, 2f, 3f);
    static Vec3 s_lastMoveDisp;
    static int s_lastLine3DCount;
    static int s_lastLine3DVisible;
    static float s_lastLine3DWidth;
    static float s_lastLine3DR;
    static float s_lastLine3DG;
    static float s_lastLine3DB;
    static float s_lastLine3DA;
    static Vec3 s_lastLine3DPt1;
    static int s_line3DCallsLocal;
    static CameraView s_testCamView = new(45f, 0.1f, 100f, false, 5.25f, 2f, 0.55f);
    static int s_testDebugCamActive;
    static string s_testDebugCamName = "DebugCamA";
    static float s_testDebugCamFov = 62f;
    static string s_lastLabel3DText = "";
    static ulong s_lastLabel3DId;
    static string s_lastWorldLabelEntity = "";
    static string s_lastWorldLabelText = "";
    static string s_lastSubtitleText = "";
    static float s_lastSubtitleDuration;
    static ulong s_testFrameId = 42;
    static bool s_testReturnError;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestGetVec3Scale(
        ulong id, byte* className, byte* propertyName, float* x, float* y, float* z)
    {
        if (s_testReturnError || id == 0 || x == null || y == null || z == null)
            return Native.Error;
        *x = s_testScale.X;
        *y = s_testScale.Y;
        *z = s_testScale.Z;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestSetVec3Scale(
        ulong id, byte* className, byte* propertyName, float x, float y, float z)
    {
        if (s_testReturnError || id == 0) return Native.Error;
        s_testScale = new Vec3(x, y, z);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestIsValidId(ulong id) => id == 555 ? 1 : 0;

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestGetTetherConfig(
        ulong id, float* floats7, int* flags2,
        byte* primary, int primaryCap, byte* handler, int handlerCap,
        byte* pivot, int pivotCap, byte* anchor, int anchorCap)
    {
        if (s_testReturnError || id == 0 || floats7 == null || flags2 == null)
            return Native.Error;
        floats7[0] = 6.5f;
        floats7[1] = 0.8f;
        floats7[2] = 0.04f;
        floats7[3] = 0.35f;
        floats7[4] = 0.1f;
        floats7[5] = 0.5f;
        floats7[6] = 0.9f;
        flags2[0] = 1;
        flags2[1] = 1;
        WriteUtf8(primary, primaryCap, "Dog");
        WriteUtf8(handler, handlerCap, "Walker");
        WriteUtf8(pivot, pivotCap, "Post");
        WriteUtf8(anchor, anchorCap, "AnchorA");
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestMoveDisplacement(ulong id, float x, float y, float z)
    {
        if (s_testReturnError || id == 0) return Native.Error;
        s_lastMoveDisp = new Vec3(x, y, z);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestLine3DSet(
        ulong id, int slot, int visible, float width, float r, float g, float b, float a,
        int pointCount, float* xyz)
    {
        if (id == 0 || slot < 0) return Native.Error;
        s_line3DCallsLocal++;
        s_lastLine3DVisible = visible;
        s_lastLine3DWidth = width;
        s_lastLine3DR = r;
        s_lastLine3DG = g;
        s_lastLine3DB = b;
        s_lastLine3DA = a;
        s_lastLine3DCount = pointCount;
        if (pointCount >= 2 && xyz != null)
        {
            s_lastLine3DPt1 = new Vec3(xyz[3], xyz[4], xyz[5]);
        }
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestCameraGetView(
        ulong id, float* fov, float* nearClip, float* farClip,
        int* dofEnabled, float* dofNear, float* dofTransition, float* dofAmount)
    {
        if (s_testReturnError || id == 0) return Native.Error;
        *fov = s_testCamView.FovDegrees;
        *nearClip = s_testCamView.NearClip;
        *farClip = s_testCamView.FarClip;
        *dofEnabled = s_testCamView.DofEnabled ? 1 : 0;
        *dofNear = s_testCamView.DofNearDistance;
        *dofTransition = s_testCamView.DofTransition;
        *dofAmount = s_testCamView.DofAmount;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestCameraSetView(
        ulong id, float fov, float nearClip, float farClip,
        int dofEnabled, float dofNear, float dofTransition, float dofAmount)
    {
        if (s_testReturnError || id == 0) return Native.Error;
        s_testCamView = new CameraView(
            fov, nearClip, farClip, dofEnabled != 0, dofNear, dofTransition, dofAmount);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestCameraGetFollow(
        ulong id, float* floats16, int* flags2,
        byte* mode, int modeCap, byte* primary, int primaryCap, byte* secondary, int secondaryCap)
    {
        if (s_testReturnError || id == 0 || floats16 == null || flags2 == null)
            return Native.Error;
        for (int i = 0; i < 16; ++i) floats16[i] = i + 1f;
        flags2[0] = 1;
        flags2[1] = 1;
        WriteUtf8(mode, modeCap, "action");
        WriteUtf8(primary, primaryCap, "Hero");
        WriteUtf8(secondary, secondaryCap, "Partner");
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestCameraGetDebugOverride(
        int* active, byte* name, int nameCap, float* fovDegrees)
    {
        if (s_testReturnError || active == null) return Native.Error;
        *active = s_testDebugCamActive;
        if (name != null && nameCap > 0) WriteUtf8(name, nameCap, s_testDebugCamName);
        if (fovDegrees != null) *fovDegrees = s_testDebugCamFov;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestCameraCycleDebugOverride(byte* name, int nameCap, float* fovDegrees)
    {
        if (s_testReturnError) return Native.Error;
        s_testDebugCamActive = 1;
        s_testDebugCamName = "DebugCamB";
        s_testDebugCamFov = 70f;
        if (name != null && nameCap > 0) WriteUtf8(name, nameCap, s_testDebugCamName);
        if (fovDegrees != null) *fovDegrees = s_testDebugCamFov;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestLabel3DShow(ulong id, byte* text, float height, float duration)
    {
        if (s_testReturnError || id == 0) return Native.Error;
        s_lastLabel3DId = id;
        s_lastLabel3DText = Utf8ToString(text);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestWorldContentShowLabel(byte* entityName, byte* text, float duration)
    {
        if (s_testReturnError || entityName == null) return Native.Error;
        s_lastWorldLabelEntity = Utf8ToString(entityName);
        s_lastWorldLabelText = Utf8ToString(text);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestGameShellShowSubtitle(byte* textOrKey, float duration)
    {
        if (s_testReturnError || textOrKey == null) return Native.Error;
        s_lastSubtitleText = Utf8ToString(textOrKey);
        s_lastSubtitleDuration = duration;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestGetFrameId(ulong* outFrameId)
    {
        if (s_testReturnError || outFrameId == null) return Native.Error;
        *outFrameId = s_testFrameId;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static int TestGetInputSettings(float* floats4, byte* cursorMode, int modeCap)
    {
        if (s_testReturnError || floats4 == null) return Native.Error;
        floats4[0] = 0.15f;
        floats4[1] = 0.85f;
        floats4[2] = 1.75f;
        floats4[3] = 6.25f;
        WriteUtf8(cursorMode, modeCap, "confined");
        return Native.Ok;
    }

    static void RunGenericPublicApiTests(in BlunderNativeAbi originalAbi)
    {
        BlunderNativeAbi local = originalAbi;
        local.object_get_vec3_property = &TestGetVec3Scale;
        local.object_set_vec3_property = &TestSetVec3Scale;
        local.object_is_valid = &TestIsValidId;
        local.leash_get_config = &TestGetTetherConfig;
        local.character_controller_move_displacement = &TestMoveDisplacement;
        local.line3d_set = &TestLine3DSet;
        local.camera_get_view = &TestCameraGetView;
        local.camera_set_view = &TestCameraSetView;
        local.camera_get_follow = &TestCameraGetFollow;
        local.camera_get_debug_override = &TestCameraGetDebugOverride;
        local.camera_cycle_debug_override = &TestCameraCycleDebugOverride;
        local.label3d_show = &TestLabel3DShow;
        local.world_content_show_label = &TestWorldContentShowLabel;
        local.game_shell_show_subtitle = &TestGameShellShowSubtitle;
        local.gameplay_input_get_frame_id = &TestGetFrameId;
        local.gameplay_input_get_settings = &TestGetInputSettings;
        s_testReturnError = false;
        s_testScale = new Vec3(1f, 2f, 3f);
        s_testDebugCamActive = 0;
        s_testDebugCamName = "DebugCamA";
        s_testDebugCamFov = 62f;
        s_line3DCallsLocal = 0;
        s_testFrameId = 42;
        s_lastMoveDisp = default;
        s_lastLabel3DId = 0;
        s_lastLabel3DText = "";
        s_lastWorldLabelEntity = "";
        s_lastWorldLabelText = "";
        s_lastSubtitleText = "";
        s_lastSubtitleDuration = 0f;

        Native.Register(in local);
        ObjectHandle.ClearRegistry();
        try
        {
            // ObjectHandle.Scale, TryGetScale, TrySetScale
            ObjectHandle h = ObjectHandle.GetOrCreate(555);
            Expect(h.Scale.X == 1f && h.Scale.Y == 2f && h.Scale.Z == 3f,
                "ObjectHandle.Scale getter round-trip");
            h.Scale = new Vec3(5f, 6f, 7f);
            Expect(s_testScale.X == 5f && s_testScale.Y == 6f && s_testScale.Z == 7f,
                "ObjectHandle.Scale setter round-trip");
            Expect(h.TrySetScale(new Vec3(2f, 3f, 4f)), "ObjectHandle.TrySetScale ok");
            Expect(h.TryGetScale(out Vec3 gotScale) &&
                   gotScale.X == 2f && gotScale.Y == 3f && gotScale.Z == 4f,
                "ObjectHandle.TryGetScale ok");

            // ObjectHandle.IsValidId & TryGetValid without polluting registry
            Expect(!ObjectHandle.IsValidId(0) && !ObjectHandle.IsValidId(999),
                "ObjectHandle.IsValidId rejects zero and invalid");
            Expect(!ObjectHandle.TryGetValid(999, out ObjectHandle? missing) && missing == null,
                "ObjectHandle.TryGetValid returns false for invalid id");
            Expect(!ObjectHandle.SnapshotRegisteredIds().Contains(999UL),
                "ObjectHandle.TryGetValid does not insert invalid id");
            Expect(ObjectHandle.TryGetValid(555, out ObjectHandle? valid) && ReferenceEquals(valid, h),
                "ObjectHandle.TryGetValid returns canonical handle");

            // ObjectHandle.TryGetTetherConfig
            Expect(h.TryGetTetherConfig(out TetherConfig tether) &&
                   tether.Enabled && tether.StartSecured &&
                   tether.MaxLength == 6.5f && tether.LockingThreshold == 0.8f &&
                   tether.RibbonWidth == 0.04f && tether.FixedHeight == 0.35f &&
                   tether.Color.X == 0.1f && tether.Color.Y == 0.5f && tether.Color.Z == 0.9f &&
                   tether.PrimaryGroup == "Dog" && tether.HandlerGroup == "Walker" &&
                   tether.PivotGroup == "Post" && tether.AnchorEntity == "AnchorA",
                "ObjectHandle.TryGetTetherConfig populates all 11 fields");

            // CharacterController.MoveDisplacement
            CharacterController? cc = h.CharacterController;
            Expect(cc != null && cc.MoveDisplacement(new Vec3(1.5f, -0.5f, 2.25f)) &&
                   s_lastMoveDisp.X == 1.5f && s_lastMoveDisp.Y == -0.5f && s_lastMoveDisp.Z == 2.25f,
                "CharacterController.MoveDisplacement forwards vector");

            // Line3D.Update single-call span push
            Line3D line = Line3D.Attach(h, slot: 2);
            int callsBefore = s_line3DCallsLocal;
            Vec3[] pts = [new Vec3(0f, 0f, 0f), new Vec3(3f, 4f, 5f)];
            line.Update(true, 0.04f, 0.2f, 0.4f, 0.6f, 0.8f, pts);
            Expect(s_line3DCallsLocal == callsBefore + 1 &&
                   line.Visible && line.Width == 0.04f &&
                   s_lastLine3DVisible == 1 && s_lastLine3DWidth == 0.04f &&
                   s_lastLine3DR == 0.2f && s_lastLine3DG == 0.4f &&
                   s_lastLine3DB == 0.6f && s_lastLine3DA == 0.8f &&
                   s_lastLine3DCount == 2 &&
                   s_lastLine3DPt1.X == 3f && s_lastLine3DPt1.Y == 4f && s_lastLine3DPt1.Z == 5f,
                "Line3D.Update pushes properties and points in one call");

            // CameraView & CameraFollowConfig
            var newView = new CameraView(58f, 0.2f, 250f, true, 7.5f, 1.25f, 0.7f);
            Expect(h.SetCameraView(in newView) && h.TryGetCameraView(out CameraView gotView) &&
                   gotView == newView,
                "ObjectHandle.SetCameraView / TryGetCameraView round-trip");
            Expect(h.TryGetCameraFollowConfig(out CameraFollowConfig follow) &&
                   follow.Enabled && follow.DofEnabled &&
                   follow.HybridBlend == 1f && follow.Smoothing == 2f &&
                   follow.NearArm == 3f && follow.FarArm == 4f &&
                   follow.NearPitch == 5f && follow.FarPitch == 6f &&
                   follow.NearFov == 7f && follow.FarFov == 8f &&
                   follow.LookHeight == 9f && follow.ZoomOutThreshold == 10f &&
                   follow.MaxDistance == 11f && follow.CloseShare == 12f &&
                   follow.FarShare == 13f && follow.PanLimit == 14f &&
                   follow.DofTransition == 15f && follow.DofAmount == 16f &&
                   follow.Mode == "action" &&
                   follow.PrimaryGroup == "Hero" && follow.SecondaryGroup == "Partner",
                "ObjectHandle.TryGetCameraFollowConfig populates all 21 fields");

            // SceneCamera debug override
            Expect(!SceneCamera.IsDebugOverrideActive &&
                   !SceneCamera.TryGetDebugOverride(out _, out _),
                "SceneCamera inactive debug override");
            Expect(SceneCamera.TryCycleDebugOverride(out string cycName, out float cycFov) &&
                   cycName == "DebugCamB" && cycFov == 70f,
                "SceneCamera.TryCycleDebugOverride activates override");
            Expect(SceneCamera.IsDebugOverrideActive &&
                   SceneCamera.TryGetDebugOverride(out string curName, out float curFov) &&
                   curName == "DebugCamB" && curFov == 70f,
                "SceneCamera.TryGetDebugOverride reads active override");

            // Label3D & ObjectHandle.ShowLabel3D
            Expect(h.ShowLabel3D("Hello3D", 1.8f, 3.0f) &&
                   s_lastLabel3DId == 555 && s_lastLabel3DText == "Hello3D",
                "ObjectHandle.ShowLabel3D forwards");
            Expect(Label3D.Show("TargetObj", "Named3D", 2.2f) &&
                   s_lastWorldLabelEntity == "TargetObj" && s_lastWorldLabelText == "Named3D",
                "Label3D.Show(name) forwards");
            Expect(!Label3D.Show("", "Empty"), "Label3D.Show rejects empty entity name");

            // PlayShell.ShowSubtitle
            Expect(PlayShell.ShowSubtitle("sub.test", 4.0f) &&
                   s_lastSubtitleText == "sub.test" && s_lastSubtitleDuration == 4.0f,
                "PlayShell.ShowSubtitle forwards");
            Expect(!PlayShell.ShowSubtitle(""), "PlayShell.ShowSubtitle rejects empty text");

            // Input.TryGetFrameId & TryGetSettings
            Expect(Input.TryGetFrameId(out ulong fid) && fid == 42,
                "Input.TryGetFrameId returns frame id");
            Expect(Input.TryGetSettings(out InputSettings inp) &&
                   inp.InnerDeadzone == 0.15f && inp.OuterDeadzone == 0.85f &&
                   inp.MouseSensitivity == 1.75f && inp.PanSmoothing == 6.25f &&
                   inp.CursorMode == "confined",
                "Input.TryGetSettings populates all 5 fields");

            // Debug.LogRaw (no stack trace)
            s_lastLogText = "";
            s_lastLogStack = "sentinel";
            s_lastLogSeverity = -1;
            Debug.LogRaw("raw-msg", Debug.SeverityWarning);
            Expect(s_lastLogSeverity == Debug.SeverityWarning &&
                   s_lastLogText == "raw-msg" &&
                   s_lastLogStack == "",
                "Debug.LogRaw sends message with null stack");

            // Native error returns false cleanly
            s_testReturnError = true;
            Expect(!h.TryGetScale(out Vec3 errScale) && errScale.X == 1f && errScale.Y == 1f && errScale.Z == 1f,
                "TryGetScale error returns default (1,1,1)");
            Expect(!h.TrySetScale(new Vec3(9f, 9f, 9f)), "TrySetScale error returns false");
            Expect(!h.TryGetTetherConfig(out _), "TryGetTetherConfig error returns false");
            Expect(!cc!.MoveDisplacement(new Vec3(1f, 0f, 0f)), "MoveDisplacement error returns false");
            Expect(!Input.TryGetFrameId(out _), "Input.TryGetFrameId error returns false");
            Expect(!Input.TryGetSettings(out _), "Input.TryGetSettings error returns false");

            // Unregistered state returns false cleanly without throwing
            s_testReturnError = false;
            Native.ClearRegistrationForTests();
            Expect(!h.TryGetScale(out Vec3 unregScale) &&
                   unregScale.X == 1f && unregScale.Y == 1f && unregScale.Z == 1f,
                "TryGetScale unregistered returns false");
            Expect(!h.TrySetScale(new Vec3(2f, 2f, 2f)), "TrySetScale unregistered returns false");
            Expect(!ObjectHandle.IsValidId(555) && !ObjectHandle.TryGetValid(555, out _),
                "IsValidId/TryGetValid unregistered return false");
            Expect(!h.TryGetTetherConfig(out _), "TryGetTetherConfig unregistered returns false");
            Expect(!h.TryGetCameraView(out _) && !h.SetCameraView(in newView),
                "CameraView unregistered returns false");
            Expect(!h.TryGetCameraFollowConfig(out _), "CameraFollowConfig unregistered returns false");
            Expect(!SceneCamera.IsDebugOverrideActive &&
                   !SceneCamera.TryGetDebugOverride(out _, out _) &&
                   !SceneCamera.TryCycleDebugOverride(out _, out _),
                "SceneCamera unregistered returns false");
            Expect(!Label3D.Show(h, "x") && !Label3D.Show("obj", "x"),
                "Label3D unregistered returns false");
            Expect(!PlayShell.ShowSubtitle("x"), "PlayShell.ShowSubtitle unregistered returns false");
            Expect(!cc.MoveDisplacement(new Vec3(1f, 0f, 0f)),
                "MoveDisplacement unregistered returns false");
            Expect(!Input.TryGetFrameId(out _) && !Input.TryGetSettings(out _),
                "Input helpers unregistered return false");
            s_lastLogText = "unchanged";
            Debug.LogRaw("should-skip");
            Expect(s_lastLogText == "unchanged", "Debug.LogRaw unregistered is no-op");
        }
        finally
        {
            s_testReturnError = false;
            Native.Register(in originalAbi);
            ObjectHandle.ClearRegistry();
        }
    }

    static void RunGameplayHostStageHookTests(in BlunderNativeAbi abi)
    {
        GameplayAutoloads.ResetForReload();
        Native.Register(in abi);
        List<string> log = new();
        List<IDisposable> regs = new();
        try
        {
            // 1. Ordered ready & reset hooks (priority ascending + FIFO tie-break)
            regs.Add(GameplayHost.RegisterReadyHook(() => log.Add("r:10"), order: 10));
            regs.Add(GameplayHost.RegisterReadyHook(() => log.Add("r:-5"), order: -5));
            regs.Add(GameplayHost.RegisterReadyHook(() => log.Add("r:0a"), order: 0));
            regs.Add(GameplayHost.RegisterReadyHook(() => log.Add("r:0b"), order: 0));
            GameplayHost.SetReadyHook(() => log.Add("r:legacy"));
            GameplayHost.InvokeReady();
            Expect(string.Join(",", log) == "r:legacy,r:-5,r:0a,r:0b,r:10",
                "GameplayHost ready hooks preserve legacy + ascending order + FIFO");

            // Clearing legacy hook leaves registered hooks intact
            GameplayHost.SetReadyHook(null);
            log.Clear();
            GameplayHost.InvokeReady();
            Expect(string.Join(",", log) == "r:-5,r:0a,r:0b,r:10",
                "GameplayHost.SetReadyHook(null) preserves registered ready hooks");

            // 2. Ordered reset hooks
            log.Clear();
            regs.Add(GameplayHost.RegisterResetHook(() => log.Add("x:10"), order: 10));
            regs.Add(GameplayHost.RegisterResetHook(() => log.Add("x:-5"), order: -5));
            regs.Add(GameplayHost.RegisterResetHook(() => log.Add("x:0a"), order: 0));
            regs.Add(GameplayHost.RegisterResetHook(() => log.Add("x:0b"), order: 0));
            GameplayHost.SetResetHook(() => log.Add("x:legacy"));
            GameplayHost.InvokeReset();
            Expect(string.Join(",", log) == "x:legacy,x:-5,x:0a,x:0b,x:10",
                "GameplayHost reset hooks preserve legacy + ascending order + FIFO");

            // 3. Stage order across GameplayAutoloads.Tick + paused propagation + legacy post-camera
            log.Clear();
            GameplayHost.SetPostCameraTickHook((dt, paused) =>
            {
                log.Add($"legacyPost:{paused}");
                return false;
            });
            regs.Add(GameplayHost.RegisterTickHook(GameplayTickStage.Late, (_, p) => log.Add($"Late:{p}"), order: 0));
            regs.Add(GameplayHost.RegisterTickHook(GameplayTickStage.PreInput, (_, p) => log.Add($"PreInput:{p}"), order: 0));
            regs.Add(GameplayHost.RegisterTickHook(GameplayTickStage.Simulation, (_, p) => log.Add($"Sim10:{p}"), order: 10));
            regs.Add(GameplayHost.RegisterTickHook(GameplayTickStage.Simulation, (_, p) => log.Add($"Sim-1:{p}"), order: -1));
            regs.Add(GameplayHost.RegisterTickHook(GameplayTickStage.PreSimulation, (_, p) => log.Add($"PreSim:{p}"), order: 0));
            regs.Add(GameplayHost.RegisterTickHook(GameplayTickStage.Camera, (_, p) => log.Add($"Camera:{p}"), order: 0));
            regs.Add(GameplayHost.RegisterTickHook(GameplayTickStage.PostCamera, (_, p) => log.Add($"PostCam:{p}"), order: 0));

            GameplayAutoloads.Tick(0.016f, paused: false);
            string expectedUnpaused =
                "r:-5,r:0a,r:0b,r:10,PreInput:False,PreSim:False,Sim-1:False,Sim10:False,Camera:False,legacyPost:False,PostCam:False,Late:False";
            Expect(string.Join(",", log) == expectedUnpaused,
                $"GameplayAutoloads.Tick stage order unpaused (got {string.Join(",", log)})");

            log.Clear();
            GameplayAutoloads.Tick(0.016f, paused: true);
            string expectedPaused =
                "PreInput:True,PreSim:True,Sim-1:True,Sim10:True,Camera:True,legacyPost:True,PostCam:True,Late:True";
            Expect(string.Join(",", log) == expectedPaused,
                $"GameplayAutoloads.Tick stage order paused (got {string.Join(",", log)})");

            // 4. Idempotent Dispose & self-unregistration during tick
            int selfRuns = 0;
            IDisposable? selfHandle = null;
            selfHandle = GameplayHost.RegisterTickHook(GameplayTickStage.Simulation, (_, _) =>
            {
                selfRuns++;
                selfHandle?.Dispose();
                selfHandle?.Dispose();
            }, order: 50);
            GameplayAutoloads.Tick(0.016f, paused: true);
            GameplayAutoloads.Tick(0.016f, paused: true);
            Expect(selfRuns == 1, "Self-disposing hook runs once with idempotent Dispose");

            // 5. Exception isolation (both registered and unregistered)
            int afterThrow = 0;
            s_lastLogText = "";
            regs.Add(GameplayHost.RegisterTickHook(GameplayTickStage.Late, (_, _) =>
                throw new InvalidOperationException("hook-boom"), order: -10));
            regs.Add(GameplayHost.RegisterTickHook(GameplayTickStage.Late, (_, _) =>
                afterThrow++, order: 10));
            GameplayHost.InvokeTickStage(GameplayTickStage.Late, 0.016f, paused: false);
            Expect(afterThrow == 1 && s_lastLogText.Contains("hook-boom"),
                "Exception isolation logs and continues (registered)");

            Native.ClearRegistrationForTests();
            afterThrow = 0;
            GameplayHost.InvokeTickStage(GameplayTickStage.Late, 0.016f, paused: false);
            Expect(afterThrow == 1, "Exception isolation swallows safely (unregistered)");
            Native.Register(in abi);

            // 6. ResetForTests invokes reset hooks AND preserves registered hooks
            log.Clear();
            int preTestResetCount = GameplayHost.RegisteredResetHookCount;
            GameplayAutoloads.ResetForTests();
            Expect(log.Contains("x:legacy") && log.Contains("x:-5") &&
                   GameplayHost.RegisteredResetHookCount == preTestResetCount &&
                   GameplayHost.RegisteredReadyHookCount > 0 &&
                   GameplayHost.RegisteredTickHookCount > 0,
                "ResetForTests invokes reset hooks and preserves registrations");

            // 7. ResetForReload invokes reset hooks AND clears all legacy + registered hooks
            log.Clear();
            GameplayAutoloads.ResetForReload();
            Expect(log.Contains("x:legacy") && log.Contains("x:10") &&
                   GameplayHost.RegisteredReadyHookCount == 0 &&
                   GameplayHost.RegisteredResetHookCount == 0 &&
                   GameplayHost.RegisteredTickHookCount == 0,
                "ResetForReload invokes reset hooks and clears all hooks");
        }
        finally
        {
            foreach (IDisposable d in regs) d.Dispose();
            GameplayAutoloads.ResetForReload();
            Native.Register(in abi);
        }
    }
}
