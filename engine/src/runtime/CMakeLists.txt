# engine/src/runtime/CMakeLists.txt

add_subdirectory(core/math/fixed)
add_subdirectory(function/physics)

add_library(blunder_engine_core SHARED
    engine.cpp
    engine.h
    "core/base/core_export.h"
    "core/debug/input_present_trace.cpp"
    "core/debug/physics_frame_trace.cpp"
    "core/reflection/native_abi_provider.h"
    "core/reflection/native_abi_provider.cpp"
    "function/physics/physics_character.cpp"
    "function/physics/physics_collision.cpp"
    "function/physics/physics_world.cpp"
    "function/physics/physics_shapecast_trace.cpp"
    "function/scene/character_controller_state.cpp"
    "function/scene/play_camera_override.cpp"
    "function/scene/walk_drive.cpp"
    "resource/asset/asset.cpp"
    "platform/input/gameplay_input.cpp"
    "platform/input/gameplay_input.h"
    "function/global/global_context.cpp"
    "function/global/global_context.h"
    "function/global/engine_host_mode.h"
    "function/job/job_system.cpp"
    "function/job/job_system.h"
    "function/ui/ui_context.cpp"
    "function/ui/ui_context.h"
    "function/ui/ui_event_queue.cpp"
    "function/ui/ui_event_queue.h"
    "function/ui/ui_events.h"
    "function/ui/editor_service_handles.h"
    "function/ui/editor_ui_presentation.h"
    "function/ui/editor_preview_settings.h"
    "function/ui/ui_callback_binder.h"
    "function/ui/ui_host.cpp"
    "function/ui/ui_host.h"
    "function/ui/active_scene_display.cpp"
    "function/ui/active_scene_display.h"
    "function/ui/startup_cover.cpp"
    "function/ui/startup_cover.h"
    "function/ui/engine_open_progress.cpp"
    "function/ui/engine_open_progress.h"
    "core/boot_work_heartbeat.cpp"
    "core/boot_work_heartbeat.h"
    "function/ui/view_models/editor_panels_view_model.cpp"
    "function/ui/view_models/editor_panels_view_model.h"
    "function/ui/viewport/viewport_cpu_frame.h"
    "function/ui/viewport/i_viewport_sink.h"
    "function/ui/viewport/slint_viewport_sink.cpp"
    "function/ui/viewport/slint_viewport_sink.h"
    "function/ui/viewport/sdl_viewport_sink.cpp"
    "function/ui/viewport/sdl_viewport_sink.h"
    "function/ui/viewport/ui_viewport_bridge.cpp"
    "function/ui/viewport/ui_viewport_bridge.h"
    "function/ui/viewport/viewport_input_layer.cpp"
    "function/ui/viewport/viewport_input_layer.h"
    "function/ui/layout/player_shell_chrome.h"
    "function/ui/layout/player_shell_chrome.cpp"
    "function/ui/docking/dock_types.h"
    "function/ui/docking/dock_widget.h"
    "function/ui/docking/dock_widget.cpp"
    "function/ui/docking/dock_node.h"
    "function/ui/docking/dock_node.cpp"
    "function/ui/docking/dock_layout_model.h"
    "function/ui/docking/dock_layout_snapshot.h"
    "function/ui/docking/dock_drag_controller.h"
    "function/ui/docking/dock_drag_controller.cpp"
    "function/ui/docking/dock_manager.h"
    "function/ui/docking/dock_manager.cpp"
    "function/ui/docking/dock_auto_hide.h"
    "function/ui/docking/dock_auto_hide.cpp"
    "function/ui/docking/dock_guide_hit.h"
    "function/ui/docking/dock_guide_hit.cpp"
    "function/ui/docking/dock_floating.h"
    "function/ui/docking/dock_floating_window_host.h"
    "function/ui/docking/dock_floating_window_host.cpp"
    "platform/window/child_window_registry.h"
    "platform/window/child_window_registry.cpp"
    "function/slint/slint_system.h"
    "function/slint/slint_system.cpp"
    "function/slint/slint_preview.cpp"
    "function/slint/slint_hot_refresh.cpp"
    "function/slint/slint_dynamic_hud.h"
    "function/slint/slint_dynamic_hud.cpp"
    "function/slint/slint_preview_bind.cpp"
    "function/slint/slint_binding_generator.cpp"
    "function/slint/slint_binding_generator.h"
    "function/slint/slint_binding_runtime.h"
    "function/slint/slint_designer.cpp"
    "function/slint/slint_console_panel.cpp"
    "function/slint/slint_render_graph_panel.cpp"
    "function/slint/slint_animation_tree_panel.cpp"
    "function/slint/slint_animation_window_panel.cpp"
    "function/slint/slint_attachment_preview.cpp"
    "core/log/log_access.h"
    "core/log/log_access.cpp"
    "core/log/console_ring.h"
    "core/log/console_ring.cpp"
    "core/log/log_system.h"
    "core/log/log_system.cpp"
    "core/debug/input_present_trace.h"
    "core/debug/physics_frame_trace.h"
    "core/base/high_precision_timer.h"
    "core/base/high_precision_timer.cpp"
    "function/debug/frame_timing_ring.h"
    "function/debug/frame_timing_ring.cpp"
    "function/debug/gpu_timestamp_queries.h"
    "function/debug/gpu_timestamp_queries.cpp"
    "function/debug/frame_timing_service.h"
    "function/debug/frame_timing_service.cpp"
    "function/debug/tracy_instrument.h"
    "function/debug/tracy_vk_instrument.h"
    "core/base/macro.h"
    "core/memory/allocators.h"
    "core/memory/allocators.cpp"
    "core/memory/memory_system.h"
    "core/memory/memory_system.cpp"
    "core/memory/eastl_allocator.cpp"
    "core/math/math.h"
    "core/math/math_types.h"
    "core/math/math_utils.h"
    "core/math/math_utils.cpp"
    "core/math/coordinate_system.h"
    "core/math/coordinate_system.cpp"
    "core/math/transform.h"
    "core/math/geometry.h"
    "core/math/interpolation.h"
    "core/event/event.h"
    "core/event/application_event.h"
    "core/event/key_event.h"
    "core/event/mouse_event.h"
    "core/layer/layer.h"
    "core/layer/layer.cpp"
    "core/layer/layer_stack.h"
    "core/layer/layer_stack.cpp"
    "core/reflection/export_macros.h"
    "core/reflection/variant.h"
    "core/reflection/variant.cpp"
    "core/reflection/type_info.h"
    "core/reflection/class_db.h"
    "core/reflection/class_db.cpp"
    "core/reflection/lifecycle.h"
    "core/reflection/lifecycle.cpp"
    "core/reflection/message_dispatch.h"
    "core/reflection/message_dispatch.cpp"
    "core/reflection/engine_c_abi.h"
    "core/reflection/generated/register_generated.h"
    "core/reflection/generated/object.gen.cpp"
    "core/reflection/generated/skeleton_registration.cpp"
    "core/reflection/generated/animation_player_registration.cpp"
    "core/reflection/generated/animation_tree_registration.cpp"
    "core/reflection/generated/skeleton_modifier_registration.cpp"
    "core/reflection/generated/skeleton_look_at_modifier_registration.cpp"
    "core/reflection/generated/skeleton_paper_mouth_modifier_registration.cpp"
    "core/reflection/generated/skeleton_attach_modifier_registration.cpp"
    "core/reflection/generated/skeleton_spring_bone_modifier_registration.cpp"
    "core/object/object_id.h"
    "core/object/behaviour_id.h"
    "core/object/entity_store.h"
    "core/object/object.h"
    "core/object/object.cpp"
    "core/object/skeleton.h"
    "core/object/skeleton.cpp"
    "core/object/animation_pipeline.h"
    "core/object/animation_pipeline.cpp"
    "core/object/skeleton_modifier.h"
    "core/object/skeleton_modifier.cpp"
    "core/object/skeleton_modifier_extra_field.h"
    "core/object/skeleton_modifier_catalog.h"
    "core/object/skeleton_modifier_catalog.cpp"
    "core/object/missing_skeleton_modifier.h"
    "core/object/missing_skeleton_modifier.cpp"
    "core/object/skeleton_modifier_test_double.h"
    "core/object/skeleton_modifier_test_double.cpp"
    "core/object/skeleton_look_at_modifier.h"
    "core/object/skeleton_look_at_modifier.cpp"
    "core/object/skeleton_paper_mouth_modifier.h"
    "core/object/skeleton_paper_mouth_modifier.cpp"
    "core/object/skeleton_attach_modifier.h"
    "core/object/skeleton_attach_modifier.cpp"
    "core/object/skeleton_spring_bone_modifier.h"
    "core/object/skeleton_spring_bone_modifier.cpp"
    "core/object/animation_player.h"
    "core/object/animation_player.cpp"
    "core/object/animation_tree.h"
    "core/object/animation_tree.cpp"
    "core/object/animation_tree_asset.h"
    "core/object/animation_tree_asset.cpp"
    "core/object/animation_method_dispatch.h"
    "core/object/animation_method_dispatch.cpp"
    "core/object/animation_sync_group.h"
    "core/object/animation_sync_group.cpp"
    "core/object/cine_segment_service.h"
    "core/object/cine_segment_service.cpp"
    "core/object/animation_sampler.h"
    "core/object/animation_sampler.cpp"
    "core/object/object_db.h"
    "core/object/object_db.cpp"
    "platform/window/window_system.h"
    "platform/window/window_system.cpp"
    "platform/window/window_raise.h"
    "platform/file_system/file_system.h"
    "platform/file_system/file_system.cpp"
    "project/project_file.h"
    "project/project_file.cpp"
    "project/project_create.h"
    "project/project_create.cpp"
    "project/editor_launch.h"
    "project/editor_launch.cpp"
    "project/player_launch.h"
    "project/player_launch.cpp"
    "project/input_replay.h"
    "project/input_replay.cpp"
    "project/input_replay_runtime.h"
    "project/input_replay_runtime.cpp"
    "project/play_ipc.h"
    "project/play_ipc.cpp"
    "project/play_session_controller.h"
    "project/play_session_controller.cpp"
    "project/play_preflight.h"
    "project/play_preflight.cpp"
    "project/play_authorship_patch.h"
    "project/play_authorship_patch.cpp"
    "project/play_pose_preview.h"
    "project/play_pose_preview.cpp"
    "project/authorship_issue.h"
    "project/play_step.h"
    "project/play_frame.h"
    "project/play_frame.cpp"
    "project/play_diagnose.h"
    "project/play_diagnose.cpp"
    "project/project_list.h"
    "project/project_list.cpp"
    "project/editor_session_restore.h"
    "project/editor_session_restore.cpp"
    "project/editor_detection_settings.h"
    "project/editor_detection_settings.cpp"
    "project/external_editor.h"
    "project/external_editor.cpp"
    "project/project_relaunch.h"
    "project/project_relaunch.cpp"
    "project/project_manager_controller.h"
    "project/project_manager_controller.cpp"
    "project/project_manager_app.h"
    "project/project_manager_app.cpp"
    "function/script/scripts_builder.h"
    "function/script/scripts_builder.cpp"
    "function/script/behaviour_type_catalog.h"
    "function/script/behaviour_type_catalog.cpp"
    "resource/asset/asset.h"
    "resource/asset/guid.h"
    "resource/asset/guid.cpp"
    "resource/asset/asset_descriptor.h"
    "resource/asset/asset_yaml.h"
    "resource/asset/asset_yaml.cpp"
    "resource/asset/mesh_material_override.cpp"
    "resource/asset_registry/asset_registry.h"
    "resource/asset_registry/asset_registry.cpp"
    "resource/asset_cook/asset_cook_types.h"
    "resource/asset_cook/mesh_cooker.h"
    "resource/asset_cook/mesh_cooker.cpp"
    "resource/asset_cook/meshlet_builder.h"
    "resource/asset_cook/meshlet_builder.cpp"
    "resource/asset_cook/texture_cooker.h"
    "resource/asset_cook/texture_cooker.cpp"
    "resource/asset_cook/asset_compiler_service.h"
    "resource/asset_cook/asset_compiler_service.cpp"
    "resource/asset_cook/asset_watch_path.h"
    "resource/asset_cook/asset_watch_path.cpp"
    "resource/asset_import/editor_mesh_hot_reload.h"
    "resource/asset_import/editor_mesh_hot_reload.cpp"
    "resource/asset_dependency/asset_dependency_graph.h"
    "resource/asset_dependency/asset_dependency_graph.cpp"
    "resource/asset_import/asset_import_service.h"
    "resource/asset_import/asset_import_service.cpp"
    "resource/asset_import/gltf_animation_clip_extractor.h"
    "resource/asset_import/gltf_animation_clip_extractor.cpp"
    "resource/asset_import/companion_animation_gltf.h"
    "resource/asset_import/companion_animation_gltf.cpp"
    "resource/asset/material_asset.h"
    "resource/asset/gltf_material_extras.h"
    "resource/asset/gltf_material_extras.cpp"
    "resource/asset/material_import_rules.h"
    "resource/asset/material_import_rules.cpp"
    "resource/asset/shader_asset.h"
    "resource/asset/mesh_asset.h"
    "resource/asset/texture2d_asset.h"
    "resource/asset_manager/asset_manager.h"
    "resource/asset_manager/asset_manager.cpp"
    "resource/asset_manager/asset_manager_gltf.h"
    "resource/asset_manager/asset_manager_gltf.cpp"
    "resource/content/content_entry.h"
    "resource/content/content_index.h"
    "resource/content/content_index.cpp"
    "resource/thumbnail/thumbnail_types.h"
    "resource/thumbnail/thumbnail_cache.h"
    "resource/thumbnail/thumbnail_cache.cpp"
    "resource/thumbnail/scene_thumbnail_fingerprint.h"
    "resource/thumbnail/scene_thumbnail_fingerprint.cpp"
    "resource/thumbnail/thumbnail_resize.h"
    "resource/thumbnail/thumbnail_resize.cpp"
    "resource/thumbnail/thumbnail_placeholders.h"
    "resource/thumbnail/thumbnail_placeholders.cpp"
    "resource/thumbnail/thumbnail_generation_queue.h"
    "resource/thumbnail/thumbnail_generation_queue.cpp"
    "resource/thumbnail/thumbnail_generator.h"
    "resource/thumbnail/thumbnail_generator.cpp"
    "resource/content_browser/content_browser_types.h"
    "resource/content_browser/content_browser_names.h"
    "resource/content_browser/content_browser_names.cpp"
    "resource/content_browser/content_browser_view.h"
    "resource/content_browser/content_browser_view.cpp"
    "resource/content_browser/content_browser_drag.h"
    "resource/content_browser/content_browser_drag.cpp"
    "resource/content_browser/content_browser_drop.h"
    "resource/content_browser/content_browser_drop.cpp"
    "resource/content_browser/content_browser_delete.h"
    "resource/content_browser/content_browser_delete.cpp"
    "resource/content_browser/content_browser_system.h"
    "resource/content_browser/content_browser_system.cpp"
    "resource/content_browser/content_browser_watch.h"
    "resource/content_browser/content_browser_watch.cpp"
    "function/scene/entity_id.h"
    "function/scene/component_pool.h"
    "function/scene/transform_hierarchy.h"
    "function/scene/transform_hierarchy.cpp"
    "function/scene/entity.h"
    "function/scene/entity.cpp"
    "function/scene/scene.h"
    "function/scene/light_component.h"
    "function/scene/fog_component.h"
    "function/scene/collider_component.h"
    "function/scene/character_controller_component.h"
    "function/scene/playtest_status.h"
    "function/scene/playtest_status.cpp"
    "function/scene/environment_component.h"
    "function/scene/light_area_component.h"
    "function/scene/gpu_particle_component.h"
    "function/scene/paper_look.h"
    "function/scene/particle_draw.h"
    "function/scene/particle_draw.cpp"
    "function/scene/scene_environment_particles.h"
    "function/scene/scene_environment_particles.cpp"
    "function/scene/world_content_component.h"
    "function/scene/world_content_tick.h"
    "function/scene/world_content_tick.cpp"
    "function/scene/path3d_math.h"
    "function/audio/audio_system.h"
    "function/audio/audio_system.cpp"
    "function/audio/scene_audio_ambience.h"
    "function/audio/scene_audio_ambience.cpp"
    "function/media/video_decoder.h"
    "function/media/video_decoder.cpp"
    "function/scene/game_shell.h"
    "function/scene/game_shell.cpp"
    "function/scene/localization.h"
    "function/scene/localization.cpp"
    "function/physics/physics_manager.h"
    "function/physics/physics_manager.cpp"
    "function/physics/physics_shapecast_trace.h"
    "function/scene/light_eval.h"
    "function/scene/light_eval.cpp"
    "function/scene/scene_starter.h"
    "function/scene/scene_instance.h"
    "function/scene/scene_instance.cpp"
    "function/scene/scene_serializer.h"
    "function/scene/scene_serializer.cpp"
    "function/scene/scene_document.h"
    "function/scene/scene_document.cpp"
    "function/scene/scene_system.h"
    "function/scene/scene_system.cpp"
    "function/scene/mesh_renderer_component.h"
    "function/scene/gltf_scene_importer.h"
    "function/scene/gltf_scene_importer.cpp"
    "function/scene/gltf_node_extras.h"
    "function/scene/gltf_collision_extras.h"
    "function/scene/gltf_collision_extras.cpp"
    "function/scene/se_world_flatten.h"
    "function/scene/se_world_flatten.cpp"
    "function/scene/skeleton_from_gltf.h"
    "function/scene/skeleton_from_gltf.cpp"
    "function/scene/scene_render_bridge.h"
    "function/scene/scene_render_bridge.cpp"
    "function/scene/cpu_skinning.h"
    "function/scene/cpu_skinning.cpp"
    "function/scene/gpu_skinning.h"
    "function/scene/gpu_skinning.cpp"
    "function/editor/editor_selection_system.h"
    "function/editor/editor_selection_system.cpp"
    "function/editor/selection_focus_bounds.h"
    "function/editor/inspector_transform_ops.h"
    "function/editor/inspector_transform_ops.cpp"
    "function/editor/inspector_asset_ops.h"
    "function/editor/inspector_asset_ops.cpp"
    "function/editor/inspector_mesh_preview.h"
    "function/editor/inspector_mesh_preview.cpp"
    "function/editor/hierarchy_types.h"
    "function/editor/hierarchy_row_icons.h"
    "function/editor/hierarchy_row_icons.cpp"
    "function/editor/hierarchy_line.h"
    "function/editor/hierarchy_system.h"
    "function/editor/hierarchy_system.cpp"
    "function/editor/editor_scene_edit_system.h"
    "function/editor/editor_scene_edit_system.cpp"
    "function/editor/ground_placement.h"
    "function/editor/ground_placement.cpp"
    "function/editor/ground_placement_window.cpp"
    "function/editor/placement_preview_controller.h"
    "function/editor/placement_preview_controller.cpp"
    "function/editor/placement_preview_submit.cpp"
    "function/editor/document_history.h"
    "function/editor/document_history.cpp"
    "function/editor/editor_commands.h"
    "function/editor/editor_commands.cpp"
    "function/editor/inspector_add_ops.h"
    "function/editor/inspector_add_ops.cpp"
    "function/editor/hierarchy_create_ops.h"
    "function/editor/hierarchy_create_ops.cpp"
    "function/editor/object_active_ops.h"
    "function/editor/object_active_ops.cpp"
    "function/editor/align_camera_actions.h"
    "function/editor/align_camera_actions.cpp"
    "function/editor/animation_clip_anatomy.h"
    "function/editor/animation_clip_anatomy.cpp"
    "function/editor/animation_clip_document.h"
    "function/editor/animation_clip_document.cpp"
    "function/editor/animation_clip_editor_controller.h"
    "function/editor/animation_clip_editor_controller.cpp"
    "function/editor/animation_clip_resolve.h"
    "function/editor/animation_clip_resolve.cpp"
    "function/editor/animation_preview_controller.h"
    "function/editor/animation_preview_controller.cpp"
    "function/editor/animation_preview_controller_selection.cpp"
    "function/editor/animation_tree_canvas_document.h"
    "function/editor/animation_tree_canvas_document.cpp"
    "function/editor/animation_tree_live_snapshot.h"
    "function/editor/animation_tree_live_snapshot.cpp"
    "function/editor/animation_tree_editor_controller.h"
    "function/editor/animation_tree_editor_controller.cpp"
    "function/editor/animation_sync_cine_preview_controller.h"
    "function/editor/animation_sync_cine_preview_controller.cpp"
    "function/editor/document_history_helpers.h"
    "function/editor/document_history_helpers.cpp"
    "function/editor/authorship_system.h"
    "function/editor/authorship_system.cpp"
    "function/editor/content_browser_commands.h"
    "function/editor/content_browser_commands.cpp"
    "function/editor/mesh_material_inspector_commands.h"
    "function/editor/mesh_material_inspector_commands.cpp"
    "function/editor/viewport_pick_system.h"
    "function/editor/viewport_pick_system.cpp"
    "function/editor/render_graph_editor_controller.h"
    "function/editor/render_graph_editor_controller.cpp"
    "function/script/dotnet_host.h"
    "function/script/dotnet_host.cpp"
    "function/script/scene_behaviour_mount.h"
    "function/script/scene_behaviour_mount.cpp"
    "resource/asset/scene_asset.h"
)

