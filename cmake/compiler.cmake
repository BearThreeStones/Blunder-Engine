if(MSVC)
    # 1. Debug info format: Embedded (/Z7) via CMP0141 (CMake 4.0+ + LANGUAGES C CXX).
    #    Avoids /Zi + mspdbsrv.exe PDB locks (C1041) and makes MSVC TUs cacheable by sccache.
    #    Linker still emits .pdb files for executables in Debug/RelWithDebInfo.
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT
        "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>"
        CACHE STRING "MSVC debug info format (Embedded=/Z7 for sccache and parallel Ninja)"
    )

    # 2. Cap parallel cl.exe workers. blunder_runtime_pch Debug PCH is ~270MB; each worker
    #    maps it. Unbounded /MP + low commit free -> C3859 / C1076.
    #    Visual Studio generator turns any /MPn into
    #      <MultiProcessorCompilation>true</MultiProcessorCompilation>
    #    with NO worker cap (all cores). Never pass /MP* under that generator --
    #    set CL_MPCount via VS globals / target properties instead.
    #    Under Ninja, /MP is disabled and parallelism is controlled by Ninja -j.
    set(BLUNDER_CL_MP_COUNT "1" CACHE STRING
        "MSVC parallel cl.exe workers (VS generator CL_MPCount). Use 1 if C3859/C1076.")

    if(CMAKE_GENERATOR MATCHES "Visual Studio")
        set(CMAKE_VS_GLOBALS "CL_MPCount=${BLUNDER_CL_MP_COUNT}")
        message(STATUS
            "[MSVC] VS: CL_MPCount=${BLUNDER_CL_MP_COUNT} via CMAKE_VS_GLOBALS")
    elseif(CMAKE_GENERATOR MATCHES "Ninja")
        message(STATUS "[MSVC] Ninja: /MP disabled (parallelism controlled by Ninja -j)")
        # Prevent multi-target builds from spiking commit with >2 simultaneous link.exe calls.
        set(CMAKE_JOB_POOLS "link_pool=2" CACHE STRING "Ninja job pools")
        set(CMAKE_JOB_POOL_LINK "link_pool" CACHE STRING "Ninja link job pool")
    elseif(NOT BLUNDER_CL_MP_COUNT STREQUAL "" AND NOT BLUNDER_CL_MP_COUNT STREQUAL "0")
        add_compile_options(/MP${BLUNDER_CL_MP_COUNT})
        message(STATUS "[MSVC] /MP${BLUNDER_CL_MP_COUNT}")
    else()
        message(STATUS "[MSVC] /MP disabled")
    endif()

    # 3. Compiler cache (sccache) under Ninja only (MSBuild does not use COMPILER_LAUNCHER).
    set(BLUNDER_USE_SCCACHE "AUTO" CACHE STRING
        "Use sccache compiler launcher under Ninja: AUTO | ON | OFF")
    option(BLUNDER_DISABLE_PCH_WITH_SCCACHE
        "Disable MSVC PCH when sccache is active (sccache cannot cache /Yc /Yu and PCH drives C3859)" ON)

    if(CMAKE_GENERATOR MATCHES "Ninja")
        set(_blunder_sccache_enabled FALSE)
        set(_blunder_sccache_dir_error "")

        if(NOT BLUNDER_USE_SCCACHE STREQUAL "OFF")
            set(_blunder_sccache_hints "")
            if(DEFINED ENV{SCCACHE_BIN} AND NOT "$ENV{SCCACHE_BIN}" STREQUAL "")
                if(IS_DIRECTORY "$ENV{SCCACHE_BIN}")
                    list(APPEND _blunder_sccache_hints "$ENV{SCCACHE_BIN}")
                else()
                    get_filename_component(_blunder_sccache_bin_dir "$ENV{SCCACHE_BIN}" DIRECTORY)
                    if(NOT _blunder_sccache_bin_dir STREQUAL "")
                        list(APPEND _blunder_sccache_hints "${_blunder_sccache_bin_dir}")
                    endif()
                    unset(_blunder_sccache_bin_dir)
                endif()
            endif()
            if(DEFINED ENV{BLUNDER_WT_CACHE} AND NOT "$ENV{BLUNDER_WT_CACHE}" STREQUAL "")
                list(APPEND _blunder_sccache_hints "$ENV{BLUNDER_WT_CACHE}/bin")
            endif()
            foreach(_blunder_cache_candidate "E:/wt/cache" "D:/wt/cache")
                if(EXISTS "${_blunder_cache_candidate}/bin")
                    list(APPEND _blunder_sccache_hints "${_blunder_cache_candidate}/bin")
                endif()
            endforeach()
            unset(_blunder_cache_candidate)
            list(APPEND _blunder_sccache_hints "$ENV{CARGO_HOME}/bin" "$ENV{USERPROFILE}/.cargo/bin")

            find_program(BLUNDER_SCCACHE_EXECUTABLE
                NAMES sccache sccache.exe
                HINTS ${_blunder_sccache_hints}
            )
            unset(_blunder_sccache_hints)

            if(BLUNDER_SCCACHE_EXECUTABLE)
                set(_blunder_sccache_dir "")
                if(DEFINED ENV{SCCACHE_DIR})
                    string(STRIP "$ENV{SCCACHE_DIR}" _blunder_sccache_dir)
                endif()
                if(_blunder_sccache_dir STREQUAL "")
                    foreach(_blunder_sccache_dir_candidate "E:/wt/cache/sccache" "D:/wt/cache/sccache")
                        if(IS_DIRECTORY "${_blunder_sccache_dir_candidate}")
                            set(ENV{SCCACHE_DIR} "${_blunder_sccache_dir_candidate}")
                            set(_blunder_sccache_dir "${_blunder_sccache_dir_candidate}")
                            break()
                        endif()
                    endforeach()
                    unset(_blunder_sccache_dir_candidate)
                endif()

                if(_blunder_sccache_dir STREQUAL "")
                    set(_blunder_sccache_dir_error
                        "SCCACHE_DIR is unset and neither E:/wt/cache/sccache nor D:/wt/cache/sccache exists (never cache on C:)")
                else()
                    string(REPLACE "\\" "/" _blunder_sccache_dir_check "${_blunder_sccache_dir}")
                    if(_blunder_sccache_dir_check MATCHES "^(//[?.]/)?[Cc]:")
                        set(_blunder_sccache_dir_resolved "${_blunder_sccache_dir_check}")
                    elseif(EXISTS "${_blunder_sccache_dir}")
                        file(REAL_PATH "${_blunder_sccache_dir}" _blunder_sccache_dir_resolved
                            BASE_DIRECTORY "${CMAKE_BINARY_DIR}")
                        string(REPLACE "\\" "/" _blunder_sccache_dir_resolved "${_blunder_sccache_dir_resolved}")
                    else()
                        cmake_path(ABSOLUTE_PATH _blunder_sccache_dir_check
                            BASE_DIRECTORY "${CMAKE_BINARY_DIR}"
                            NORMALIZE
                            OUTPUT_VARIABLE _blunder_sccache_dir_resolved)
                    endif()
                    if(_blunder_sccache_dir_resolved MATCHES "^(//[?.]/)?[Cc]:")
                        set(_blunder_sccache_dir_error
                            "SCCACHE_DIR resolves to C: (${_blunder_sccache_dir_resolved})")
                    endif()
                    unset(_blunder_sccache_dir_check)
                    unset(_blunder_sccache_dir_resolved)
                endif()
                unset(_blunder_sccache_dir)

                if(_blunder_sccache_dir_error STREQUAL "")
                    set(_blunder_sccache_enabled TRUE)
                endif()
            endif()
        endif()

        if(_blunder_sccache_enabled)
            if(NOT CMAKE_C_COMPILER_LAUNCHER)
                set(CMAKE_C_COMPILER_LAUNCHER "${BLUNDER_SCCACHE_EXECUTABLE}" CACHE FILEPATH "" FORCE)
                set(_BLUNDER_SCCACHE_SET_C_LAUNCHER ON CACHE INTERNAL "Project set CMAKE_C_COMPILER_LAUNCHER")
            elseif(CMAKE_C_COMPILER_LAUNCHER STREQUAL BLUNDER_SCCACHE_EXECUTABLE)
                set(_BLUNDER_SCCACHE_SET_C_LAUNCHER ON CACHE INTERNAL "Project set CMAKE_C_COMPILER_LAUNCHER")
            endif()
            if(NOT CMAKE_CXX_COMPILER_LAUNCHER)
                set(CMAKE_CXX_COMPILER_LAUNCHER "${BLUNDER_SCCACHE_EXECUTABLE}" CACHE FILEPATH "" FORCE)
                set(_BLUNDER_SCCACHE_SET_CXX_LAUNCHER ON CACHE INTERNAL "Project set CMAKE_CXX_COMPILER_LAUNCHER")
            elseif(CMAKE_CXX_COMPILER_LAUNCHER STREQUAL BLUNDER_SCCACHE_EXECUTABLE)
                set(_BLUNDER_SCCACHE_SET_CXX_LAUNCHER ON CACHE INTERNAL "Project set CMAKE_CXX_COMPILER_LAUNCHER")
            endif()
            if(BLUNDER_DISABLE_PCH_WITH_SCCACHE)
                set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON CACHE BOOL "" FORCE)
                set(_BLUNDER_SCCACHE_SET_DISABLE_PCH ON CACHE INTERNAL "Project set CMAKE_DISABLE_PRECOMPILE_HEADERS")
            endif()
            message(STATUS
                "[MSVC] sccache enabled: ${BLUNDER_SCCACHE_EXECUTABLE} "
                "(SCCACHE_DIR=$ENV{SCCACHE_DIR}, PCH disabled=${BLUNDER_DISABLE_PCH_WITH_SCCACHE})")
        else()
            set(_blunder_sccache_matched_launcher FALSE)
            if(BLUNDER_SCCACHE_EXECUTABLE)
                if(CMAKE_C_COMPILER_LAUNCHER STREQUAL BLUNDER_SCCACHE_EXECUTABLE
                   OR CMAKE_CXX_COMPILER_LAUNCHER STREQUAL BLUNDER_SCCACHE_EXECUTABLE)
                    set(_blunder_sccache_matched_launcher TRUE)
                endif()
            endif()
            if(_BLUNDER_SCCACHE_SET_C_LAUNCHER
               OR (BLUNDER_SCCACHE_EXECUTABLE AND CMAKE_C_COMPILER_LAUNCHER STREQUAL BLUNDER_SCCACHE_EXECUTABLE))
                unset(CMAKE_C_COMPILER_LAUNCHER CACHE)
                unset(CMAKE_C_COMPILER_LAUNCHER)
                unset(_BLUNDER_SCCACHE_SET_C_LAUNCHER CACHE)
            endif()
            if(_BLUNDER_SCCACHE_SET_CXX_LAUNCHER
               OR (BLUNDER_SCCACHE_EXECUTABLE AND CMAKE_CXX_COMPILER_LAUNCHER STREQUAL BLUNDER_SCCACHE_EXECUTABLE))
                unset(CMAKE_CXX_COMPILER_LAUNCHER CACHE)
                unset(CMAKE_CXX_COMPILER_LAUNCHER)
                unset(_BLUNDER_SCCACHE_SET_CXX_LAUNCHER CACHE)
            endif()
            if(_BLUNDER_SCCACHE_SET_DISABLE_PCH
               OR (_blunder_sccache_matched_launcher AND BLUNDER_DISABLE_PCH_WITH_SCCACHE AND CMAKE_DISABLE_PRECOMPILE_HEADERS))
                unset(CMAKE_DISABLE_PRECOMPILE_HEADERS CACHE)
                unset(CMAKE_DISABLE_PRECOMPILE_HEADERS)
                unset(_BLUNDER_SCCACHE_SET_DISABLE_PCH CACHE)
            endif()
            unset(_blunder_sccache_matched_launcher)

            if(BLUNDER_USE_SCCACHE STREQUAL "OFF")
                message(STATUS "[MSVC] sccache disabled (BLUNDER_USE_SCCACHE=OFF)")
            elseif(NOT BLUNDER_SCCACHE_EXECUTABLE)
                if(BLUNDER_USE_SCCACHE STREQUAL "ON")
                    message(FATAL_ERROR
                        "[MSVC] BLUNDER_USE_SCCACHE=ON but sccache was not found on PATH, "
                        "SCCACHE_BIN, BLUNDER_WT_CACHE/bin, E:/wt/cache/bin, or D:/wt/cache/bin.")
                else()
                    message(STATUS "[MSVC] sccache not found; Ninja build will run uncached (PCH kept ON)")
                endif()
            elseif(BLUNDER_USE_SCCACHE STREQUAL "ON")
                message(FATAL_ERROR
                    "[MSVC] BLUNDER_USE_SCCACHE=ON but ${_blunder_sccache_dir_error}. "
                    "Set SCCACHE_DIR or BLUNDER_WT_CACHE to a non-C: shared cache "
                    "(e.g. E:/wt/cache/sccache or D:/wt/cache/sccache).")
            else()
                message(WARNING
                    "[MSVC] sccache disabled: ${_blunder_sccache_dir_error}. "
                    "Set SCCACHE_DIR or BLUNDER_WT_CACHE to a non-C: shared cache "
                    "(e.g. E:/wt/cache/sccache or D:/wt/cache/sccache).")
            endif()
        endif()

        unset(_blunder_sccache_enabled)
        unset(_blunder_sccache_dir_error)
    endif()

    add_compile_definitions(
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS
    )
endif()

# Call after add_library/add_executable for MSVC VS targets that use the big PCH.
function(blunder_msvc_limit_cl_mp target_name)
    if(NOT MSVC)
        return()
    endif()
    if(NOT TARGET "${target_name}")
        message(FATAL_ERROR "blunder_msvc_limit_cl_mp: unknown target ${target_name}")
    endif()
    if(CMAKE_GENERATOR MATCHES "Visual Studio")
        set_property(TARGET "${target_name}" PROPERTY
            VS_GLOBAL_CL_MPCount "${BLUNDER_CL_MP_COUNT}")
    endif()
endfunction()
