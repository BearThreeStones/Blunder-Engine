add_executable(engine_player
    "src/main.cpp"
)

target_link_libraries(engine_player
    PRIVATE
        blunder_engine_core
)
add_dependencies(engine_player blunder_engine_c)

blunder_set_debugger_working_directory(engine_player)

# Building the editor must also stage the Player (Play Mode is a separate process).
if(TARGET engine_editor)
    add_dependencies(engine_editor engine_player)
endif()

if(MSVC)
    target_compile_options(engine_player PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(engine_player
    REUSE_FROM blunder_runtime_pch
)

# Runtime DLLs (slang, SDL3, Slint, nethost, blunder_engine_core) and managed
# ScriptHost/Api DLLs are staged directly into bin/<Config>/ by
# blunder_engine_core, blunder_api, and blunder_script_host.
if(TARGET blunder_api)
    add_dependencies(engine_player blunder_api)
endif()
if(TARGET blunder_script_host)
    add_dependencies(engine_player blunder_script_host)
endif()
if(TARGET blunder_scripts_catalog)
    add_dependencies(engine_player blunder_scripts_catalog)
endif()