add_subdirectory(function/render)

slint_target_sources(blunder_engine_core NAMESPACE BlunderPm
    "function/slint/project_manager.slint"
)
slint_target_sources(blunder_engine_core NAMESPACE BlunderPlayerHud
    "function/slint/player_hud_window.slint"
)
# Compile only the three top-level Slint roots actually included from C++.
# The other .slint files are imported directly/transitively by editor_window.slint;
# compiling them separately in the default namespace causes LNK2005 duplicates
# when linking SHARED blunder_engine_core (previously masked by static archive selection).
slint_target_sources(blunder_engine_core
    "function/slint/editor_window.slint"
)

# Generated editor_window.cpp is ~10MB; Debug+PCH on that TU trips MSVC C1060.
# slint_system.cpp is also huge (includes editor_window.h); MSVC has dropped
# later member bodies from that TU (syncConsolePanel became UNDEF).
if(MSVC)
    set_source_files_properties(
        "${CMAKE_CURRENT_BINARY_DIR}/slint_generated_editor_window_1.cpp"
        PROPERTIES
            SKIP_PRECOMPILE_HEADERS ON
            COMPILE_OPTIONS "/Zm400;/bigobj"
            VS_SETTINGS "DebugInformationFormat=None"
    )
    set_source_files_properties(
        "function/slint/slint_system.cpp"
        "function/slint/slint_preview.cpp"
        "function/slint/slint_hot_refresh.cpp"
        "function/slint/slint_dynamic_hud.cpp"
        "function/slint/slint_preview_bind.cpp"
        "function/slint/slint_console_panel.cpp"
        "function/slint/slint_render_graph_panel.cpp"
        "function/slint/slint_animation_tree_panel.cpp"
        "function/slint/slint_animation_window_panel.cpp"
        PROPERTIES
            COMPILE_OPTIONS "/Zm400;/bigobj"
            SKIP_PRECOMPILE_HEADERS ON
    )
    set_source_files_properties(
        "function/slint/slint_console_panel.cpp"
        PROPERTIES
            SKIP_PRECOMPILE_HEADERS ON
    )
