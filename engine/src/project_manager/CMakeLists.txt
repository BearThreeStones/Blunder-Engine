add_executable(project_manager
    "src/main.cpp"
)

target_link_libraries(project_manager
    PRIVATE
        blunder_engine_core
)

blunder_set_debugger_working_directory(project_manager)

# Open spawns sibling engine_editor from the same bin/<Config> directory.
add_dependencies(project_manager engine_editor)

if(MSVC)
    target_compile_options(project_manager PRIVATE /Zc:preprocessor)
endif()

target_precompile_headers(project_manager
    REUSE_FROM blunder_runtime_pch
)

# Runtime DLLs are centralized on blunder_engine_core in bin/<Config>/.
# Stage Blunder.Api.dll (+ blunder_engine_c.dll) beside bin/<Config>/.
if(TARGET blunder_api)
    add_dependencies(project_manager blunder_api)
endif()
