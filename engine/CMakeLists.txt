# engine/CMakeLists.txt

add_subdirectory(3rdparty)

# Third-party subprojects like recastnavigation override
# CMAKE_MSVC_DEBUG_INFORMATION_FORMAT to ProgramDatabase (/Zi) locally.
# Force Embedded (/Z7) under Ninja to avoid C1041 PDB lock errors and keep
# sccache happy without editing engine/3rdparty/.
# Also strip /MP from 3rdparty compile/link options under Ninja so nested /MP
# does not oversubscribe cl.exe alongside Ninja -j.
function(_blunder_strip_msvc_mp_in_dir dir_path)
    get_property(_blunder_dir_opts DIRECTORY "${dir_path}" PROPERTY COMPILE_OPTIONS)
    if(_blunder_dir_opts)
        list(FILTER _blunder_dir_opts EXCLUDE REGEX "^[-/]MP[0-9]*$")
        set_property(DIRECTORY "${dir_path}" PROPERTY COMPILE_OPTIONS "${_blunder_dir_opts}")
    endif()

    get_property(_blunder_dir_targets DIRECTORY "${dir_path}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_blunder_t IN LISTS _blunder_dir_targets)
        get_target_property(_blunder_t_imported "${_blunder_t}" IMPORTED)
        if(_blunder_t_imported)
            continue()
        endif()
        get_target_property(_blunder_t_type "${_blunder_t}" TYPE)
        if(_blunder_t_type STREQUAL "INTERFACE_LIBRARY")
            set(_blunder_props INTERFACE_COMPILE_OPTIONS INTERFACE_LINK_OPTIONS)
        else()
            set(_blunder_props COMPILE_OPTIONS INTERFACE_COMPILE_OPTIONS LINK_OPTIONS STATIC_LIBRARY_OPTIONS)
        endif()
        foreach(_blunder_prop IN LISTS _blunder_props)
            get_target_property(_blunder_vals "${_blunder_t}" "${_blunder_prop}")
            if(_blunder_vals)
                list(FILTER _blunder_vals EXCLUDE REGEX "^[-/]MP[0-9]*$")
                set_property(TARGET "${_blunder_t}" PROPERTY "${_blunder_prop}" "${_blunder_vals}")
            endif()
        endforeach()
    endforeach()

    get_property(_blunder_subdirs DIRECTORY "${dir_path}" PROPERTY SUBDIRECTORIES)
    foreach(_blunder_sub IN LISTS _blunder_subdirs)
        _blunder_strip_msvc_mp_in_dir("${_blunder_sub}")
    endforeach()
endfunction()

if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    _blunder_strip_msvc_mp_in_dir("${CMAKE_CURRENT_SOURCE_DIR}/3rdparty")

    foreach(_blunder_tp_target Recast Detour DetourCrowd DetourTileCache DebugUtils)
        if(TARGET "${_blunder_tp_target}")
            set_target_properties("${_blunder_tp_target}" PROPERTIES
                MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>"
            )
        endif()
    endforeach()
    unset(_blunder_tp_target)

    # engine/3rdparty/assimp/CMakeLists.txt unconditionally appends raw /Zi to its
    # directory-local CMAKE_CXX_FLAGS_DEBUG while CMake also emits -Z7. There is no
    # safe public CMake API to strip a token from a subdirectory's CMAKE_CXX_FLAGS_DEBUG
    # after add_subdirectory() returns without editing engine/3rdparty/ or using fragile
    # variable_watch/launcher-wrapper hacks. Because cl.exe honors -Z7 (no .pdb written),
    # sccache fails looking for assimp-vc145-mt.pdb; leave the launcher disabled for assimp.
    if(TARGET assimp)
        set_target_properties(assimp PROPERTIES
            C_COMPILER_LAUNCHER ""
            CXX_COMPILER_LAUNCHER ""
        )
    endif()
endif()

add_subdirectory(src)
add_subdirectory(shaders)