endif()

target_sources(blunder_engine_core PRIVATE ${RENDER_SOURCES})

set_target_properties(blunder_engine_core PROPERTIES
    OUTPUT_NAME "blunder_engine_core"
    DEBUG_POSTFIX ""
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

target_include_directories(blunder_engine_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/..
        ${CMAKE_SOURCE_DIR}/engine/3rdparty/spdlog/include
    PRIVATE
        # Vendored RenderDoc In-Application API header (renderdoc_app.h).
        # Used by function/render/debug/renderdoc_capture.cpp to drive
        # Start/EndFrameCapture explicitly under headless Vulkan, where
        # RenderDoc's vkQueuePresentKHR hook never fires.
        ${CMAKE_SOURCE_DIR}/engine/3rdparty/renderdoc
)

# ============================================================================
# Precompiled Headers (PCH) - Reduces compilation time
# ============================================================================
target_precompile_headers(blunder_engine_core
    PRIVATE
        pch.h
)

# When PCH is disabled (e.g. Ninja + sccache), keep implicit pch.h declarations
# working without editing runtime sources by force-including the relative header
# on every non-SKIP_PRECOMPILE_HEADERS C++ TU (sccache caches /FI cleanly).
if(MSVC AND CMAKE_DISABLE_PRECOMPILE_HEADERS)
    get_target_property(_blunder_rt_sources blunder_engine_core SOURCES)
    foreach(_blunder_rt_src IN LISTS _blunder_rt_sources)
        if(_blunder_rt_src MATCHES "\\.(cpp|cxx|cc)$")
            get_source_file_property(_blunder_skip_pch "${_blunder_rt_src}" SKIP_PRECOMPILE_HEADERS)
            if(NOT _blunder_skip_pch)
                set_property(SOURCE "${_blunder_rt_src}" APPEND PROPERTY
                    COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:CXX>:/FIruntime/pch.h>"
                )
            endif()
        endif()
    endforeach()
    unset(_blunder_rt_sources)
    unset(_blunder_rt_src)
    unset(_blunder_skip_pch)
endif()

# Export Blunder core symbols and folded EASTL runtime from blunder_engine_core.
target_compile_definitions(blunder_engine_core
    PRIVATE
        BLUNDER_CORE_EXPORTS
    INTERFACE
        BLUNDER_CORE_SHARED
    PUBLIC
        SPDLOG_COMPILED_LIB
)
if(WIN32)
    target_compile_definitions(blunder_engine_core PRIVATE
        "EASTL_API=__declspec(dllexport)"
    )
endif()

# Enable conformant preprocessor for __VA_OPT__ support (C++20)
if(MSVC)
    target_compile_options(blunder_engine_core PRIVATE /Zc:preprocessor)
    target_compile_options(blunder_engine_core PUBLIC /wd4251 /wd4275 /utf-8)
    # EASTL/allocator.h declares operator==(const allocator&, const allocator&)
    # without EASTL_API, so export its definition from eastl_allocator.cpp
    # without editing the EASTL submodule.
    target_link_options(blunder_engine_core PRIVATE
        "/EXPORT:??8eastl@@YA_NAEBVallocator@0@0@Z"
    )
endif()

# Cap cl.exe /MP workers (VS generator ignores /MPn - see cmake/compiler.cmake).
blunder_msvc_limit_cl_mp(blunder_engine_core)

target_link_libraries(blunder_engine_core
    PUBLIC
        blunder_eastl_interface
        glm
        blunder_fixed_math
        Vulkan::Vulkan
        vma
        Slint::Slint
        SDL3::SDL3
        # Invariant: never call spdlog::* directly outside blunder_engine_core
        # (static spdlog keeps a per-DSO registry instance; use LogSystem).
        spdlog
    PRIVATE
        $<LINK_LIBRARY:WHOLE_ARCHIVE,EASTL>
        Recast
        Detour
        DetourCrowd
        DetourTileCache
        cgltf
        assimp
        stb
        slang::slang
        yaml-cpp
        meshoptimizer
)

if(TARGET efsw)
    target_compile_definitions(blunder_engine_core PRIVATE BLUNDER_HAS_EFSW=1)
    target_link_libraries(blunder_engine_core PRIVATE efsw)
endif()

# Local checkout: compile in Editor Session root when no --project-root so VS F5
# works for Debug and Release. Packaged builds pass -DBLUNDER_PACKAGED_BUILD=ON
# (ADR 0010: no silent compile-time root in shipping binaries).
# PUBLIC so engine_editor main.cpp sees the define (PRIVATE would not propagate).
option(BLUNDER_PACKAGED_BUILD
    "Omit compile-time BLUNDER_PROJECT_ROOT (packaged editor)" OFF)
if(NOT DEFINED BLUNDER_DEFAULT_PROJECT_ROOT OR BLUNDER_DEFAULT_PROJECT_ROOT STREQUAL "")
    set(BLUNDER_DEFAULT_PROJECT_ROOT "E:/Blunder Projects/Test")
endif()

if(NOT BLUNDER_PACKAGED_BUILD AND NOT BLUNDER_DEFAULT_PROJECT_ROOT STREQUAL "")
    target_compile_definitions(blunder_engine_core
        PUBLIC
            BLUNDER_PROJECT_ROOT="${BLUNDER_DEFAULT_PROJECT_ROOT}"
    )
    message(STATUS
        "[Blunder] BLUNDER_PROJECT_ROOT=${BLUNDER_DEFAULT_PROJECT_ROOT}")
else()
    message(STATUS "[Blunder] BLUNDER_PROJECT_ROOT omitted (packaged / empty)")
endif()

if(WIN32)
    target_link_libraries(blunder_engine_core PRIVATE mfplat mfreadwrite mfuuid ole32)
endif()
if(BLUNDER_RENDER_BACKEND STREQUAL "d3d12")
    target_compile_definitions(blunder_engine_core PRIVATE BLUNDER_RENDER_BACKEND_D3D12=1)
else()
    target_compile_definitions(blunder_engine_core PRIVATE BLUNDER_RENDER_BACKEND_VULKAN=1)
endif()

if(WIN32)
    target_link_libraries(blunder_engine_core PRIVATE d3d12 dxgi ws2_32)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(blunder_engine_core PRIVATE ${CMAKE_DL_LIBS})
    # Official Slint Linux SDK libslint_cpp.so has no SONAME, so CMake rewrites
    # even a direct file path in target_link_libraries() to -lslint_cpp (via
    # CMAKE_PLATFORM_USES_PATH_WHEN_NO_SONAME / CheckSharedLibNoSOName), making
    # DT_NEEDED the bare name resolved via LD_LIBRARY_PATH/RUNPATH. Pass the
    # absolute SDK library path directly to ld with --no-as-needed so DT_NEEDED
    # pins that exact file (and precedes Slint::Slint's -lslint_cpp).
    if(DEFINED _slint_install_dir)
        set(_blunder_slint_sdk_so "${_slint_install_dir}/lib/libslint_cpp.so")
        if(TARGET slint_cpp-shared)
            set(_blunder_slint_so "$<TARGET_FILE:slint_cpp-shared>")
        elseif(EXISTS "${_blunder_slint_sdk_so}")
            set(_blunder_slint_so "${_blunder_slint_sdk_so}")
        endif()
        if(DEFINED _blunder_slint_so)
            target_link_options(blunder_engine_core PRIVATE
                "-Wl,--push-state,--no-as-needed"
                "${_blunder_slint_so}"
                "-Wl,--pop-state"
            )
            unset(_blunder_slint_so)
        endif()
        unset(_blunder_slint_sdk_so)
    endif()
endif()

if(TRACY_ENABLE)
    target_link_libraries(blunder_engine_core PRIVATE TracyClient)
    target_compile_definitions(blunder_engine_core PRIVATE
        TRACY_ENABLE
        TRACY_ON_DEMAND
        TRACY_ONLY_LOCALHOST
        TRACY_NO_BROADCAST
    )
    message(STATUS "[Blunder] Tracy Client linked into blunder_engine_core (on-demand, localhost)")
endif()

# Consumer-side PCH host compiled with dllimport definitions (BLUNDER_CORE_SHARED,
# EASTL_DLL=1) so consumers never inherit dllexport macros from blunder_engine_core.
add_library(blunder_runtime_pch STATIC
    "pch_stub.cpp"
)
target_include_directories(blunder_runtime_pch
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/..
)
target_link_libraries(blunder_runtime_pch
    PRIVATE
        blunder_eastl_interface
        glm
        spdlog
)
target_compile_definitions(blunder_runtime_pch
    PRIVATE
        BLUNDER_CORE_SHARED
)
if(MSVC)
    target_compile_options(blunder_runtime_pch PRIVATE /Zc:preprocessor /wd4251 /wd4275 /utf-8)
endif()
blunder_msvc_limit_cl_mp(blunder_runtime_pch)
target_precompile_headers(blunder_runtime_pch
    PRIVATE
        pch.h
)

# SHARED C-ABI DLL linking the single shared blunder_engine_core image.
add_library(blunder_engine_c SHARED
    "core/reflection/engine_c_abi.cpp"
    "core/reflection/engine_c_abi_physics.cpp"
    "core/reflection/engine_c_abi_debug_draw.cpp"
    "core/reflection/engine_c_abi_camera.cpp"
    "core/reflection/engine_c_abi_walk.cpp"
    "core/reflection/engine_c_abi_audio.cpp"
    "core/reflection/engine_c_abi_shell.cpp"
)
target_include_directories(blunder_engine_c
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/..
    PRIVATE
        ${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf
)
target_link_libraries(blunder_engine_c
    PRIVATE
        blunder_engine_core
)
target_compile_definitions(blunder_engine_c
    PRIVATE
        BLUNDER_ENGINE_C_EXPORTS
    INTERFACE
        BLUNDER_ENGINE_C_DLL
)
# Keep DLL basename stable for Approach A / single-image LoadLibrary hosts.
set_target_properties(blunder_engine_c PROPERTIES
    OUTPUT_NAME "blunder_engine_c"
    DEBUG_POSTFIX ""
)
if(WIN32)
    set_target_properties(blunder_engine_c PROPERTIES
        C_VISIBILITY_PRESET hidden
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
elseif(UNIX AND NOT APPLE)
    # Use a linker version script instead of -fvisibility=hidden so 3rdparty
    # header declarations without visibility attributes (e.g. eastl::operator==)
    # remain default-visible imports while only blunder_* symbols are exported.
    set(_blunder_c_version_script "${CMAKE_CURRENT_BINARY_DIR}/blunder_engine_c.map")
    set(_blunder_c_version_script_content "{\n  global:\n    blunder_*;\n  local:\n    *;\n};\n")
    set(_blunder_c_write_map TRUE)
    if(EXISTS "${_blunder_c_version_script}")
        file(READ "${_blunder_c_version_script}" _blunder_c_existing_map)
        if(_blunder_c_existing_map STREQUAL _blunder_c_version_script_content)
            set(_blunder_c_write_map FALSE)
        endif()
    endif()
    if(_blunder_c_write_map)
        file(WRITE "${_blunder_c_version_script}" "${_blunder_c_version_script_content}")
    endif()
    target_link_options(blunder_engine_c PRIVATE
        "-Wl,--version-script=${_blunder_c_version_script}"
    )
    set_property(TARGET blunder_engine_c APPEND PROPERTY
        LINK_DEPENDS "${_blunder_c_version_script}")
    unset(_blunder_c_version_script)
    unset(_blunder_c_version_script_content)
    unset(_blunder_c_write_map)
    unset(_blunder_c_existing_map)
endif()
if(MSVC)
    target_compile_options(blunder_engine_c PRIVATE /Zc:preprocessor)
endif()

# ---------------------------------------------------------------------------
# Blunder.Api (net10.0) - hand-authored managed bindings over blunder_engine_c.
# Stages Blunder.Api.dll beside bin/<Config>/ for Create HintPath:
#   $(BlunderEngineDir)/Blunder.Api.dll where BlunderEngineDir is the
#   directory containing engine_editor.exe (same as bin/<Config>/).
# ---------------------------------------------------------------------------
find_program(BLUNDER_DOTNET_EXE NAMES dotnet)
set(BLUNDER_API_CSPROJ
    "${CMAKE_SOURCE_DIR}/engine/managed/Blunder.Api/Blunder.Api.csproj")
set(BLUNDER_API_DLL_SRC
    "${CMAKE_SOURCE_DIR}/engine/managed/Blunder.Api/bin/$<CONFIG>/net10.0/Blunder.Api.dll")
set(BLUNDER_API_DLL_DST
    "${CMAKE_BINARY_DIR}/bin/$<CONFIG>/Blunder.Api.dll")

if(BLUNDER_DOTNET_EXE)
    add_custom_target(blunder_api ALL
        COMMAND "${BLUNDER_DOTNET_EXE}" build "${BLUNDER_API_CSPROJ}"
                -c $<CONFIG> --nologo
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CMAKE_BINARY_DIR}/bin/$<CONFIG>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_API_DLL_SRC}"
                "${BLUNDER_API_DLL_DST}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:blunder_engine_c>"
                "${CMAKE_BINARY_DIR}/bin/$<CONFIG>/"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building Blunder.Api and staging beside bin/<Config>/"
        VERBATIM
        SOURCES "${BLUNDER_API_CSPROJ}"
    )
    add_dependencies(blunder_api blunder_engine_c)
else()
    message(WARNING
        "dotnet SDK not found on PATH; skipping Blunder.Api (net10.0) build. "
        "Install .NET 10 SDK to enable managed scripting bindings.")
endif()

# ---------------------------------------------------------------------------
# CoreCLR host (nethost / hostfxr) + Blunder.ScriptHost
# Requires .NET 10 host pack. Prefer DOTNET_ROOT, else directory of `dotnet`.
# ---------------------------------------------------------------------------
set(BLUNDER_HAS_NETHOST FALSE)
if(WIN32)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(_blunder_dotnet_rid "win-x64")
    else()
        set(_blunder_dotnet_rid "win-x86")
    endif()
elseif(APPLE)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
        set(_blunder_dotnet_rid "osx-arm64")
    else()
        set(_blunder_dotnet_rid "osx-x64")
    endif()
else()
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
        set(_blunder_dotnet_rid "linux-arm64")
    else()
        set(_blunder_dotnet_rid "linux-x64")
    endif()
endif()

if(DEFINED ENV{DOTNET_ROOT} AND NOT "$ENV{DOTNET_ROOT}" STREQUAL "")
    set(_blunder_dotnet_root "$ENV{DOTNET_ROOT}")
elseif(BLUNDER_DOTNET_EXE)
    get_filename_component(_blunder_dotnet_root "${BLUNDER_DOTNET_EXE}" DIRECTORY)
else()
    set(_blunder_dotnet_root "")
endif()

set(_blunder_host_pack_root
    "${_blunder_dotnet_root}/packs/Microsoft.NETCore.App.Host.${_blunder_dotnet_rid}")
if(EXISTS "${_blunder_host_pack_root}")
    file(GLOB _blunder_host_versions LIST_DIRECTORIES true
         "${_blunder_host_pack_root}/*")
    if(_blunder_host_versions)
        list(SORT _blunder_host_versions COMPARE NATURAL ORDER DESCENDING)
        list(GET _blunder_host_versions 0 _blunder_host_ver_dir)
        set(BLUNDER_NETHOST_DIR
            "${_blunder_host_ver_dir}/runtimes/${_blunder_dotnet_rid}/native")
        if(EXISTS "${BLUNDER_NETHOST_DIR}/nethost.h" AND
           (EXISTS "${BLUNDER_NETHOST_DIR}/nethost.lib" OR
            EXISTS "${BLUNDER_NETHOST_DIR}/libnethost.so" OR
            EXISTS "${BLUNDER_NETHOST_DIR}/libnethost.dylib" OR
            EXISTS "${BLUNDER_NETHOST_DIR}/libnethost.a"))
            set(BLUNDER_HAS_NETHOST TRUE)
        endif()
    endif()
endif()

# Visible to engine/src/tests (sibling) for nethost.dll copy beside test exe.
set(BLUNDER_HAS_NETHOST "${BLUNDER_HAS_NETHOST}" PARENT_SCOPE)
set(BLUNDER_NETHOST_DIR "${BLUNDER_NETHOST_DIR}" PARENT_SCOPE)
set(BLUNDER_DOTNET_EXE "${BLUNDER_DOTNET_EXE}" PARENT_SCOPE)

if(BLUNDER_HAS_NETHOST)
    message(STATUS "Blunder nethost: ${BLUNDER_NETHOST_DIR}")
    target_compile_definitions(blunder_engine_core PUBLIC BLUNDER_HAS_NETHOST=1)
    target_include_directories(blunder_engine_core PRIVATE "${BLUNDER_NETHOST_DIR}")
    target_link_directories(blunder_engine_core PRIVATE "${BLUNDER_NETHOST_DIR}")
    target_link_libraries(blunder_engine_core PRIVATE nethost)
    if(UNIX AND NOT APPLE)
        set_property(TARGET blunder_engine_core APPEND PROPERTY
            BUILD_RPATH "${BLUNDER_NETHOST_DIR}")
        if(EXISTS "${BLUNDER_NETHOST_DIR}/libnethost.so")
            add_custom_command(TARGET blunder_engine_core POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${BLUNDER_NETHOST_DIR}/libnethost.so"
                    "$<TARGET_FILE_DIR:blunder_engine_core>/libnethost.so"
                COMMENT "Copying libnethost.so beside blunder_engine_core"
            )
        endif()
    endif()
else()
    target_compile_definitions(blunder_engine_core PUBLIC BLUNDER_HAS_NETHOST=0)
    message(WARNING
        "nethost not found (need .NET 10 host pack under DOTNET_ROOT or "
        "beside `dotnet` on PATH). DotNetHost::start will return false. "
        "Install .NET 10 SDK and/or set DOTNET_ROOT.")
endif()

# Single centralized Windows DLL staging hook beside bin/<Config>/ so all
# executables and tests find every shared dependency without per-test copies.
if(WIN32)
    blunder_copy_runtime_dlls(blunder_engine_core)
    if(BLUNDER_HAS_NETHOST AND EXISTS "${BLUNDER_NETHOST_DIR}/nethost.dll")
        add_custom_command(TARGET blunder_engine_core POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_NETHOST_DIR}/nethost.dll"
                "$<TARGET_FILE_DIR:blunder_engine_core>/nethost.dll"
            COMMENT "Copying nethost.dll beside blunder_engine_core"
        )
    endif()
