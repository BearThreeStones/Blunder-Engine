add_library(engine_editor_core STATIC
    "src/editor_camera.cpp"
    "src/editor_camera.h"
    "src/editor_viewport_controller.cpp"
    "src/editor_viewport_controller.h"
    "src/machine_adapter.cpp"
    "src/machine_adapter.h"
    "src/machine_mcp.cpp"
    "src/machine_mcp.h"
)

target_link_libraries(engine_editor_core
    PUBLIC
        blunder_engine_core
    PRIVATE
        stb
        cgltf
)

target_include_directories(engine_editor_core
    PUBLIC
        "${CMAKE_SOURCE_DIR}/engine/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

if(MSVC)
    target_compile_options(engine_editor_core PRIVATE /Zc:preprocessor)
endif()

blunder_msvc_limit_cl_mp(engine_editor_core)

target_precompile_headers(engine_editor_core
    REUSE_FROM blunder_runtime_pch
)

add_executable(engine_editor
    "src/main.cpp"
)

target_link_libraries(engine_editor
    PRIVATE
        engine_editor_core
        blunder_engine_core
)
add_dependencies(engine_editor blunder_engine_c)

# When ON, link to profile/engine_editor_profile.exe so a locked Debug/engine_editor.exe
# does not block instrumented rebuilds (profiling/nsight/run-group.ps1 sets this).
option(BLUNDER_EDITOR_PROFILE_EXE "Link editor to engine_editor_profile.exe in profile/" OFF)

# Ship beside project_manager in bin/<Config>/ (ADR 0009 Open via relaunch).
# Working directory stays the engine checkout so Slang can find engine/shaders/
# via cwd walk. Local checkout compiles in BLUNDER_PROJECT_ROOT; VS F5 also
# passes --project-root for the Test Project. Packaged builds omit the define.
if(NOT DEFINED BLUNDER_DEFAULT_PROJECT_ROOT OR BLUNDER_DEFAULT_PROJECT_ROOT STREQUAL "")
    set(BLUNDER_DEFAULT_PROJECT_ROOT "E:/Blunder Projects/Test")
endif()
file(TO_CMAKE_PATH "${BLUNDER_DEFAULT_PROJECT_ROOT}" _blunder_editor_debug_root)
set_target_properties(engine_editor PROPERTIES
    WIN32_EXECUTABLE TRUE
    VS_DEBUGGER_COMMAND_ARGUMENTS "--project-root \"${_blunder_editor_debug_root}\""
)
blunder_set_debugger_working_directory(engine_editor)

if(BLUNDER_EDITOR_PROFILE_EXE)
    set_target_properties(engine_editor PROPERTIES
        OUTPUT_NAME "engine_editor_profile"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_BINARY_DIR}/profile"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_BINARY_DIR}/profile"
    )
endif()

if(MSVC)
    target_compile_options(engine_editor PRIVATE /Zc:preprocessor)
endif()

blunder_msvc_limit_cl_mp(engine_editor)

target_precompile_headers(engine_editor
    REUSE_FROM blunder_runtime_pch
)

# Runtime DLLs are centralized on blunder_engine_core in bin/<Config>/.
# Only stage a sibling copy when BLUNDER_EDITOR_PROFILE_EXE outputs to profile/.
if(WIN32 AND BLUNDER_EDITOR_PROFILE_EXE)
    blunder_copy_runtime_dlls(engine_editor)
    add_custom_command(TARGET engine_editor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:blunder_engine_c>"
            "$<TARGET_FILE_DIR:engine_editor>/"
        COMMENT "Copying blunder_engine_c.dll beside engine_editor_profile"
    )
    if(BLUNDER_HAS_NETHOST AND EXISTS "${BLUNDER_NETHOST_DIR}/nethost.dll")
        add_custom_command(TARGET engine_editor POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${BLUNDER_NETHOST_DIR}/nethost.dll"
                "$<TARGET_FILE_DIR:engine_editor>/nethost.dll"
            COMMENT "Copying nethost.dll beside engine_editor_profile"
        )
    endif()
endif()


# Stage Blunder.Api.dll (+ blunder_engine_c.dll) beside bin/<Config>/.
if(TARGET blunder_api)
    add_dependencies(engine_editor blunder_api)
endif()
if(TARGET blunder_script_host)
    add_dependencies(engine_editor blunder_script_host)
endif()
if(TARGET blunder_scripts_catalog)
    add_dependencies(engine_editor blunder_scripts_catalog)
endif()
