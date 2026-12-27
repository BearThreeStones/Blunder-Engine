# engine/3rdparty/CMakeLists.txt

# Slint C++ - source-built UI toolkit with Skia Vulkan renderer
include(${CMAKE_CURRENT_SOURCE_DIR}/slint.cmake)

# yaml-cpp for asset descriptor YAML
include(${CMAKE_SOURCE_DIR}/cmake/yaml_cpp.cmake)

# GLM - header-only math library; disable library build to avoid
# producing an empty glm.lib / glmd.lib that the linker can't find.
set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
add_subdirectory(glm)
target_compile_definitions(glm INTERFACE GLM_FORCE_INTRINSICS)
set(SPDLOG_BUILD_PIC ON CACHE BOOL "" FORCE)
add_subdirectory(spdlog)

if(MSVC)
    if(TARGET spdlog)
        target_precompile_headers(spdlog PRIVATE
            "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/spdlog/include/spdlog/common.h>"
        )
    endif()
endif()

# EASTL's CMakeLists uses add_library(EASTL ...) without STATIC/SHARED,
# so pin it to static build locally to avoid inheriting global BUILD_SHARED_LIBS.
set(BLUNDER_BUILD_SHARED_LIBS_SAVED ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS OFF)
add_subdirectory(EASTL)
set(BUILD_SHARED_LIBS ${BLUNDER_BUILD_SHARED_LIBS_SAVED})
unset(BLUNDER_BUILD_SHARED_LIBS_SAVED)

# Fold EASTL into blunder_engine_core so gpEmptyBucketArray, gSharedPtrMutex,
# and eastl::allocator have a single instance across DLL/EXE boundaries.
# Do NOT edit engine/3rdparty/EASTL/ submodule; configure export/import here.
target_compile_definitions(EASTL PRIVATE EASTL_USER_DEFINED_ALLOCATOR)
if(WIN32)
    target_compile_definitions(EASTL PRIVATE
        EASTL_DLL=1
        "EASTL_API=__declspec(dllexport)"
    )
elseif(UNIX)
    target_compile_definitions(EASTL PRIVATE
        "EASTL_API=__attribute__((visibility(\"default\")))"
    )
endif()

add_library(blunder_eastl_interface INTERFACE)
target_include_directories(blunder_eastl_interface INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/EASTL/include"
    $<TARGET_PROPERTY:EABase,INTERFACE_INCLUDE_DIRECTORIES>
)
target_compile_definitions(blunder_eastl_interface INTERFACE
    EASTL_USER_DEFINED_ALLOCATOR
    EASTL_OPENSOURCE=1
    _CHAR16T
    _CRT_SECURE_NO_WARNINGS
    _SCL_SECURE_NO_WARNINGS
)
if(WIN32)
    target_compile_definitions(blunder_eastl_interface INTERFACE EASTL_DLL=1)
elseif(UNIX)
    target_compile_definitions(blunder_eastl_interface INTERFACE
        "EASTL_API=__attribute__((visibility(\"default\")))"
    )
endif()
if(MSVC)
    set(_eastl_natvis "${CMAKE_CURRENT_SOURCE_DIR}/EASTL/doc/EASTL.natvis")
    if(EXISTS "${_eastl_natvis}")
        target_sources(blunder_eastl_interface INTERFACE "${_eastl_natvis}")
    endif()
    unset(_eastl_natvis)
endif()