endif()

set(BLUNDER_SCRIPTHOST_CSPROJ
    "${CMAKE_SOURCE_DIR}/engine/managed/Blunder.ScriptHost/Blunder.ScriptHost.csproj")
set(BLUNDER_SCRIPTHOST_OUT_DIR
    "${CMAKE_SOURCE_DIR}/engine/managed/Blunder.ScriptHost/bin/$<CONFIG>/net10.0")
set(BLUNDER_SCRIPTHOST_STAGE_DIR
    "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")

if(BLUNDER_DOTNET_EXE)
    add_custom_target(blunder_script_host ALL
        COMMAND "${BLUNDER_DOTNET_EXE}" build "${BLUNDER_SCRIPTHOST_CSPROJ}"
                -c $<CONFIG> --nologo
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "${BLUNDER_SCRIPTHOST_STAGE_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_SCRIPTHOST_OUT_DIR}/Blunder.ScriptHost.dll"
                "${BLUNDER_SCRIPTHOST_STAGE_DIR}/Blunder.ScriptHost.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_SCRIPTHOST_OUT_DIR}/Blunder.ScriptHost.runtimeconfig.json"
                "${BLUNDER_SCRIPTHOST_STAGE_DIR}/Blunder.ScriptHost.runtimeconfig.json"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_SCRIPTHOST_OUT_DIR}/Blunder.Api.dll"
                "${BLUNDER_SCRIPTHOST_STAGE_DIR}/Blunder.Api.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:blunder_engine_c>"
                "${BLUNDER_SCRIPTHOST_STAGE_DIR}/"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building Blunder.ScriptHost and staging beside bin/<Config>/"
        VERBATIM
        SOURCES "${BLUNDER_SCRIPTHOST_CSPROJ}"
    )
    add_dependencies(blunder_script_host blunder_engine_c)
    if(TARGET blunder_api)
        add_dependencies(blunder_script_host blunder_api)
    endif()
