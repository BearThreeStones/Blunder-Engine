enable_testing()

add_executable(translate_modal_session_tests
    "translate_modal_session_tests.cpp"
)

target_link_libraries(translate_modal_session_tests
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(translate_modal_session_tests PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(translate_modal_session_tests
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME translate_modal_session_tests
    COMMAND translate_modal_session_tests)

add_executable(transform_gizmo_hover_test
    "transform_gizmo_hover_test.cpp"
)

target_link_libraries(transform_gizmo_hover_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(transform_gizmo_hover_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(transform_gizmo_hover_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME transform_gizmo_hover_test
    COMMAND transform_gizmo_hover_test)

add_executable(outline_color_tests
    "outline_color_tests.cpp"
)

target_link_libraries(outline_color_tests
    PRIVATE
)

target_include_directories(outline_color_tests
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(outline_color_tests PRIVATE /Zc:preprocessor)
endif()

add_test(NAME outline_color_tests
         COMMAND outline_color_tests)

add_executable(hierarchy_line_test
    "hierarchy_line_test.cpp"
)

target_link_libraries(hierarchy_line_test
    PRIVATE
)

target_include_directories(hierarchy_line_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(hierarchy_line_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME hierarchy_line_test
         COMMAND hierarchy_line_test)

add_executable(outline_aa_test
    "outline_aa_test.cpp"
    "../runtime/function/render/overlay/outline_aa.cpp"
)

target_include_directories(outline_aa_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(outline_aa_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME outline_aa_test
         COMMAND outline_aa_test)

add_executable(placement_preview_test
    "placement_preview_test.cpp"
)

target_link_libraries(placement_preview_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(placement_preview_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(placement_preview_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME placement_preview_test
         COMMAND placement_preview_test)

add_executable(spawn_mesh_primitives_test
    "spawn_mesh_primitives_test.cpp"
)

target_link_libraries(spawn_mesh_primitives_test
    PRIVATE blunder_engine_core
)

target_include_directories(spawn_mesh_primitives_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(spawn_mesh_primitives_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(spawn_mesh_primitives_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME spawn_mesh_primitives_test
         COMMAND spawn_mesh_primitives_test)

add_executable(scene_mesh_attach_test
    "scene_mesh_attach_test.cpp"
)

target_link_libraries(scene_mesh_attach_test
    PRIVATE blunder_engine_core
)

target_include_directories(scene_mesh_attach_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_mesh_attach_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_mesh_attach_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_mesh_attach_test
         COMMAND scene_mesh_attach_test)

add_executable(se_world_flatten_test
    "se_world_flatten_test.cpp"
)

target_link_libraries(se_world_flatten_test
    PRIVATE blunder_engine_core
)

target_include_directories(se_world_flatten_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(se_world_flatten_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(se_world_flatten_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME se_world_flatten_test
         COMMAND se_world_flatten_test)

add_executable(play_reload_scene_test
    "play_reload_scene_test.cpp"
)

target_link_libraries(play_reload_scene_test
    PRIVATE blunder_engine_core
)

target_include_directories(play_reload_scene_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(play_reload_scene_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(play_reload_scene_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME play_reload_scene_test
         COMMAND play_reload_scene_test)

add_executable(play_authorship_patch_test
    "play_authorship_patch_test.cpp"
)

target_link_libraries(play_authorship_patch_test
    PRIVATE blunder_engine_core
)

target_include_directories(play_authorship_patch_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(play_authorship_patch_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(play_authorship_patch_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME play_authorship_patch_test
         COMMAND play_authorship_patch_test)

add_executable(play_pose_preview_test
    "play_pose_preview_test.cpp"
)

target_link_libraries(play_pose_preview_test
    PRIVATE blunder_engine_core
)

target_include_directories(play_pose_preview_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(play_pose_preview_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(play_pose_preview_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME play_pose_preview_test
         COMMAND play_pose_preview_test)

add_executable(inspector_transform_ops_test
    "inspector_transform_ops_test.cpp"
)

target_link_libraries(inspector_transform_ops_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(inspector_transform_ops_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(inspector_transform_ops_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME inspector_transform_ops_test
         COMMAND inspector_transform_ops_test)

add_executable(inspector_asset_ops_test
    "inspector_asset_ops_test.cpp"
)

target_link_libraries(inspector_asset_ops_test
    PRIVATE blunder_engine_core
)

target_include_directories(inspector_asset_ops_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(inspector_asset_ops_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME inspector_asset_ops_test
         COMMAND inspector_asset_ops_test)

add_executable(mesh_preview_orbit_camera_test
    "mesh_preview_orbit_camera_test.cpp"
)

target_link_libraries(mesh_preview_orbit_camera_test
    PRIVATE blunder_engine_core
)

target_include_directories(mesh_preview_orbit_camera_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(mesh_preview_orbit_camera_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME mesh_preview_orbit_camera_test
         COMMAND mesh_preview_orbit_camera_test)

add_executable(classdb_test
    "classdb_test.cpp"
)

target_link_libraries(classdb_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(classdb_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(classdb_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME classdb_test
         COMMAND classdb_test)

add_executable(job_system_test
    "job_system_test.cpp"
)

target_link_libraries(job_system_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(job_system_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(job_system_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME job_system_test
         COMMAND job_system_test)

add_executable(frame_timing_ring_test
    "frame_timing_ring_test.cpp"
    "../runtime/function/debug/frame_timing_ring.cpp"
)
target_include_directories(frame_timing_ring_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)
if(MSVC)
    target_compile_options(frame_timing_ring_test PRIVATE /Zc:preprocessor)
endif()
add_test(NAME frame_timing_ring_test
         COMMAND frame_timing_ring_test)

add_executable(frame_graph_test
    "frame_graph_test.cpp"
)

target_link_libraries(frame_graph_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(frame_graph_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(frame_graph_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME frame_graph_test
         COMMAND frame_graph_test)

add_executable(frame_graph_async_compute_test
    "frame_graph_async_compute_test.cpp"
)

target_link_libraries(frame_graph_async_compute_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(frame_graph_async_compute_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(frame_graph_async_compute_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME frame_graph_async_compute_test
         COMMAND frame_graph_async_compute_test)

add_executable(frame_graph_parallel_waves_test
    "frame_graph_parallel_waves_test.cpp"
)

target_link_libraries(frame_graph_parallel_waves_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(frame_graph_parallel_waves_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(frame_graph_parallel_waves_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME frame_graph_parallel_waves_test
         COMMAND frame_graph_parallel_waves_test)

add_executable(vulkan_async_compute_test
    "vulkan_async_compute_test.cpp"
)

target_link_libraries(vulkan_async_compute_test
    PRIVATE blunder_engine_core vma
)

if(MSVC)
    target_compile_options(vulkan_async_compute_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(vulkan_async_compute_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME vulkan_async_compute_test
         COMMAND vulkan_async_compute_test)

add_executable(vulkan_frame_graph_parallel_test
    "vulkan_frame_graph_parallel_test.cpp"
)

target_link_libraries(vulkan_frame_graph_parallel_test
    PRIVATE blunder_engine_core vma
)

if(MSVC)
    target_compile_options(vulkan_frame_graph_parallel_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(vulkan_frame_graph_parallel_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME vulkan_frame_graph_parallel_test
         COMMAND vulkan_frame_graph_parallel_test)

add_executable(vulkan_frame_graph_recorder_test
    "vulkan_frame_graph_recorder_test.cpp"
)

target_link_libraries(vulkan_frame_graph_recorder_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(vulkan_frame_graph_recorder_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(vulkan_frame_graph_recorder_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME vulkan_frame_graph_recorder_test
         COMMAND vulkan_frame_graph_recorder_test)

add_executable(vulkan_transient_pool_test
    "vulkan_transient_pool_test.cpp"
)

target_link_libraries(vulkan_transient_pool_test
    PRIVATE blunder_engine_core vma
)

if(MSVC)
    target_compile_options(vulkan_transient_pool_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(vulkan_transient_pool_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME vulkan_transient_pool_test
         COMMAND vulkan_transient_pool_test)

add_executable(main_render_graph_builder_test
    "main_render_graph_builder_test.cpp"
)

target_link_libraries(main_render_graph_builder_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(main_render_graph_builder_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(main_render_graph_builder_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME main_render_graph_builder_test
         COMMAND main_render_graph_builder_test)

add_executable(render_graph_asset_test
    "render_graph_asset_test.cpp"
)

target_link_libraries(render_graph_asset_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(render_graph_asset_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(render_graph_asset_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME render_graph_asset_test
         COMMAND render_graph_asset_test)

add_executable(frame_graph_node_registry_test
    "frame_graph_node_registry_test.cpp"
)

target_link_libraries(frame_graph_node_registry_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(frame_graph_node_registry_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(frame_graph_node_registry_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME frame_graph_node_registry_test
         COMMAND frame_graph_node_registry_test)

add_executable(render_graph_compiler_hot_reload_test
    "render_graph_compiler_hot_reload_test.cpp"
)

target_link_libraries(render_graph_compiler_hot_reload_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(render_graph_compiler_hot_reload_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(render_graph_compiler_hot_reload_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME render_graph_compiler_hot_reload_test
         COMMAND render_graph_compiler_hot_reload_test)

add_executable(frame_graph_live_snapshot_test
    "frame_graph_live_snapshot_test.cpp"
)

target_link_libraries(frame_graph_live_snapshot_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(frame_graph_live_snapshot_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(frame_graph_live_snapshot_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME frame_graph_live_snapshot_test
         COMMAND frame_graph_live_snapshot_test)

add_executable(render_graph_editor_controller_test
    "render_graph_editor_controller_test.cpp"
)

target_link_libraries(render_graph_editor_controller_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(render_graph_editor_controller_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(render_graph_editor_controller_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME render_graph_editor_controller_test
         COMMAND render_graph_editor_controller_test)

add_executable(vulkan_render_graph_custom_pass_test
    "vulkan_render_graph_custom_pass_test.cpp"
)

target_link_libraries(vulkan_render_graph_custom_pass_test
    PRIVATE blunder_engine_core vma
)

if(MSVC)
    target_compile_options(vulkan_render_graph_custom_pass_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(vulkan_render_graph_custom_pass_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME vulkan_render_graph_custom_pass_test
         COMMAND vulkan_render_graph_custom_pass_test)

add_executable(texture_loader_test
    "texture_loader_test.cpp"
)

target_link_libraries(texture_loader_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(texture_loader_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(texture_loader_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME texture_loader_test
         COMMAND texture_loader_test)

add_executable(mesh_loader_test
    "mesh_loader_test.cpp"
)

target_link_libraries(mesh_loader_test
    PRIVATE blunder_engine_core
)

target_include_directories(mesh_loader_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(mesh_loader_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(mesh_loader_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME mesh_loader_test
         COMMAND mesh_loader_test)

add_executable(scene_render_sync_test
    "scene_render_sync_test.cpp"
)

target_link_libraries(scene_render_sync_test
    PRIVATE blunder_engine_core
)

target_include_directories(scene_render_sync_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_render_sync_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_render_sync_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_render_sync_test
         COMMAND scene_render_sync_test)

add_executable(scene_render_sync_dod_test
    "scene_render_sync_dod_test.cpp"
)

target_link_libraries(scene_render_sync_dod_test
    PRIVATE blunder_engine_core
)

target_include_directories(scene_render_sync_dod_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_render_sync_dod_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_render_sync_dod_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_render_sync_dod_test
         COMMAND scene_render_sync_dod_test)

add_executable(pick_instance_buffer_test
    "pick_instance_buffer_test.cpp"
)

target_link_libraries(pick_instance_buffer_test
    PRIVATE blunder_engine_core
)

target_include_directories(pick_instance_buffer_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(pick_instance_buffer_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(pick_instance_buffer_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME pick_instance_buffer_test
         COMMAND pick_instance_buffer_test)

add_executable(render_soa_draw_picking_test
    "render_soa_draw_picking_test.cpp"
)

target_link_libraries(render_soa_draw_picking_test
    PRIVATE blunder_engine_core
)

target_include_directories(render_soa_draw_picking_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(render_soa_draw_picking_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(render_soa_draw_picking_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME render_soa_draw_picking_test
         COMMAND render_soa_draw_picking_test)

add_executable(scene_render_sync_bench
    "scene_render_sync_bench.cpp"
)

target_link_libraries(scene_render_sync_bench
    PRIVATE blunder_engine_core
)

target_include_directories(scene_render_sync_bench
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_render_sync_bench PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_render_sync_bench
    REUSE_FROM blunder_runtime_pch
)

add_executable(secondary_command_buffer_test
    "secondary_command_buffer_test.cpp"
)

target_link_libraries(secondary_command_buffer_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(secondary_command_buffer_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(secondary_command_buffer_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME secondary_command_buffer_test
         COMMAND secondary_command_buffer_test)

add_executable(timeline_semaphore_test
    "timeline_semaphore_test.cpp"
)

target_link_libraries(timeline_semaphore_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(timeline_semaphore_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(timeline_semaphore_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME timeline_semaphore_test
         COMMAND timeline_semaphore_test)

add_executable(skeleton_modifier_catalog_test
    "skeleton_modifier_catalog_test.cpp"
)

target_link_libraries(skeleton_modifier_catalog_test
    PRIVATE blunder_engine_core
)

target_include_directories(skeleton_modifier_catalog_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(skeleton_modifier_catalog_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(skeleton_modifier_catalog_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME skeleton_modifier_catalog_test
         COMMAND skeleton_modifier_catalog_test)

add_executable(spring_bone_modifier_test
    "spring_bone_modifier_test.cpp"
)

target_link_libraries(spring_bone_modifier_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_include_directories(spring_bone_modifier_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(spring_bone_modifier_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(spring_bone_modifier_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME spring_bone_modifier_test
         COMMAND spring_bone_modifier_test)

add_executable(variant_test
    "variant_test.cpp"
)

target_link_libraries(variant_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(variant_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(variant_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME variant_test
         COMMAND variant_test)

add_executable(object_db_test
    "object_db_test.cpp"
)

target_link_libraries(object_db_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(object_db_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(object_db_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME object_db_test
         COMMAND object_db_test)

add_executable(behaviour_list_test
    "behaviour_list_test.cpp"
)

target_link_libraries(behaviour_list_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(behaviour_list_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(behaviour_list_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME behaviour_list_test
         COMMAND behaviour_list_test)

add_executable(object_behaviour_bag_test
    "object_behaviour_bag_test.cpp"
)

target_link_libraries(object_behaviour_bag_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(object_behaviour_bag_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(object_behaviour_bag_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME object_behaviour_bag_test
         COMMAND object_behaviour_bag_test)

add_executable(behaviour_type_catalog_test
    "behaviour_type_catalog_test.cpp"
)

target_link_libraries(behaviour_type_catalog_test
    PRIVATE blunder_engine_core
)

target_compile_definitions(behaviour_type_catalog_test
    PRIVATE "BEHAVIOUR_CATALOG_FIXTURE=R\"(${CMAKE_CURRENT_SOURCE_DIR}/fixtures/behaviour_catalog_sample.json)\""
)

if(MSVC)
    target_compile_options(behaviour_type_catalog_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(behaviour_type_catalog_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME behaviour_type_catalog_test
         COMMAND behaviour_type_catalog_test)

add_executable(inspector_behaviour_commands_test
    "inspector_behaviour_commands_test.cpp"
)

target_link_libraries(inspector_behaviour_commands_test
    PRIVATE blunder_engine_core
)

target_include_directories(inspector_behaviour_commands_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(inspector_behaviour_commands_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(inspector_behaviour_commands_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME inspector_behaviour_commands_test
         COMMAND inspector_behaviour_commands_test)

add_executable(ptrcall_lifecycle_test
    "ptrcall_lifecycle_test.cpp"
)

target_link_libraries(ptrcall_lifecycle_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(ptrcall_lifecycle_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(ptrcall_lifecycle_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME ptrcall_lifecycle_test
         COMMAND ptrcall_lifecycle_test)

add_executable(message_dispatch_test
    "message_dispatch_test.cpp"
)

target_link_libraries(message_dispatch_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(message_dispatch_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(message_dispatch_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME message_dispatch_test
         COMMAND message_dispatch_test)

add_executable(engine_c_abi_test
    "engine_c_abi_test.cpp"
)

target_link_libraries(engine_c_abi_test
    PRIVATE blunder_engine_core blunder_engine_c
)

if(MSVC)
    target_compile_options(engine_c_abi_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(engine_c_abi_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME engine_c_abi_test
         COMMAND engine_c_abi_test)

# Native ABI fill helpers: process-linked symbols + LoadLibrary SHARED module.
add_executable(native_abi_test
    "native_abi_test.cpp"
)

target_link_libraries(native_abi_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_compile_definitions(native_abi_test
    PRIVATE
        "BLUNDER_ENGINE_C_SHARED_PATH=R\"($<TARGET_FILE:blunder_engine_c>)\""
)

if(MSVC)
    target_compile_options(native_abi_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(native_abi_test
    REUSE_FROM blunder_runtime_pch
)

add_dependencies(native_abi_test blunder_engine_c)

add_test(NAME native_abi_test
         COMMAND native_abi_test)

add_executable(skeleton_modifier_product_c_abi_test
    "skeleton_modifier_product_c_abi_test.cpp"
)

target_link_libraries(skeleton_modifier_product_c_abi_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_include_directories(skeleton_modifier_product_c_abi_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(skeleton_modifier_product_c_abi_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(skeleton_modifier_product_c_abi_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME skeleton_modifier_product_c_abi_test
         COMMAND skeleton_modifier_product_c_abi_test)

add_executable(gameplay_input_test
    "gameplay_input_test.cpp"
    "${CMAKE_SOURCE_DIR}/engine/src/runtime/platform/input/gameplay_input.cpp"
    "${CMAKE_SOURCE_DIR}/engine/src/runtime/core/object/cine_segment_service.cpp"
)

target_include_directories(gameplay_input_test PRIVATE
    "${CMAKE_SOURCE_DIR}/engine/src"
)

add_test(NAME gameplay_input_test COMMAND gameplay_input_test)

# DotNetHost e2e: fixture game + managed Tick via SHARED blunder_engine_c
# (Approach A ??one ObjectDB: create/lifecycle only through the ScriptHost-
# staged C-ABI DLL, loaded via LoadLibrary ??do not link the import lib or a
# second copy next to the test exe).
# Requires .NET 10 SDK/runtime (DOTNET_ROOT) and nethost from the host pack.
add_executable(dotnet_host_test
    "dotnet_host_test.cpp"
)

# blunder_engine_core provides DotNetHost only. Object traffic uses LoadLibrary on
# the staged SHARED blunder_engine_c; RegisterNativeAbi fills from that module
# (Approach A / single-image host). In-process CoreCLR uses registered
# BlunderNativeAbi pointers -- Api does not DllImport SHARED.
target_link_libraries(dotnet_host_test
    PRIVATE blunder_engine_core
)

set(BLUNDER_DOTNET_HOST_GAME_CSPROJ
    "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/dotnet_host_game/DotnetHostGame.csproj")
set(BLUNDER_DOTNET_HOST_GAME_OUT
    "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/dotnet_host_game/bin/$<CONFIG>/net10.0")
set(BLUNDER_DOTNET_HOST_GAME_STAGE
    "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")

target_compile_definitions(dotnet_host_test
    PRIVATE
        "BLUNDER_SCRIPT_HOST_DIR=R\"(${CMAKE_BINARY_DIR}/bin/$<CONFIG>)\""
        "BLUNDER_DOTNET_HOST_GAME_DLL=R\"(${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll)\""
)

if(MSVC)
    target_compile_options(dotnet_host_test PRIVATE /Zc:preprocessor)
endif()

# Do not REUSE_FROM blunder_runtime_pch PCH -- keeps the link graph minimal
# (DotNetHost must not pull Slint/ProjectManager via global_context).

# Build fixture game assembly and stage beside ScriptHost + test exe.
if(NOT BLUNDER_DOTNET_EXE)
    find_program(BLUNDER_DOTNET_EXE NAMES dotnet)
endif()
if(BLUNDER_DOTNET_EXE)
    add_custom_command(TARGET dotnet_host_test PRE_BUILD
        COMMAND "${BLUNDER_DOTNET_EXE}" build "${BLUNDER_DOTNET_HOST_GAME_CSPROJ}"
                -c $<CONFIG> --nologo
        COMMAND ${CMAKE_COMMAND} -E make_directory "${BLUNDER_DOTNET_HOST_GAME_STAGE}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_DOTNET_HOST_GAME_OUT}/DotnetHostGame.dll"
                "${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building DotnetHostGame fixture for dotnet_host_test"
        VERBATIM
    )
endif()

if(BLUNDER_HAS_NETHOST AND WIN32)
    add_custom_command(TARGET dotnet_host_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_NETHOST_DIR}/nethost.dll"
                "$<TARGET_FILE_DIR:dotnet_host_test>/nethost.dll"
        VERBATIM
    )
endif()

if(TARGET blunder_script_host)
    add_dependencies(dotnet_host_test blunder_script_host)
endif()
if(TARGET blunder_api)
    add_dependencies(dotnet_host_test blunder_api)
endif()
add_dependencies(dotnet_host_test blunder_engine_c)

add_test(NAME dotnet_host_test
         COMMAND dotnet_host_test)

# Editor-style single ObjectDB: process ObjectDB + fill_from_process + managed
# Tick. Links blunder_engine_core + blunder_engine_c; does NOT LoadLibrary
# SHARED blunder_engine_c for Object create/Tick.
add_executable(editor_dotnet_host_test
    "editor_dotnet_host_test.cpp"
)

target_link_libraries(editor_dotnet_host_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_compile_definitions(editor_dotnet_host_test
    PRIVATE
        "BLUNDER_SCRIPT_HOST_DIR=R\"(${CMAKE_BINARY_DIR}/bin/$<CONFIG>)\""
        "BLUNDER_DOTNET_HOST_GAME_DLL=R\"(${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll)\""
)

if(MSVC)
    target_compile_options(editor_dotnet_host_test PRIVATE /Zc:preprocessor)
endif()

# Same fixture staging as dotnet_host_test (reuse game csproj / stage paths).
if(BLUNDER_DOTNET_EXE)
    add_custom_command(TARGET editor_dotnet_host_test PRE_BUILD
        COMMAND "${BLUNDER_DOTNET_EXE}" build "${BLUNDER_DOTNET_HOST_GAME_CSPROJ}"
                -c $<CONFIG> --nologo
        COMMAND ${CMAKE_COMMAND} -E make_directory "${BLUNDER_DOTNET_HOST_GAME_STAGE}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_DOTNET_HOST_GAME_OUT}/DotnetHostGame.dll"
                "${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building DotnetHostGame fixture for editor_dotnet_host_test"
        VERBATIM
    )
endif()

if(BLUNDER_HAS_NETHOST AND WIN32)
    add_custom_command(TARGET editor_dotnet_host_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_NETHOST_DIR}/nethost.dll"
                "$<TARGET_FILE_DIR:editor_dotnet_host_test>/nethost.dll"
        VERBATIM
    )
endif()

if(TARGET blunder_script_host)
    add_dependencies(editor_dotnet_host_test blunder_script_host)
endif()
if(TARGET blunder_api)
    add_dependencies(editor_dotnet_host_test blunder_api)
endif()

add_test(NAME editor_dotnet_host_test
         COMMAND editor_dotnet_host_test)

# Cross-Object Message e2e: process ObjectDB + managed OnMessage via C-ABI Send.
add_executable(object_message_dotnet_test
    "object_message_dotnet_test.cpp"
)

target_link_libraries(object_message_dotnet_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_compile_definitions(object_message_dotnet_test
    PRIVATE
        "BLUNDER_SCRIPT_HOST_DIR=R\"(${CMAKE_BINARY_DIR}/bin/$<CONFIG>)\""
        "BLUNDER_DOTNET_HOST_GAME_DLL=R\"(${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll)\""
)

if(MSVC)
    target_compile_options(object_message_dotnet_test PRIVATE /Zc:preprocessor)
endif()

if(BLUNDER_DOTNET_EXE)
    add_custom_command(TARGET object_message_dotnet_test PRE_BUILD
        COMMAND "${BLUNDER_DOTNET_EXE}" build "${BLUNDER_DOTNET_HOST_GAME_CSPROJ}"
                -c $<CONFIG> --nologo
        COMMAND ${CMAKE_COMMAND} -E make_directory "${BLUNDER_DOTNET_HOST_GAME_STAGE}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_DOTNET_HOST_GAME_OUT}/DotnetHostGame.dll"
                "${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building DotnetHostGame fixture for object_message_dotnet_test"
        VERBATIM
    )
endif()

if(BLUNDER_HAS_NETHOST AND WIN32)
    add_custom_command(TARGET object_message_dotnet_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_NETHOST_DIR}/nethost.dll"
                "$<TARGET_FILE_DIR:object_message_dotnet_test>/nethost.dll"
        VERBATIM
    )
endif()

if(TARGET blunder_script_host)
    add_dependencies(object_message_dotnet_test blunder_script_host)
endif()
if(TARGET blunder_api)
    add_dependencies(object_message_dotnet_test blunder_api)
endif()

add_test(NAME object_message_dotnet_test
         COMMAND object_message_dotnet_test)

# Lifecycle exception catch: Tick/OnMessage throw → Error, siblings continue.
add_executable(lifecycle_exception_dotnet_test
    "lifecycle_exception_dotnet_test.cpp"
)

target_link_libraries(lifecycle_exception_dotnet_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_compile_definitions(lifecycle_exception_dotnet_test
    PRIVATE
        "BLUNDER_SCRIPT_HOST_DIR=R\"(${CMAKE_BINARY_DIR}/bin/$<CONFIG>)\""
        "BLUNDER_DOTNET_HOST_GAME_DLL=R\"(${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll)\""
)

if(MSVC)
    target_compile_options(lifecycle_exception_dotnet_test PRIVATE /Zc:preprocessor)
endif()

if(BLUNDER_DOTNET_EXE)
    add_custom_command(TARGET lifecycle_exception_dotnet_test PRE_BUILD
        COMMAND "${BLUNDER_DOTNET_EXE}" build "${BLUNDER_DOTNET_HOST_GAME_CSPROJ}"
                -c $<CONFIG> --nologo
        COMMAND ${CMAKE_COMMAND} -E make_directory "${BLUNDER_DOTNET_HOST_GAME_STAGE}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_DOTNET_HOST_GAME_OUT}/DotnetHostGame.dll"
                "${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building DotnetHostGame fixture for lifecycle_exception_dotnet_test"
        VERBATIM
    )
endif()

if(BLUNDER_HAS_NETHOST AND WIN32)
    add_custom_command(TARGET lifecycle_exception_dotnet_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_NETHOST_DIR}/nethost.dll"
                "$<TARGET_FILE_DIR:lifecycle_exception_dotnet_test>/nethost.dll"
        VERBATIM
    )
endif()

if(TARGET blunder_script_host)
    add_dependencies(lifecycle_exception_dotnet_test blunder_script_host)
endif()
if(TARGET blunder_api)
    add_dependencies(lifecycle_exception_dotnet_test blunder_api)
endif()

add_test(NAME lifecycle_exception_dotnet_test
         COMMAND lifecycle_exception_dotnet_test)

add_executable(behaviour_ondestroy_dotnet_test
    "behaviour_ondestroy_dotnet_test.cpp"
)

target_link_libraries(behaviour_ondestroy_dotnet_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_include_directories(behaviour_ondestroy_dotnet_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_compile_definitions(behaviour_ondestroy_dotnet_test
    PRIVATE
        "BLUNDER_SCRIPT_HOST_DIR=R\"(${CMAKE_BINARY_DIR}/bin/$<CONFIG>)\""
        "BLUNDER_DOTNET_HOST_GAME_DLL=R\"(${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll)\""
)

if(MSVC)
    target_compile_options(behaviour_ondestroy_dotnet_test PRIVATE /Zc:preprocessor)
endif()

if(BLUNDER_DOTNET_EXE)
    add_custom_command(TARGET behaviour_ondestroy_dotnet_test PRE_BUILD
        COMMAND "${BLUNDER_DOTNET_EXE}" build "${BLUNDER_DOTNET_HOST_GAME_CSPROJ}"
                -c $<CONFIG> --nologo
        COMMAND ${CMAKE_COMMAND} -E make_directory "${BLUNDER_DOTNET_HOST_GAME_STAGE}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_DOTNET_HOST_GAME_OUT}/DotnetHostGame.dll"
                "${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building DotnetHostGame fixture for behaviour_ondestroy_dotnet_test"
        VERBATIM
    )
endif()

if(BLUNDER_HAS_NETHOST AND WIN32)
    add_custom_command(TARGET behaviour_ondestroy_dotnet_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_NETHOST_DIR}/nethost.dll"
                "$<TARGET_FILE_DIR:behaviour_ondestroy_dotnet_test>/nethost.dll"
        VERBATIM
    )
endif()

if(TARGET blunder_script_host)
    add_dependencies(behaviour_ondestroy_dotnet_test blunder_script_host)
endif()
if(TARGET blunder_api)
    add_dependencies(behaviour_ondestroy_dotnet_test blunder_api)
endif()

add_test(NAME behaviour_ondestroy_dotnet_test
         COMMAND behaviour_ondestroy_dotnet_test)

add_executable(editor_history_test
    "editor_history_test.cpp"
)

target_link_libraries(editor_history_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(editor_history_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(editor_history_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME editor_history_test
         COMMAND editor_history_test)

add_executable(mesh_material_override_test
    "mesh_material_override_test.cpp"
)

target_link_libraries(mesh_material_override_test
    PRIVATE blunder_engine_core
)

target_include_directories(mesh_material_override_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(mesh_material_override_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(mesh_material_override_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME mesh_material_override_test
         COMMAND mesh_material_override_test)

add_executable(gltf_color0_import_test
    "gltf_color0_import_test.cpp"
)

target_link_libraries(gltf_color0_import_test
    PRIVATE blunder_engine_core
)

target_include_directories(gltf_color0_import_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(gltf_color0_import_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(gltf_color0_import_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME gltf_color0_import_test
         COMMAND gltf_color0_import_test)

add_executable(gltf_material_extras_test
    "gltf_material_extras_test.cpp"
)

target_link_libraries(gltf_material_extras_test
    PRIVATE blunder_engine_core
)

target_include_directories(gltf_material_extras_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(gltf_material_extras_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(gltf_material_extras_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME gltf_material_extras_test
         COMMAND gltf_material_extras_test)

add_executable(scene_soft_delete_test
    "scene_soft_delete_test.cpp"
)

target_link_libraries(scene_soft_delete_test
    PRIVATE blunder_engine_core
)

target_include_directories(scene_soft_delete_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_soft_delete_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_soft_delete_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_soft_delete_test
         COMMAND scene_soft_delete_test)

add_executable(editor_commands_test
    "editor_commands_test.cpp"
)

target_link_libraries(editor_commands_test
    PRIVATE blunder_engine_core
)

target_include_directories(editor_commands_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(editor_commands_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(editor_commands_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME editor_commands_test
         COMMAND editor_commands_test)

add_executable(authorship_contract_test
    "authorship_contract_test.cpp"
)

target_link_libraries(authorship_contract_test
    PRIVATE blunder_engine_core
)

target_include_directories(authorship_contract_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(authorship_contract_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(authorship_contract_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME authorship_contract_test
         COMMAND authorship_contract_test)

add_executable(host_observation_test
    "host_observation_test.cpp"
)

target_link_libraries(host_observation_test
    PRIVATE blunder_engine_core
)

target_include_directories(host_observation_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(host_observation_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(host_observation_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME host_observation_test
         COMMAND host_observation_test)

add_executable(headless_host_test
    "headless_host_test.cpp"
)

target_link_libraries(headless_host_test
    PRIVATE blunder_engine_core
)

target_include_directories(headless_host_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(headless_host_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(headless_host_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME headless_host_test
         COMMAND headless_host_test)

add_executable(hierarchy_create_test
    "hierarchy_create_test.cpp"
)

target_link_libraries(hierarchy_create_test
    PRIVATE blunder_engine_core
)

target_include_directories(hierarchy_create_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(hierarchy_create_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(hierarchy_create_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME hierarchy_create_test
         COMMAND hierarchy_create_test)

add_executable(object_active_test
    "object_active_test.cpp"
)

target_link_libraries(object_active_test
    PRIVATE blunder_engine_core
)

target_include_directories(object_active_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(object_active_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(object_active_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME object_active_test
         COMMAND object_active_test)

add_executable(shader_resource_layout_test
    "shader_resource_layout_test.cpp"
)

target_link_libraries(shader_resource_layout_test
    PRIVATE blunder_engine_core
)

target_include_directories(shader_resource_layout_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(shader_resource_layout_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(shader_resource_layout_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME shader_resource_layout_test
         COMMAND shader_resource_layout_test
         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

blunder_copy_runtime_dlls(shader_resource_layout_test)

add_executable(bindless_texture_table_test
    "bindless_texture_table_test.cpp"
)

target_link_libraries(bindless_texture_table_test
    PRIVATE blunder_engine_core
)

target_include_directories(bindless_texture_table_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(bindless_texture_table_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(bindless_texture_table_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME bindless_texture_table_test
         COMMAND bindless_texture_table_test)

blunder_copy_runtime_dlls(bindless_texture_table_test)

add_executable(engine_gpu_cache_test
    "engine_gpu_cache_test.cpp"
)

target_link_libraries(engine_gpu_cache_test
    PRIVATE blunder_engine_core
)

target_include_directories(engine_gpu_cache_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(engine_gpu_cache_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(engine_gpu_cache_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME engine_gpu_cache_test
         COMMAND engine_gpu_cache_test
         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

blunder_copy_runtime_dlls(engine_gpu_cache_test)

add_executable(headless_camera_math_test
    "headless_camera_math_test.cpp"
)

target_link_libraries(headless_camera_math_test
    PRIVATE blunder_engine_core
)

target_include_directories(headless_camera_math_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(headless_camera_math_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(headless_camera_math_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME headless_camera_math_test
         COMMAND headless_camera_math_test)

blunder_copy_runtime_dlls(headless_camera_math_test)
if(BLUNDER_HAS_NETHOST AND WIN32)
    add_custom_command(TARGET headless_camera_math_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_NETHOST_DIR}/nethost.dll"
                "$<TARGET_FILE_DIR:headless_camera_math_test>/nethost.dll"
        VERBATIM
    )
endif()

add_executable(editor_camera_fly_test
    "editor_camera_fly_test.cpp"
)

target_link_libraries(editor_camera_fly_test
    PRIVATE engine_editor_core
    PRIVATE blunder_engine_core
)

target_include_directories(editor_camera_fly_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(editor_camera_fly_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(editor_camera_fly_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME editor_camera_fly_test
         COMMAND editor_camera_fly_test)

add_executable(selection_focus_bounds_test
    "selection_focus_bounds_test.cpp"
)

target_link_libraries(selection_focus_bounds_test
    PRIVATE blunder_engine_core
)

target_include_directories(selection_focus_bounds_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(selection_focus_bounds_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(selection_focus_bounds_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME selection_focus_bounds_test
         COMMAND selection_focus_bounds_test)

add_executable(hierarchy_row_icons_test
    "hierarchy_row_icons_test.cpp"
)

target_link_libraries(hierarchy_row_icons_test
    PRIVATE blunder_engine_core
)

target_include_directories(hierarchy_row_icons_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(hierarchy_row_icons_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(hierarchy_row_icons_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME hierarchy_row_icons_test
         COMMAND hierarchy_row_icons_test)


add_executable(project_create_test
    "project_create_test.cpp"
)

target_link_libraries(project_create_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(project_create_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(project_create_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME project_create_test
         COMMAND project_create_test)

add_executable(active_scene_display_test
    "active_scene_display_test.cpp"
)

target_link_libraries(active_scene_display_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(active_scene_display_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(active_scene_display_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME active_scene_display_test
         COMMAND active_scene_display_test)

add_executable(startup_cover_test
    "startup_cover_test.cpp"
)

target_link_libraries(startup_cover_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(startup_cover_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(startup_cover_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME startup_cover_test
         COMMAND startup_cover_test)

add_executable(engine_open_progress_test
    "engine_open_progress_test.cpp"
)

target_link_libraries(engine_open_progress_test
    PRIVATE blunder_engine_core
)

target_include_directories(engine_open_progress_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(engine_open_progress_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(engine_open_progress_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME engine_open_progress_test
         COMMAND engine_open_progress_test)

add_executable(player_launch_test
    "player_launch_test.cpp"
    "../runtime/project/player_launch.cpp"
)

target_include_directories(player_launch_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(player_launch_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME player_launch_test
         COMMAND player_launch_test)

add_executable(input_replay_test
    "input_replay_test.cpp"
    "../runtime/project/input_replay.cpp"
)

target_include_directories(input_replay_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(input_replay_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME input_replay_test
         COMMAND input_replay_test)

add_executable(editor_launch_test
    "editor_launch_test.cpp"
)

target_link_libraries(editor_launch_test
    PRIVATE blunder_engine_core
)

target_include_directories(editor_launch_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(editor_launch_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(editor_launch_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME editor_launch_test
         COMMAND editor_launch_test)

add_executable(mcp_listen_test
    "mcp_listen_test.cpp"
)

target_link_libraries(mcp_listen_test
    PRIVATE engine_editor_core
    PRIVATE blunder_engine_core
)

target_include_directories(mcp_listen_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(mcp_listen_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(mcp_listen_test
  REUSE_FROM blunder_runtime_pch
)

add_test(NAME mcp_listen_test
         COMMAND mcp_listen_test)

add_executable(machine_adapter_test
    "machine_adapter_test.cpp"
)

target_link_libraries(machine_adapter_test
    PRIVATE engine_editor_core
    PRIVATE blunder_engine_core
)

target_include_directories(machine_adapter_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(machine_adapter_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(machine_adapter_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME machine_adapter_test
         COMMAND machine_adapter_test)

add_executable(play_pause_tick_gate_test
    "play_pause_tick_gate_test.cpp"
)

target_link_libraries(play_pause_tick_gate_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(play_pause_tick_gate_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(play_pause_tick_gate_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME play_pause_tick_gate_test
         COMMAND play_pause_tick_gate_test)

add_executable(editor_overlay_policy_test
    "editor_overlay_policy_test.cpp"
)

target_include_directories(editor_overlay_policy_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(editor_overlay_policy_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME editor_overlay_policy_test
         COMMAND editor_overlay_policy_test)

add_executable(player_authorship_input_test
    "player_authorship_input_test.cpp"
)

target_include_directories(player_authorship_input_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(player_authorship_input_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME player_authorship_input_test
         COMMAND player_authorship_input_test)

add_executable(camera_gizmo_geometry_test
    "camera_gizmo_geometry_test.cpp"
)

target_include_directories(camera_gizmo_geometry_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_link_libraries(camera_gizmo_geometry_test
    PRIVATE glm::glm-header-only
)

if(MSVC)
    target_compile_options(camera_gizmo_geometry_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME camera_gizmo_geometry_test
         COMMAND camera_gizmo_geometry_test)

add_executable(camera_gizmo_hit_test_test
    "camera_gizmo_hit_test_test.cpp"
)

target_include_directories(camera_gizmo_hit_test_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_link_libraries(camera_gizmo_hit_test_test
    PRIVATE glm::glm-header-only
)

if(MSVC)
    target_compile_options(camera_gizmo_hit_test_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME camera_gizmo_hit_test_test
         COMMAND camera_gizmo_hit_test_test)

add_executable(light_gizmo_geometry_test
    "light_gizmo_geometry_test.cpp"
)

target_include_directories(light_gizmo_geometry_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_link_libraries(light_gizmo_geometry_test
    PRIVATE glm::glm-header-only
)

if(MSVC)
    target_compile_options(light_gizmo_geometry_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME light_gizmo_geometry_test
         COMMAND light_gizmo_geometry_test)

add_executable(collision_gizmo_geometry_test
    "collision_gizmo_geometry_test.cpp"
)

target_include_directories(collision_gizmo_geometry_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_link_libraries(collision_gizmo_geometry_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(collision_gizmo_geometry_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(collision_gizmo_geometry_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME collision_gizmo_geometry_test
         COMMAND collision_gizmo_geometry_test)

add_executable(gizmo_line_batch_test
    "gizmo_line_batch_test.cpp"
)

target_include_directories(gizmo_line_batch_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_link_libraries(gizmo_line_batch_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(gizmo_line_batch_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(gizmo_line_batch_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME gizmo_line_batch_test
         COMMAND gizmo_line_batch_test)

add_executable(debug_draw_test
    "debug_draw_test.cpp"
)

target_include_directories(debug_draw_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_link_libraries(debug_draw_test
    PRIVATE blunder_engine_core blunder_engine_c
)

if(MSVC)
    target_compile_options(debug_draw_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(debug_draw_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME debug_draw_test
         COMMAND debug_draw_test)

add_executable(light_gizmo_hit_test_test
    "light_gizmo_hit_test_test.cpp"
)

target_include_directories(light_gizmo_hit_test_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_link_libraries(light_gizmo_hit_test_test
    PRIVATE glm::glm-header-only
)

if(MSVC)
    target_compile_options(light_gizmo_hit_test_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME light_gizmo_hit_test_test
         COMMAND light_gizmo_hit_test_test)

add_executable(light_eval_test
    "light_eval_test.cpp"
)

target_link_libraries(light_eval_test
    PRIVATE blunder_engine_core
)

target_include_directories(light_eval_test
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
        "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(light_eval_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(light_eval_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME light_eval_test
         COMMAND light_eval_test)

add_executable(inspector_light_viewport_notify_test
    "inspector_light_viewport_notify_test.cpp"
)

target_link_libraries(inspector_light_viewport_notify_test
    PRIVATE blunder_engine_core
)

target_include_directories(inspector_light_viewport_notify_test
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
        "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(inspector_light_viewport_notify_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(inspector_light_viewport_notify_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME inspector_light_viewport_notify_test
         COMMAND inspector_light_viewport_notify_test)

add_executable(camera_gizmo_math_test
    "camera_gizmo_math_test.cpp"
)

target_include_directories(camera_gizmo_math_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_link_libraries(camera_gizmo_math_test
    PRIVATE glm::glm-header-only
)

if(MSVC)
    target_compile_options(camera_gizmo_math_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME camera_gizmo_math_test
         COMMAND camera_gizmo_math_test)

add_executable(play_camera_resolve_test
    "play_camera_resolve_test.cpp"
)

target_include_directories(play_camera_resolve_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_link_libraries(play_camera_resolve_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(play_camera_resolve_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(play_camera_resolve_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME play_camera_resolve_test
         COMMAND play_camera_resolve_test)

add_executable(january_world_look_test
    "january_world_look_test.cpp"
)

target_include_directories(january_world_look_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_link_libraries(january_world_look_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(january_world_look_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(january_world_look_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME january_world_look_test
         COMMAND january_world_look_test)


add_executable(audio_system_test
    "audio_system_test.cpp"
)

target_include_directories(audio_system_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_link_libraries(audio_system_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(audio_system_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(audio_system_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME audio_system_test
         COMMAND audio_system_test)

add_executable(terrain_speed_test
    "terrain_speed_test.cpp"
)

target_include_directories(terrain_speed_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_link_libraries(terrain_speed_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(terrain_speed_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(terrain_speed_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME terrain_speed_test
         COMMAND terrain_speed_test)

add_executable(align_camera_target_test
    "align_camera_target_test.cpp"
)

target_include_directories(align_camera_target_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_link_libraries(align_camera_target_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(align_camera_target_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(align_camera_target_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME align_camera_target_test
         COMMAND align_camera_target_test)

add_executable(camera_preview_resolve_test
    "camera_preview_resolve_test.cpp"
)

target_include_directories(camera_preview_resolve_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_link_libraries(camera_preview_resolve_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(camera_preview_resolve_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(camera_preview_resolve_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME camera_preview_resolve_test
         COMMAND camera_preview_resolve_test)

add_executable(camera_preview_rt_size_test
    "camera_preview_rt_size_test.cpp"
)

target_include_directories(camera_preview_rt_size_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(camera_preview_rt_size_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME camera_preview_rt_size_test
         COMMAND camera_preview_rt_size_test)

add_executable(camera_preview_pacing_test
    "camera_preview_pacing_test.cpp"
)

target_compile_definitions(camera_preview_pacing_test
    PRIVATE "BLUNDER_REPO_ROOT=R\"(${CMAKE_SOURCE_DIR})\""
)

if(MSVC)
    target_compile_options(camera_preview_pacing_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME camera_preview_pacing_test
         COMMAND camera_preview_pacing_test)

add_executable(mesh_preview_render_test
    "mesh_preview_render_test.cpp"
)

target_link_libraries(mesh_preview_render_test
    PRIVATE blunder_engine_core
)

target_include_directories(mesh_preview_render_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(mesh_preview_render_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(mesh_preview_render_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME mesh_preview_render_test
         COMMAND mesh_preview_render_test)

add_executable(thumbnail_generator_test
    "thumbnail_generator_test.cpp"
)

target_link_libraries(thumbnail_generator_test
    PRIVATE blunder_engine_core
)

target_include_directories(thumbnail_generator_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(thumbnail_generator_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(thumbnail_generator_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME thumbnail_generator_test
         COMMAND thumbnail_generator_test)

add_executable(scene_thumbnail_fingerprint_test
    "scene_thumbnail_fingerprint_test.cpp"
)

target_link_libraries(scene_thumbnail_fingerprint_test
    PRIVATE blunder_engine_core
)

target_include_directories(scene_thumbnail_fingerprint_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(scene_thumbnail_fingerprint_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_thumbnail_fingerprint_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_thumbnail_fingerprint_test
         COMMAND scene_thumbnail_fingerprint_test)


add_executable(thumbnail_generation_queue_test
    "thumbnail_generation_queue_test.cpp"
)

target_link_libraries(thumbnail_generation_queue_test
    PRIVATE blunder_engine_core
)

target_include_directories(thumbnail_generation_queue_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(thumbnail_generation_queue_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(thumbnail_generation_queue_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME thumbnail_generation_queue_test
         COMMAND thumbnail_generation_queue_test)

add_executable(console_ring_test
    "console_ring_test.cpp"
    "../runtime/core/log/console_ring.cpp"
)

target_include_directories(console_ring_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(console_ring_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME console_ring_test
         COMMAND console_ring_test)

add_executable(play_ipc_test
    "play_ipc_test.cpp"
    "../runtime/project/play_ipc.cpp"
)

target_include_directories(play_ipc_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(WIN32)
    target_link_libraries(play_ipc_test PRIVATE ws2_32)
endif()

if(MSVC)
    target_compile_options(play_ipc_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME play_ipc_test
         COMMAND play_ipc_test)

add_executable(play_session_controller_test
    "play_session_controller_test.cpp"
)

target_link_libraries(play_session_controller_test
    PRIVATE blunder_engine_core
)

target_include_directories(play_session_controller_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_precompile_headers(play_session_controller_test REUSE_FROM blunder_runtime_pch)
endif()

if(WIN32)
    target_link_libraries(play_session_controller_test PRIVATE ws2_32)
endif()

if(MSVC)
    target_compile_options(play_session_controller_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME play_session_controller_test
         COMMAND play_session_controller_test)

add_executable(play_preflight_test
    "play_preflight_test.cpp"
)

target_link_libraries(play_preflight_test
    PRIVATE blunder_engine_core
)

target_include_directories(play_preflight_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_precompile_headers(play_preflight_test REUSE_FROM blunder_runtime_pch)
endif()

if(WIN32)
    target_link_libraries(play_preflight_test PRIVATE ws2_32)
endif()

if(MSVC)
    target_compile_options(play_preflight_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME play_preflight_test
         COMMAND play_preflight_test)

add_executable(dock_tab_activation_test
    "dock_tab_activation_test.cpp"
)

target_link_libraries(dock_tab_activation_test
    PRIVATE blunder_engine_core
)

target_include_directories(dock_tab_activation_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_compile_definitions(dock_tab_activation_test
    PRIVATE "BLUNDER_REPO_ROOT=R\"(${CMAKE_SOURCE_DIR})\""
)

if(MSVC)
    target_compile_options(dock_tab_activation_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dock_tab_activation_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME dock_tab_activation_test
         COMMAND dock_tab_activation_test)

add_executable(editor_session_restore_test
    "editor_session_restore_test.cpp"
)

target_link_libraries(editor_session_restore_test
    PRIVATE blunder_engine_core
)

target_compile_definitions(editor_session_restore_test
    PRIVATE "BLUNDER_REPO_ROOT=R\"(${CMAKE_SOURCE_DIR})\""
)

target_include_directories(editor_session_restore_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(editor_session_restore_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(editor_session_restore_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME editor_session_restore_test
         COMMAND editor_session_restore_test)

add_executable(godot_editor_icons_test
    "godot_editor_icons_test.cpp"
)

target_compile_definitions(godot_editor_icons_test
    PRIVATE "BLUNDER_REPO_ROOT=R\"(${CMAKE_SOURCE_DIR})\""
)

if(MSVC)
    target_compile_options(godot_editor_icons_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME godot_editor_icons_test
         COMMAND godot_editor_icons_test)

add_executable(content_browser_test
    "content_browser_test.cpp"
)

target_link_libraries(content_browser_test
    PRIVATE blunder_engine_core
)

target_include_directories(content_browser_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/efsw/include"
)
if(TARGET efsw)
    target_compile_definitions(content_browser_test PRIVATE BLUNDER_HAS_EFSW=1)
endif()

if(MSVC)
    target_compile_options(content_browser_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(content_browser_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME content_browser_test
         COMMAND content_browser_test)

add_executable(external_editor_test
    "external_editor_test.cpp"
)

target_link_libraries(external_editor_test
    PRIVATE blunder_engine_core
)

target_include_directories(external_editor_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(external_editor_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(external_editor_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME external_editor_test
         COMMAND external_editor_test)

add_executable(asset_yaml_test
    "asset_yaml_test.cpp"
)

target_link_libraries(asset_yaml_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(asset_yaml_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(asset_yaml_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME asset_yaml_test
         COMMAND asset_yaml_test)

add_executable(asset_registry_test
    "asset_registry_test.cpp"
)

target_link_libraries(asset_registry_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(asset_registry_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(asset_registry_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME asset_registry_test
         COMMAND asset_registry_test)

add_executable(scene_serializer_test
    "scene_serializer_test.cpp"
)

target_link_libraries(scene_serializer_test
    PRIVATE blunder_engine_core
)

target_include_directories(scene_serializer_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_serializer_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_serializer_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_serializer_test
         COMMAND scene_serializer_test)

add_executable(scene_index_test
    "scene_index_test.cpp"
)

target_link_libraries(scene_index_test
    PRIVATE blunder_engine_core
)

target_include_directories(scene_index_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_index_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_index_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_index_test
         COMMAND scene_index_test)

add_executable(scene_behaviour_instantiate_test
    "scene_behaviour_instantiate_test.cpp"
)

target_link_libraries(scene_behaviour_instantiate_test
    PRIVATE blunder_engine_core
)
add_dependencies(scene_behaviour_instantiate_test blunder_engine_c)

target_include_directories(scene_behaviour_instantiate_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_behaviour_instantiate_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_behaviour_instantiate_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_behaviour_instantiate_test
         COMMAND scene_behaviour_instantiate_test)

add_executable(scene_behaviour_export_test
    "scene_behaviour_export_test.cpp"
)

target_link_libraries(scene_behaviour_export_test
    PRIVATE blunder_engine_core
)

target_include_directories(scene_behaviour_export_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_behaviour_export_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_behaviour_export_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_behaviour_export_test
         COMMAND scene_behaviour_export_test)

add_executable(inspector_animation_player_clip_map_test
    "inspector_animation_player_clip_map_test.cpp"
)

target_link_libraries(inspector_animation_player_clip_map_test
    PRIVATE blunder_engine_core
)

target_include_directories(inspector_animation_player_clip_map_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(inspector_animation_player_clip_map_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(inspector_animation_player_clip_map_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME inspector_animation_player_clip_map_test
         COMMAND inspector_animation_player_clip_map_test)

add_executable(skeleton_hydration_test
    "skeleton_hydration_test.cpp"
)

target_link_libraries(skeleton_hydration_test
    PRIVATE blunder_engine_core
)

target_include_directories(skeleton_hydration_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(skeleton_hydration_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(skeleton_hydration_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME skeleton_hydration_test
         COMMAND skeleton_hydration_test)

add_executable(inspector_add_menu_commands_test
    "inspector_add_menu_commands_test.cpp"
)

target_link_libraries(inspector_add_menu_commands_test
    PRIVATE blunder_engine_core
)

target_include_directories(inspector_add_menu_commands_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(inspector_add_menu_commands_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(inspector_add_menu_commands_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME inspector_add_menu_commands_test
         COMMAND inspector_add_menu_commands_test)

# Scene instantiate + mountSceneBehaviours with process ObjectDB / ProbeBehaviour.
add_executable(scene_behaviour_mount_test
    "scene_behaviour_mount_test.cpp"
)

target_link_libraries(scene_behaviour_mount_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_include_directories(scene_behaviour_mount_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_compile_definitions(scene_behaviour_mount_test
    PRIVATE
        "BLUNDER_SCRIPT_HOST_DIR=R\"(${CMAKE_BINARY_DIR}/bin/$<CONFIG>)\""
        "BLUNDER_DOTNET_HOST_GAME_DLL=R\"(${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll)\""
)

if(MSVC)
    target_compile_options(scene_behaviour_mount_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_behaviour_mount_test
    REUSE_FROM blunder_runtime_pch
)

if(BLUNDER_DOTNET_EXE)
    add_custom_command(TARGET scene_behaviour_mount_test PRE_BUILD
        COMMAND "${BLUNDER_DOTNET_EXE}" build "${BLUNDER_DOTNET_HOST_GAME_CSPROJ}"
                -c $<CONFIG> --nologo
        COMMAND ${CMAKE_COMMAND} -E make_directory "${BLUNDER_DOTNET_HOST_GAME_STAGE}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_DOTNET_HOST_GAME_OUT}/DotnetHostGame.dll"
                "${BLUNDER_DOTNET_HOST_GAME_STAGE}/DotnetHostGame.dll"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building DotnetHostGame fixture for scene_behaviour_mount_test"
        VERBATIM
    )
endif()

if(BLUNDER_HAS_NETHOST AND WIN32)
    add_custom_command(TARGET scene_behaviour_mount_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_NETHOST_DIR}/nethost.dll"
                "$<TARGET_FILE_DIR:scene_behaviour_mount_test>/nethost.dll"
        VERBATIM
    )
endif()

if(TARGET blunder_script_host)
    add_dependencies(scene_behaviour_mount_test blunder_script_host)
endif()
if(TARGET blunder_api)
    add_dependencies(scene_behaviour_mount_test blunder_api)
endif()

add_test(NAME scene_behaviour_mount_test
         COMMAND scene_behaviour_mount_test)

# End-to-end true in-process C# script hot reload (collectible ALC + PDB +
# non-locking overwrite + snapshot/remount + failure recovery + peer isolation).
add_executable(dotnet_hot_reload_test
    "dotnet_hot_reload_test.cpp"
)

target_link_libraries(dotnet_hot_reload_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_include_directories(dotnet_hot_reload_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_compile_definitions(dotnet_hot_reload_test
    PRIVATE
        "BLUNDER_SCRIPT_HOST_DIR=R\"(${CMAKE_BINARY_DIR}/bin/$<CONFIG>)\""
)

if(MSVC)
    target_compile_options(dotnet_hot_reload_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dotnet_hot_reload_test
    REUSE_FROM blunder_runtime_pch
)

if(BLUNDER_HAS_NETHOST AND WIN32)
    add_custom_command(TARGET dotnet_hot_reload_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_NETHOST_DIR}/nethost.dll"
                "$<TARGET_FILE_DIR:dotnet_hot_reload_test>/nethost.dll"
        VERBATIM
    )
endif()

if(TARGET blunder_script_host)
    add_dependencies(dotnet_hot_reload_test blunder_script_host)
endif()
if(TARGET blunder_api)
    add_dependencies(dotnet_hot_reload_test blunder_api)
endif()

add_test(NAME dotnet_hot_reload_test
         COMMAND dotnet_hot_reload_test)

add_executable(asset_manager_guid_test
    "asset_manager_guid_test.cpp"
)

target_link_libraries(asset_manager_guid_test
    PRIVATE blunder_engine_core
)

target_include_directories(asset_manager_guid_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(asset_manager_guid_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(asset_manager_guid_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME asset_manager_guid_test
         COMMAND asset_manager_guid_test)

add_executable(asset_compiler_freshness_test
    "asset_compiler_freshness_test.cpp"
)

target_link_libraries(asset_compiler_freshness_test
    PRIVATE blunder_engine_core
)

target_include_directories(asset_compiler_freshness_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(asset_compiler_freshness_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(asset_compiler_freshness_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME asset_compiler_freshness_test
         COMMAND asset_compiler_freshness_test)

add_executable(asset_manager_fast_path_test
    "asset_manager_fast_path_test.cpp"
)

target_link_libraries(asset_manager_fast_path_test
    PRIVATE blunder_engine_core
)

target_include_directories(asset_manager_fast_path_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(asset_manager_fast_path_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(asset_manager_fast_path_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME asset_manager_fast_path_test
         COMMAND asset_manager_fast_path_test)

add_executable(asset_dependency_graph_test
    "asset_dependency_graph_test.cpp"
)

target_link_libraries(asset_dependency_graph_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(asset_dependency_graph_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(asset_dependency_graph_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME asset_dependency_graph_test
         COMMAND asset_dependency_graph_test)

add_executable(asset_compiler_invalidate_test
    "asset_compiler_invalidate_test.cpp"
)

target_link_libraries(asset_compiler_invalidate_test
    PRIVATE blunder_engine_core
)

target_include_directories(asset_compiler_invalidate_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(asset_compiler_invalidate_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(asset_compiler_invalidate_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME asset_compiler_invalidate_test
         COMMAND asset_compiler_invalidate_test)

add_executable(asset_watch_path_test
    "asset_watch_path_test.cpp"
)

target_link_libraries(asset_watch_path_test
    PRIVATE blunder_engine_core
)

target_include_directories(asset_watch_path_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(asset_watch_path_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(asset_watch_path_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME asset_watch_path_test
         COMMAND asset_watch_path_test)

add_executable(asset_import_test
    "asset_import_test.cpp"
)

target_link_libraries(asset_import_test
    PRIVATE blunder_engine_core
)

target_include_directories(asset_import_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(asset_import_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(asset_import_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME asset_import_test
         COMMAND asset_import_test)

add_executable(asset_pipeline_smoke_test
    "asset_pipeline_smoke_test.cpp"
)

target_link_libraries(asset_pipeline_smoke_test
    PRIVATE blunder_engine_core
)

target_include_directories(asset_pipeline_smoke_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(asset_pipeline_smoke_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(asset_pipeline_smoke_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME asset_pipeline_smoke_test
         COMMAND asset_pipeline_smoke_test)

add_executable(skeleton_test
    "skeleton_test.cpp"
)

target_link_libraries(skeleton_test
    PRIVATE blunder_engine_core
)

target_include_directories(skeleton_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(skeleton_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(skeleton_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME skeleton_test
         COMMAND skeleton_test)

add_executable(cpu_skinning_test
    "cpu_skinning_test.cpp"
)

target_link_libraries(cpu_skinning_test
    PRIVATE blunder_engine_core
)

target_include_directories(cpu_skinning_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(cpu_skinning_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(cpu_skinning_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME cpu_skinning_test
         COMMAND cpu_skinning_test)

add_executable(mesh_skin_cook_test
    "mesh_skin_cook_test.cpp"
)

target_link_libraries(mesh_skin_cook_test
    PRIVATE blunder_engine_core
)

target_include_directories(mesh_skin_cook_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_compile_definitions(mesh_skin_cook_test
    PRIVATE "BLUNDER_REPO_ROOT=R\"(${CMAKE_SOURCE_DIR})\""
)

if(MSVC)
    target_compile_options(mesh_skin_cook_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(mesh_skin_cook_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME mesh_skin_cook_test
         COMMAND mesh_skin_cook_test)

add_executable(meshlet_cook_test
    "meshlet_cook_test.cpp"
)

target_link_libraries(meshlet_cook_test
    PRIVATE blunder_engine_core
)

target_include_directories(meshlet_cook_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(meshlet_cook_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(meshlet_cook_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME meshlet_cook_test
         COMMAND meshlet_cook_test)

add_executable(meshlet_cull_test
    "meshlet_cull_test.cpp"
)

target_link_libraries(meshlet_cull_test
    PRIVATE blunder_engine_core
)

target_include_directories(meshlet_cull_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(meshlet_cull_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(meshlet_cull_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME meshlet_cull_test
         COMMAND meshlet_cull_test)

add_executable(mesh_shader_shadow_test
    "mesh_shader_shadow_test.cpp"
)

target_link_libraries(mesh_shader_shadow_test
    PRIVATE blunder_engine_core
)

target_include_directories(mesh_shader_shadow_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(mesh_shader_shadow_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(mesh_shader_shadow_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME mesh_shader_shadow_test
         COMMAND mesh_shader_shadow_test)

add_executable(froxel_grid_test
    "froxel_grid_test.cpp"
)

target_link_libraries(froxel_grid_test
    PRIVATE blunder_engine_core
)

target_include_directories(froxel_grid_test
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
        "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(froxel_grid_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(froxel_grid_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME froxel_grid_test
         COMMAND froxel_grid_test)

add_executable(vrs_rate_test
    "vrs_rate_test.cpp"
)

target_link_libraries(vrs_rate_test
    PRIVATE blunder_engine_core
)

target_include_directories(vrs_rate_test
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
        "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(vrs_rate_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(vrs_rate_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME vrs_rate_test
         COMMAND vrs_rate_test)

add_executable(volumetric_fog_math_test
    "volumetric_fog_math_test.cpp"
)

target_link_libraries(volumetric_fog_math_test
    PRIVATE blunder_engine_core
)

target_include_directories(volumetric_fog_math_test
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
        "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(volumetric_fog_math_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(volumetric_fog_math_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME volumetric_fog_math_test
         COMMAND volumetric_fog_math_test
         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

blunder_copy_runtime_dlls(volumetric_fog_math_test)

add_executable(gpu_skinning_test
    "gpu_skinning_test.cpp"
)

target_link_libraries(gpu_skinning_test
    PRIVATE blunder_engine_core
    PRIVATE cgltf
)

target_include_directories(gpu_skinning_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(gpu_skinning_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(gpu_skinning_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME gpu_skinning_test
         COMMAND gpu_skinning_test)

add_executable(skinning_pose_parity_test
    "skinning_pose_parity_test.cpp"
)

target_link_libraries(skinning_pose_parity_test
    PRIVATE blunder_engine_core
)

target_include_directories(skinning_pose_parity_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(skinning_pose_parity_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(skinning_pose_parity_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME skinning_pose_parity_test
         COMMAND skinning_pose_parity_test)

add_executable(animation_player_test
    "animation_player_test.cpp"
)

target_link_libraries(animation_player_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_player_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_player_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_player_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_player_test
         COMMAND animation_player_test)

add_executable(animation_pipeline_test
    "animation_pipeline_test.cpp"
)

target_link_libraries(animation_pipeline_test
    PRIVATE blunder_engine_core
    PRIVATE cgltf
)

target_include_directories(animation_pipeline_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(animation_pipeline_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_pipeline_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_pipeline_test
         COMMAND animation_pipeline_test)

add_executable(animation_tree_test
    "animation_tree_test.cpp"
)

target_link_libraries(animation_tree_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_tree_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_tree_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_tree_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_tree_test
         COMMAND animation_tree_test)

add_executable(animation_tree_phase7_test
    "animation_tree_phase7_test.cpp"
)

target_link_libraries(animation_tree_phase7_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_tree_phase7_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_tree_phase7_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_tree_phase7_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_tree_phase7_test
         COMMAND animation_tree_phase7_test)

add_executable(animation_tree_canvas_document_test
    "animation_tree_canvas_document_test.cpp"
)

target_link_libraries(animation_tree_canvas_document_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_tree_canvas_document_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_tree_canvas_document_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_tree_canvas_document_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_tree_canvas_document_test
         COMMAND animation_tree_canvas_document_test)

add_executable(animation_tree_state_machine_v2_test
    "animation_tree_state_machine_v2_test.cpp"
)

target_link_libraries(animation_tree_state_machine_v2_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_tree_state_machine_v2_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_tree_state_machine_v2_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_tree_state_machine_v2_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_tree_state_machine_v2_test
         COMMAND animation_tree_state_machine_v2_test)

add_executable(animation_tree_canvas_document_v2_test
    "animation_tree_canvas_document_v2_test.cpp"
)

target_link_libraries(animation_tree_canvas_document_v2_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_tree_canvas_document_v2_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_tree_canvas_document_v2_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_tree_canvas_document_v2_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_tree_canvas_document_v2_test
         COMMAND animation_tree_canvas_document_v2_test)

add_executable(animation_tree_live_snapshot_test
    "animation_tree_live_snapshot_test.cpp"
)

target_link_libraries(animation_tree_live_snapshot_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_tree_live_snapshot_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_tree_live_snapshot_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_tree_live_snapshot_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_tree_live_snapshot_test
         COMMAND animation_tree_live_snapshot_test)

add_executable(animation_tree_editor_controller_test
    "animation_tree_editor_controller_test.cpp"
)

target_link_libraries(animation_tree_editor_controller_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_tree_editor_controller_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_tree_editor_controller_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_tree_editor_controller_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_tree_editor_controller_test
         COMMAND animation_tree_editor_controller_test)


add_executable(animation_blend_space_2d_test
    "animation_blend_space_2d_test.cpp"
)

target_link_libraries(animation_blend_space_2d_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_blend_space_2d_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_blend_space_2d_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_blend_space_2d_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_blend_space_2d_test
         COMMAND animation_blend_space_2d_test)

add_executable(animation_tree_asset_test
    "animation_tree_asset_test.cpp"
)

target_link_libraries(animation_tree_asset_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_tree_asset_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_tree_asset_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_tree_asset_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_tree_asset_test
         COMMAND animation_tree_asset_test)

add_executable(animation_sync_group_test
    "animation_sync_group_test.cpp"
)

target_link_libraries(animation_sync_group_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_sync_group_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_sync_group_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_sync_group_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_sync_group_test
         COMMAND animation_sync_group_test)

add_executable(cine_segment_service_test
    "cine_segment_service_test.cpp"
)

target_link_libraries(cine_segment_service_test
    PRIVATE blunder_engine_core
)

target_include_directories(cine_segment_service_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(cine_segment_service_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(cine_segment_service_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME cine_segment_service_test
         COMMAND cine_segment_service_test)

add_executable(animation_sampler_test
    "animation_sampler_test.cpp"
)

target_link_libraries(animation_sampler_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_sampler_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_sampler_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_sampler_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_sampler_test
         COMMAND animation_sampler_test)

add_executable(animation_frame_order_test
    "animation_frame_order_test.cpp"
)

target_link_libraries(animation_frame_order_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_frame_order_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_frame_order_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_frame_order_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_frame_order_test
         COMMAND animation_frame_order_test)

add_executable(animation_preview_controller_test
    "animation_preview_controller_test.cpp"
)

target_link_libraries(animation_preview_controller_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_preview_controller_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(animation_preview_controller_test PRIVATE /Zc:preprocessor)
    # Avoid ~50MB incremental link + multi-minute Debug startup hang (task 4.1).
    set_target_properties(animation_preview_controller_test PROPERTIES
        LINK_FLAGS "/INCREMENTAL:NO")
endif()

# No PCH reuse: this TU + blunder_runtime_pch produced a ~250MB PDB and hung ctest
# on Debug startup (see dogwalk-animation-phase-4 task 4.1).

add_test(NAME animation_preview_controller_test
         COMMAND animation_preview_controller_test)

add_executable(animation_clip_anatomy_test
    "animation_clip_anatomy_test.cpp"
)

target_link_libraries(animation_clip_anatomy_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_clip_anatomy_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(animation_clip_anatomy_test PRIVATE /Zc:preprocessor)
    # Same incremental-link / Debug-startup guard as animation_preview_controller_test.
    set_target_properties(animation_clip_anatomy_test PROPERTIES
        LINK_FLAGS "/INCREMENTAL:NO")
endif()

add_test(NAME animation_clip_anatomy_test
         COMMAND animation_clip_anatomy_test)

add_executable(animation_clip_editor_test
    "animation_clip_editor_test.cpp"
)

target_link_libraries(animation_clip_editor_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_clip_editor_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(animation_clip_editor_test PRIVATE /Zc:preprocessor)
    set_target_properties(animation_clip_editor_test PROPERTIES
        LINK_FLAGS "/INCREMENTAL:NO")
endif()

target_precompile_headers(animation_clip_editor_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_clip_editor_test
         COMMAND animation_clip_editor_test)

add_executable(animation_player_c_abi_test
    "animation_player_c_abi_test.cpp"
)

target_link_libraries(animation_player_c_abi_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_include_directories(animation_player_c_abi_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_player_c_abi_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_player_c_abi_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_player_c_abi_test
         COMMAND animation_player_c_abi_test)

add_executable(animation_tree_c_abi_test
    "animation_tree_c_abi_test.cpp"
)

target_link_libraries(animation_tree_c_abi_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_include_directories(animation_tree_c_abi_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_tree_c_abi_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_tree_c_abi_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_tree_c_abi_test
         COMMAND animation_tree_c_abi_test)

add_executable(dogwalk_december_gameplay_test
    "dogwalk_december_gameplay_test.cpp"
)

target_link_libraries(dogwalk_december_gameplay_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_december_gameplay_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(dogwalk_december_gameplay_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_december_gameplay_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_december_gameplay_test
         COMMAND dogwalk_december_gameplay_test)

add_executable(animation_sync_cine_c_abi_test
    "animation_sync_cine_c_abi_test.cpp"
)

target_link_libraries(animation_sync_cine_c_abi_test
    PRIVATE blunder_engine_core blunder_engine_c
)

target_include_directories(animation_sync_cine_c_abi_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_sync_cine_c_abi_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_sync_cine_c_abi_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_sync_cine_c_abi_test
         COMMAND animation_sync_cine_c_abi_test)

add_executable(dogwalk_import_test_rig
    "dogwalk_import_test_rig.cpp"
)

target_link_libraries(dogwalk_import_test_rig
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_import_test_rig
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

target_compile_definitions(dogwalk_import_test_rig
    PRIVATE "BLUNDER_REPO_ROOT=R\"(${CMAKE_SOURCE_DIR})\""
)

if(MSVC)
    target_compile_options(dogwalk_import_test_rig PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_import_test_rig
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_import_test_rig_self
         COMMAND dogwalk_import_test_rig --self-test)

add_executable(dogwalk_test_rig_play_acceptance_test
    "dogwalk_test_rig_play_acceptance_test.cpp"
)

target_link_libraries(dogwalk_test_rig_play_acceptance_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_test_rig_play_acceptance_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(dogwalk_test_rig_play_acceptance_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_test_rig_play_acceptance_test
  REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_test_rig_play_acceptance_test
         COMMAND dogwalk_test_rig_play_acceptance_test)

add_executable(dogwalk_phase2_blend_gate_test
    "dogwalk_phase2_blend_gate_test.cpp"
)

target_link_libraries(dogwalk_phase2_blend_gate_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase2_blend_gate_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(dogwalk_phase2_blend_gate_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase2_blend_gate_test
  REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase2_blend_gate_test
         COMMAND dogwalk_phase2_blend_gate_test)

add_executable(dogwalk_phase3_sync_cine_gate_test
    "dogwalk_phase3_sync_cine_gate_test.cpp"
)

target_link_libraries(dogwalk_phase3_sync_cine_gate_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase3_sync_cine_gate_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(dogwalk_phase3_sync_cine_gate_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase3_sync_cine_gate_test
  REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase3_sync_cine_gate_test
         COMMAND dogwalk_phase3_sync_cine_gate_test)

add_executable(dogwalk_phase3_mini_play_acceptance_test
    "dogwalk_phase3_mini_play_acceptance_test.cpp"
)

target_link_libraries(dogwalk_phase3_mini_play_acceptance_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase3_mini_play_acceptance_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(dogwalk_phase3_mini_play_acceptance_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase3_mini_play_acceptance_test
  REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase3_mini_play_acceptance_test
         COMMAND dogwalk_phase3_mini_play_acceptance_test)

add_executable(dogwalk_phase4_tree_gate_test
    "dogwalk_phase4_tree_gate_test.cpp"
)

target_link_libraries(dogwalk_phase4_tree_gate_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase4_tree_gate_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(dogwalk_phase4_tree_gate_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase4_tree_gate_test
  REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase4_tree_gate_test
         COMMAND dogwalk_phase4_tree_gate_test)

add_executable(dogwalk_phase4_mini_play_acceptance_test
    "dogwalk_phase4_mini_play_acceptance_test.cpp"
)

target_link_libraries(dogwalk_phase4_mini_play_acceptance_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase4_mini_play_acceptance_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(dogwalk_phase4_mini_play_acceptance_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase4_mini_play_acceptance_test
  REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase4_mini_play_acceptance_test
         COMMAND dogwalk_phase4_mini_play_acceptance_test)

add_executable(dogwalk_phase5_engineering_gates_test
    "dogwalk_phase5_engineering_gates_test.cpp"
)

target_link_libraries(dogwalk_phase5_engineering_gates_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase5_engineering_gates_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(dogwalk_phase5_engineering_gates_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase5_engineering_gates_test
  REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase5_engineering_gates_test
         COMMAND dogwalk_phase5_engineering_gates_test)

add_executable(dogwalk_phase5_lean_play_acceptance_test
    "dogwalk_phase5_lean_play_acceptance_test.cpp"
)

target_link_libraries(dogwalk_phase5_lean_play_acceptance_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase5_lean_play_acceptance_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(dogwalk_phase5_lean_play_acceptance_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase5_lean_play_acceptance_test
  REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase5_lean_play_acceptance_test
         COMMAND dogwalk_phase5_lean_play_acceptance_test)

add_executable(dogwalk_phase7_engineering_gates_test
    "dogwalk_phase7_engineering_gates_test.cpp"
)

target_link_libraries(dogwalk_phase7_engineering_gates_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase7_engineering_gates_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(dogwalk_phase7_engineering_gates_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase7_engineering_gates_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase7_engineering_gates_test
         COMMAND dogwalk_phase7_engineering_gates_test)

add_executable(dogwalk_phase7_lean_play_acceptance_test
    "dogwalk_phase7_lean_play_acceptance_test.cpp"
)

target_link_libraries(dogwalk_phase7_lean_play_acceptance_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase7_lean_play_acceptance_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(dogwalk_phase7_lean_play_acceptance_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase7_lean_play_acceptance_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase7_lean_play_acceptance_test
         COMMAND dogwalk_phase7_lean_play_acceptance_test)

add_executable(skeleton_modifier_timing_test
    "skeleton_modifier_timing_test.cpp"
)

target_link_libraries(skeleton_modifier_timing_test
    PRIVATE blunder_engine_core
)

target_include_directories(skeleton_modifier_timing_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(skeleton_modifier_timing_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(skeleton_modifier_timing_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME skeleton_modifier_timing_test
         COMMAND skeleton_modifier_timing_test)

add_executable(skeleton_modifier_gate_a_test
    "skeleton_modifier_gate_a_test.cpp"
)

target_link_libraries(skeleton_modifier_gate_a_test
    PRIVATE blunder_engine_core
)

target_include_directories(skeleton_modifier_gate_a_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(skeleton_modifier_gate_a_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(skeleton_modifier_gate_a_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME skeleton_modifier_gate_a_test
         COMMAND skeleton_modifier_gate_a_test)

add_executable(dogwalk_phase6_look_at_product_test
    "dogwalk_phase6_look_at_product_test.cpp"
)

target_link_libraries(dogwalk_phase6_look_at_product_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase6_look_at_product_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(dogwalk_phase6_look_at_product_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase6_look_at_product_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase6_look_at_product_test
         COMMAND dogwalk_phase6_look_at_product_test)

add_executable(dogwalk_phase6_paper_mouth_test
    "dogwalk_phase6_paper_mouth_test.cpp"
)

target_link_libraries(dogwalk_phase6_paper_mouth_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase6_paper_mouth_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(dogwalk_phase6_paper_mouth_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase6_paper_mouth_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase6_paper_mouth_test
         COMMAND dogwalk_phase6_paper_mouth_test)

add_executable(dogwalk_phase6_skeleton_attach_test
    "dogwalk_phase6_skeleton_attach_test.cpp"
)

target_link_libraries(dogwalk_phase6_skeleton_attach_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase6_skeleton_attach_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(dogwalk_phase6_skeleton_attach_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase6_skeleton_attach_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase6_skeleton_attach_test
         COMMAND dogwalk_phase6_skeleton_attach_test)

add_executable(dogwalk_phase6_modifier_serialize_test
    "dogwalk_phase6_modifier_serialize_test.cpp"
)

target_link_libraries(dogwalk_phase6_modifier_serialize_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase6_modifier_serialize_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(dogwalk_phase6_modifier_serialize_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase6_modifier_serialize_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase6_modifier_serialize_test
         COMMAND dogwalk_phase6_modifier_serialize_test)

add_executable(dogwalk_phase6_engineering_gates_test
    "dogwalk_phase6_engineering_gates_test.cpp"
)

target_link_libraries(dogwalk_phase6_engineering_gates_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase6_engineering_gates_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(dogwalk_phase6_engineering_gates_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase6_engineering_gates_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase6_engineering_gates_test
         COMMAND dogwalk_phase6_engineering_gates_test)

add_executable(dogwalk_phase6_lean_play_acceptance_test
    "dogwalk_phase6_lean_play_acceptance_test.cpp"
)

target_link_libraries(dogwalk_phase6_lean_play_acceptance_test
    PRIVATE blunder_engine_core
)

target_include_directories(dogwalk_phase6_lean_play_acceptance_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(dogwalk_phase6_lean_play_acceptance_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(dogwalk_phase6_lean_play_acceptance_test
  REUSE_FROM blunder_runtime_pch
)

add_test(NAME dogwalk_phase6_lean_play_acceptance_test
         COMMAND dogwalk_phase6_lean_play_acceptance_test)

add_executable(inspector_skeleton_modifier_commands_test
    "inspector_skeleton_modifier_commands_test.cpp"
)

target_link_libraries(inspector_skeleton_modifier_commands_test
    PRIVATE blunder_engine_core
)

target_include_directories(inspector_skeleton_modifier_commands_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(inspector_skeleton_modifier_commands_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(inspector_skeleton_modifier_commands_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME inspector_skeleton_modifier_commands_test
         COMMAND inspector_skeleton_modifier_commands_test)

add_executable(animation_method_track_gate_a_test
    "animation_method_track_gate_a_test.cpp"
)

target_link_libraries(animation_method_track_gate_a_test
    PRIVATE blunder_engine_core
)

target_include_directories(animation_method_track_gate_a_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(animation_method_track_gate_a_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(animation_method_track_gate_a_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME animation_method_track_gate_a_test
         COMMAND animation_method_track_gate_a_test)

add_executable(method_track_yaml_test
    "method_track_yaml_test.cpp"
)

target_link_libraries(method_track_yaml_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(method_track_yaml_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(method_track_yaml_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME method_track_yaml_test
         COMMAND method_track_yaml_test)

add_executable(method_track_gltf_import_test
    "method_track_gltf_import_test.cpp"
)

target_link_libraries(method_track_gltf_import_test
    PRIVATE blunder_engine_core
)

target_include_directories(method_track_gltf_import_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(method_track_gltf_import_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(method_track_gltf_import_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME method_track_gltf_import_test
         COMMAND method_track_gltf_import_test)


# Physics kernel: Q32.32 fixed math (no glm/libm). Linux Clang x64 is the v0 bit-identical peer.
add_executable(fixed_math_test
    "fixed_math_test.cpp"
)

target_link_libraries(fixed_math_test
    PRIVATE blunder_fixed_math
)

if(MSVC)
    target_compile_options(fixed_math_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME fixed_math_test
         COMMAND fixed_math_test)

add_executable(physics_world_test
    "physics_world_test.cpp"
)

target_link_libraries(physics_world_test
    PRIVATE blunder_physics
)

if(MSVC)
    target_compile_options(physics_world_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME physics_world_test
         COMMAND physics_world_test)

add_executable(physics_collision_test
    "physics_collision_test.cpp"
)

target_link_libraries(physics_collision_test
    PRIVATE blunder_physics
)

if(MSVC)
    target_compile_options(physics_collision_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME physics_collision_test
         COMMAND physics_collision_test)

add_executable(physics_trimesh_test
    "physics_trimesh_test.cpp"
)
target_link_libraries(physics_trimesh_test
    PRIVATE blunder_physics
)
if(MSVC)
    target_compile_options(physics_trimesh_test PRIVATE /Zc:preprocessor)
endif()
add_test(NAME physics_trimesh_test
         COMMAND physics_trimesh_test)

add_executable(physics_query_test
    "physics_query_test.cpp"
)
target_link_libraries(physics_query_test
    PRIVATE blunder_physics
)
if(MSVC)
    target_compile_options(physics_query_test PRIVATE /Zc:preprocessor)
endif()
add_test(NAME physics_query_test
         COMMAND physics_query_test)

add_executable(physics_host_test
    "physics_host_test.cpp"
)
target_link_libraries(physics_host_test
    PRIVATE blunder_engine_core
)
target_include_directories(physics_host_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)
if(MSVC)
    target_compile_options(physics_host_test PRIVATE /Zc:preprocessor)
endif()
target_precompile_headers(physics_host_test
    REUSE_FROM blunder_runtime_pch
)
add_test(NAME physics_host_test
         COMMAND physics_host_test)

add_executable(physics_c_abi_test
    "physics_c_abi_test.cpp"
)
target_link_libraries(physics_c_abi_test
    PRIVATE blunder_engine_core blunder_engine_c
)
target_include_directories(physics_c_abi_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)
if(MSVC)
    target_compile_options(physics_c_abi_test PRIVATE /Zc:preprocessor)
endif()
target_precompile_headers(physics_c_abi_test
    REUSE_FROM blunder_runtime_pch
)
add_test(NAME physics_c_abi_test
         COMMAND physics_c_abi_test)

add_executable(gltf_collision_extras_test
    "gltf_collision_extras_test.cpp"
)
target_link_libraries(gltf_collision_extras_test
    PRIVATE blunder_engine_core
)
target_include_directories(gltf_collision_extras_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)
if(MSVC)
    target_compile_options(gltf_collision_extras_test PRIVATE /Zc:preprocessor)
endif()
target_precompile_headers(gltf_collision_extras_test
    REUSE_FROM blunder_runtime_pch
)
add_test(NAME gltf_collision_extras_test
         COMMAND gltf_collision_extras_test)

# Physics kernel v0 golden suite 鈥?headless Done gate for all 8 required scenarios.
# Cross-platform bit-identical peer: Linux Clang or GCC x64 must match Win MSVC x64 dumps.
set(PHYSICS_GOLDEN_FIXTURE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/physics_golden")
set(PHYSICS_GOLDEN_REFERENCE_DUMP "${PHYSICS_GOLDEN_FIXTURE_DIR}/win-msvc-x64.dump")

add_executable(physics_golden_suite
    "physics_golden_suite.cpp"
    "physics_golden_dump.cpp"
)

target_link_libraries(physics_golden_suite
    PRIVATE blunder_physics
)

target_include_directories(physics_golden_suite
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
)

if(MSVC)
    target_compile_options(physics_golden_suite PRIVATE /Zc:preprocessor)
endif()

add_test(NAME physics_golden_suite
         COMMAND physics_golden_suite)

add_executable(sdfgi_cascade_test
    "sdfgi_cascade_test.cpp"
)

target_link_libraries(sdfgi_cascade_test
    PRIVATE blunder_engine_core
    PRIVATE vma
)

target_include_directories(sdfgi_cascade_test
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
        "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(sdfgi_cascade_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(sdfgi_cascade_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME sdfgi_cascade_test
         COMMAND sdfgi_cascade_test
         WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

blunder_copy_runtime_dlls(sdfgi_cascade_test)

if(EXISTS "${PHYSICS_GOLDEN_REFERENCE_DUMP}")
    add_test(NAME physics_golden_suite_cross_platform
             COMMAND physics_golden_suite --compare "${PHYSICS_GOLDEN_REFERENCE_DUMP}")
endif()

add_executable(slint_designer_inspector_test
    "slint_designer_inspector_test.cpp"
    "../runtime/function/slint/slint_designer.cpp"
    "../runtime/function/slint/slint_binding_generator.cpp"
)

target_include_directories(slint_designer_inspector_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_compile_definitions(slint_designer_inspector_test
    PRIVATE BLUNDER_REPO_ROOT="${CMAKE_SOURCE_DIR}"
)

if(MSVC)
    target_compile_options(slint_designer_inspector_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME slint_designer_inspector_test
         COMMAND slint_designer_inspector_test)

add_executable(slint_binding_gen_test
    "slint_binding_gen_test.cpp"
    "../runtime/function/slint/slint_binding_generator.cpp"
)

target_include_directories(slint_binding_gen_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_compile_definitions(slint_binding_gen_test
    PRIVATE BLUNDER_REPO_ROOT="${CMAKE_SOURCE_DIR}"
)

if(MSVC)
    target_compile_options(slint_binding_gen_test PRIVATE /Zc:preprocessor /utf-8)
endif()

add_test(NAME slint_binding_gen_test
         COMMAND slint_binding_gen_test)

# Compiles slint_readonly_preview.cpp directly: blunder_engine_core already defines
# slintSourceExportsWindow via slint_preview.cpp, so do not link blunder_engine_core.
add_executable(slint_readonly_preview_test
    "slint_readonly_preview_test.cpp"
    "../runtime/function/slint/slint_readonly_preview.cpp"
)

target_link_libraries(slint_readonly_preview_test
    PRIVATE Slint::Slint
)

target_include_directories(slint_readonly_preview_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_compile_definitions(slint_readonly_preview_test
    PRIVATE "BLUNDER_REPO_ROOT=R\"(${CMAKE_SOURCE_DIR})\""
)

if(MSVC)
    target_compile_options(slint_readonly_preview_test PRIVATE /Zc:preprocessor)
endif()

add_test(NAME slint_readonly_preview_test
         COMMAND slint_readonly_preview_test)

add_executable(slint_dynamic_hud_test
    "slint_dynamic_hud_test.cpp"
)

target_link_libraries(slint_dynamic_hud_test
    PRIVATE blunder_engine_core blunder_engine_c Slint::Slint
)

target_include_directories(slint_dynamic_hud_test
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

if(MSVC)
    target_compile_options(slint_dynamic_hud_test PRIVATE /Zc:preprocessor /utf-8)
endif()

add_test(NAME slint_dynamic_hud_test
         COMMAND slint_dynamic_hud_test)

add_executable(component_pool_test
    "component_pool_test.cpp"
)

target_link_libraries(component_pool_test
    PRIVATE blunder_engine_core
)

if(MSVC)
    target_compile_options(component_pool_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(component_pool_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME component_pool_test
         COMMAND component_pool_test)

add_executable(scene_generational_entity_test
    "scene_generational_entity_test.cpp"
)

target_link_libraries(scene_generational_entity_test
    PRIVATE blunder_engine_core
)

target_include_directories(scene_generational_entity_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_generational_entity_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_generational_entity_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_generational_entity_test
         COMMAND scene_generational_entity_test)

add_executable(scene_transform_hierarchy_soa_test
    "scene_transform_hierarchy_soa_test.cpp"
)

target_link_libraries(scene_transform_hierarchy_soa_test
    PRIVATE blunder_engine_core
)

target_include_directories(scene_transform_hierarchy_soa_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(scene_transform_hierarchy_soa_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(scene_transform_hierarchy_soa_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME scene_transform_hierarchy_soa_test
         COMMAND scene_transform_hierarchy_soa_test)

add_executable(ecs_jobified_hot_systems_test
    "ecs_jobified_hot_systems_test.cpp"
)

target_link_libraries(ecs_jobified_hot_systems_test
    PRIVATE blunder_engine_core vma
)

target_include_directories(ecs_jobified_hot_systems_test
    PRIVATE "${CMAKE_SOURCE_DIR}/engine/3rdparty/cgltf"
)

if(MSVC)
    target_compile_options(ecs_jobified_hot_systems_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(ecs_jobified_hot_systems_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME ecs_jobified_hot_systems_test
         COMMAND ecs_jobified_hot_systems_test)

add_executable(shared_core_singletons_test
    "shared_core_singletons_test.cpp"
)

target_link_libraries(shared_core_singletons_test
    PRIVATE blunder_engine_core blunder_engine_c
)

if(MSVC)
    target_compile_options(shared_core_singletons_test PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(shared_core_singletons_test
    REUSE_FROM blunder_runtime_pch
)

add_test(NAME shared_core_singletons_test
         COMMAND shared_core_singletons_test)