# Assimp — Source Export (FBX/OBJ → Intermediate glTF). Static, no tools/tests.
set(BLUNDER_BUILD_SHARED_LIBS_SAVED ${BUILD_SHARED_LIBS})
set(BLUNDER_FIND_LIBRARY_SUFFIXES_SAVED "${CMAKE_FIND_LIBRARY_SUFFIXES}")
set(BUILD_SHARED_LIBS OFF)
set(ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ASSIMP_TOOLS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
set(ASSIMP_INSTALL OFF CACHE BOOL "" FORCE)
set(ASSIMP_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
set(ASSIMP_INJECT_DEBUG_POSTFIX OFF CACHE BOOL "" FORCE)
# Static assimp prepends .a to CMAKE_FIND_LIBRARY_SUFFIXES. On Linux that
# makes FindZLIB pick non-PIC libz.a, which cannot go into libblunder_engine_c.so.
if(UNIX)
  set(ASSIMP_BUILD_ZLIB ON CACHE BOOL "" FORCE)
endif()
add_subdirectory(assimp)
set(BUILD_SHARED_LIBS ${BLUNDER_BUILD_SHARED_LIBS_SAVED})
set(CMAKE_FIND_LIBRARY_SUFFIXES ${BLUNDER_FIND_LIBRARY_SUFFIXES_SAVED})
unset(BLUNDER_BUILD_SHARED_LIBS_SAVED)
unset(BLUNDER_FIND_LIBRARY_SUFFIXES_SAVED)

# CGLTF - Header-only glTF loader
# Instead of modifying the submodule, we generate the implementation file in the build directory
set(CGLTF_IMPL_FILE "${CMAKE_CURRENT_BINARY_DIR}/cgltf_impl.c")
file(WRITE "${CGLTF_IMPL_FILE}" "#define CGLTF_IMPLEMENTATION\n#include \"cgltf.h\"\n")
add_library(cgltf STATIC "${CGLTF_IMPL_FILE}")
target_include_directories(cgltf PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/cgltf)

# SDL3 - active windowing and event backend (dialogs required for Import file picker)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_DIALOG ON CACHE BOOL "Build SDL3 file/folder dialogs" FORCE)
add_subdirectory(SDL)

if(MSVC)
    if(TARGET SDL3-shared)
        target_precompile_headers(SDL3-shared PRIVATE
            "$<$<COMPILE_LANGUAGE:C>:${CMAKE_CURRENT_SOURCE_DIR}/SDL/src/SDL_internal.h>"
        )
    endif()

    if(TARGET SDL_uclibc)
        target_precompile_headers(SDL_uclibc PRIVATE
            "$<$<COMPILE_LANGUAGE:C>:${CMAKE_CURRENT_SOURCE_DIR}/SDL/src/SDL_internal.h>"
        )
    endif()
endif()

# VMA - Vulkan Memory Allocator (header-only). Shim ensures BLUNDER_CORE_API
# is defined before VMA_CALL_PRE so vulkan_allocator.cpp exports vma* symbols
# from blunder_engine_core without editing the submodule.
set(_vma_shim_dir "${CMAKE_CURRENT_BINARY_DIR}/vma_shim")
file(MAKE_DIRECTORY "${_vma_shim_dir}")
set(_vma_shim_path "${_vma_shim_dir}/vk_mem_alloc.h")
set(_vma_shim_content
"// Forwarding shim: intentionally NO #pragma once so VMA_IMPLEMENTATION\n"
"// works even when an earlier header already included vk_mem_alloc.h.\n"
"#include \"${CMAKE_SOURCE_DIR}/engine/src/runtime/core/base/core_export.h\"\n"
"#ifndef VMA_CALL_PRE\n"
"#define VMA_CALL_PRE BLUNDER_CORE_API\n"
"#endif\n"
"#include \"${CMAKE_CURRENT_SOURCE_DIR}/VulkanMemoryAllocator/include/vk_mem_alloc.h\"\n")
string(JOIN "" _vma_shim_joined ${_vma_shim_content})
set(_vma_shim_write TRUE)
if(EXISTS "${_vma_shim_path}")
    file(READ "${_vma_shim_path}" _vma_shim_existing)
    if(_vma_shim_existing STREQUAL _vma_shim_joined)
        set(_vma_shim_write FALSE)
    endif()
endif()
if(_vma_shim_write)
    file(WRITE "${_vma_shim_path}" "${_vma_shim_joined}")
endif()
unset(_vma_shim_path)
unset(_vma_shim_content)
unset(_vma_shim_joined)
unset(_vma_shim_write)
unset(_vma_shim_existing)
add_library(vma INTERFACE)
target_include_directories(vma INTERFACE
    "${_vma_shim_dir}"
    "${CMAKE_CURRENT_SOURCE_DIR}/VulkanMemoryAllocator/include"
)

# STB - Single-file image loaders.
# stb is distributed as header-only sources; we generate a single
# implementation translation unit per used header so the symbols end up in
# exactly one static library that the rest of the engine can link against.
set(STB_IMPL_FILE "${CMAKE_CURRENT_BINARY_DIR}/stb_impl.c")
file(WRITE "${STB_IMPL_FILE}"
"#define STB_IMAGE_IMPLEMENTATION\n"
"#include \"stb_image.h\"\n"
"#define STB_IMAGE_WRITE_IMPLEMENTATION\n"
"#include \"stb_image_write.h\"\n"
"#define STB_DXT_IMPLEMENTATION\n"
"#include \"stb_dxt.h\"\n")
add_library(stb STATIC
    "${STB_IMPL_FILE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/stb/stb_vorbis.c"
)
target_include_directories(stb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/stb)
if(UNIX AND NOT APPLE)
    target_link_libraries(stb PUBLIC m)
endif()
if(MSVC)
    # stb's C sources do not bother with the "secure" CRT helpers.
    target_compile_definitions(stb PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# KTX - Khronos Texture Container Library
set(KTX_FEATURE_TESTS OFF CACHE BOOL "" FORCE)
set(KTX_FEATURE_TOOLS OFF CACHE BOOL "" FORCE)
set(KTX_FEATURE_DOC OFF CACHE BOOL "" FORCE)
set(KTX_FEATURE_VULKAN ON CACHE BOOL "" FORCE)
add_subdirectory(ktx)

# efsw - cross-platform file system watcher (static library only)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/efsw/CMakeLists.txt")
    set(BLUNDER_BUILD_SHARED_LIBS_SAVED ${BUILD_SHARED_LIBS})
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(BUILD_STATIC_LIBS OFF CACHE BOOL "" FORCE)
    set(BUILD_TEST_APP OFF CACHE BOOL "" FORCE)
    set(EFSW_INSTALL OFF CACHE BOOL "" FORCE)
    add_subdirectory(efsw)
    set(BUILD_SHARED_LIBS ${BLUNDER_BUILD_SHARED_LIBS_SAVED})
    unset(BLUNDER_BUILD_SHARED_LIBS_SAVED)
else()
    message(STATUS
        "[3rdparty] efsw submodule not present. Run: git submodule update --init engine/3rdparty/efsw"
    )
endif()

# RecastNavigation - navigation mesh generation and query libraries
set(RECASTNAVIGATION_DEMO OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_TESTS OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_EXAMPLES OFF CACHE BOOL "" FORCE)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/recastnavigation/CMakeLists.txt")
    add_subdirectory(recastnavigation)
else()
    message(STATUS
        "[3rdparty] RecastNavigation submodule not present. Run: git submodule update --init --recursive engine/3rdparty/recastnavigation"
    )
endif()

# Tracy Client: optional dual-write. Default OFF so Merge CI / shipping never
# define TRACY_ENABLE. Presence of the macro is on; TRACY_ENABLE=0 is not off.
option(TRACY_ENABLE "Enable Tracy Client dual-write (dev only)" OFF)
if(TRACY_ENABLE)
    set(TRACY_ON_DEMAND ON CACHE BOOL "" FORCE)
    set(TRACY_ONLY_LOCALHOST ON CACHE BOOL "" FORCE)
    set(TRACY_NO_BROADCAST ON CACHE BOOL "" FORCE)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tracy/CMakeLists.txt")
    add_subdirectory(tracy EXCLUDE_FROM_ALL)
    if(TRACY_ENABLE)
        message(STATUS "[Blunder] Tracy Client ON (on-demand, localhost)")
    else()
        message(STATUS "[Blunder] Tracy Client OFF")
    endif()
else()
    message(STATUS
        "[3rdparty] tracy submodule not present. Run: git submodule update --init engine/3rdparty/tracy"
    )
endif()