else()
    message(WARNING
        "dotnet SDK not found on PATH; skipping Blunder.ScriptHost build. "
        "Install .NET 10 SDK (and set DOTNET_ROOT if needed) for CoreCLR hosting.")
endif()

# ---------------------------------------------------------------------------
# Blunder.ScriptsCatalog �?post-build Behaviour type metadata scanner.
# Stages beside bin/<Config>/ for ScriptsBuilder invocation.
# ---------------------------------------------------------------------------
set(BLUNDER_SCRIPTS_CATALOG_CSPROJ
    "${CMAKE_SOURCE_DIR}/engine/managed/Blunder.ScriptsCatalog/Blunder.ScriptsCatalog.csproj")
set(BLUNDER_SCRIPTS_CATALOG_OUT_DIR
    "${CMAKE_SOURCE_DIR}/engine/managed/Blunder.ScriptsCatalog/bin/$<CONFIG>/net10.0")
set(BLUNDER_SCRIPTS_CATALOG_STAGE_DIR
    "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")

if(BLUNDER_DOTNET_EXE)
    add_custom_target(blunder_scripts_catalog ALL
        COMMAND "${BLUNDER_DOTNET_EXE}" build "${BLUNDER_SCRIPTS_CATALOG_CSPROJ}"
                -c $<CONFIG> --nologo
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "${BLUNDER_SCRIPTS_CATALOG_STAGE_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_SCRIPTS_CATALOG_OUT_DIR}/Blunder.ScriptsCatalog.dll"
                "${BLUNDER_SCRIPTS_CATALOG_STAGE_DIR}/Blunder.ScriptsCatalog.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_SCRIPTS_CATALOG_OUT_DIR}/Blunder.ScriptsCatalog.runtimeconfig.json"
                "${BLUNDER_SCRIPTS_CATALOG_STAGE_DIR}/Blunder.ScriptsCatalog.runtimeconfig.json"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_API_DLL_SRC}"
                "${BLUNDER_SCRIPTS_CATALOG_STAGE_DIR}/Blunder.Api.dll"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building Blunder.ScriptsCatalog and staging beside bin/<Config>/"
        VERBATIM
        SOURCES "${BLUNDER_SCRIPTS_CATALOG_CSPROJ}"
    )
    if(TARGET blunder_api)
        add_dependencies(blunder_scripts_catalog blunder_api)
    endif()
else()
    message(WARNING
        "dotnet SDK not found on PATH; skipping Blunder.ScriptsCatalog build.")
endif()

# ---------------------------------------------------------------------------
# Blunder.Analyzers — Roslyn analyzer & code fixes for C# Behaviour scripts.
# Stages beside bin/<Config>/ for VS Code workspace sync and MSBuild.
# ---------------------------------------------------------------------------
set(BLUNDER_ANALYZERS_CSPROJ
    "${CMAKE_SOURCE_DIR}/engine/managed/Blunder.Analyzers/Blunder.Analyzers.csproj")
set(BLUNDER_ANALYZERS_DLL_SRC
    "${CMAKE_SOURCE_DIR}/engine/managed/Blunder.Analyzers/bin/$<CONFIG>/netstandard2.0/Blunder.Analyzers.dll")
set(BLUNDER_ANALYZERS_DLL_DST
    "${CMAKE_BINARY_DIR}/bin/$<CONFIG>/Blunder.Analyzers.dll")

if(BLUNDER_DOTNET_EXE)
    add_custom_target(blunder_analyzers ALL
        COMMAND "${BLUNDER_DOTNET_EXE}" build "${BLUNDER_ANALYZERS_CSPROJ}"
                -c $<CONFIG> --nologo
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CMAKE_BINARY_DIR}/bin/$<CONFIG>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_ANALYZERS_DLL_SRC}"
                "${BLUNDER_ANALYZERS_DLL_DST}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building Blunder.Analyzers and staging beside bin/<Config>/"
        VERBATIM
        SOURCES "${BLUNDER_ANALYZERS_CSPROJ}"
    )
else()
    message(WARNING
        "dotnet SDK not found on PATH; skipping Blunder.Analyzers build.")
endif()
