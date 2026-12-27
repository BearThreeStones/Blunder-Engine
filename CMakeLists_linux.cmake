# Linux development wrapper for BlunderEngine
# This file mirrors root CMakelists.txt but uses Linux-compatible SDK scripts.

cmake_minimum_required(VERSION 3.5)

if(CMAKE_VERSION VERSION_GREATER_EQUAL "4.0")
    set(CMAKE_POLICY_VERSION_MINIMUM "3.5")
endif()

project(BlunderEngine LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# All archives folded into libblunder_engine_core.so need -fPIC.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(FETCHCONTENT_BASE_DIR "${CMAKE_SOURCE_DIR}/.cmake_deps" CACHE PATH "Directory to store FetchContent data")
include(cmake/compiler.cmake)
include(cmake/blunder_outputs.cmake)

find_package(Vulkan REQUIRED)

include(cmake/slint_linux.cmake)
include(cmake/slang_linux.cmake)
include(cmake/meshoptimizer.cmake)

# Ensure executables and tests find libslint_cpp.so / libslang.so alongside $ORIGIN.
if(DEFINED _slint_install_dir AND EXISTS "${_slint_install_dir}/lib")
    list(APPEND CMAKE_BUILD_RPATH "${_slint_install_dir}/lib")
endif()
if(DEFINED SLANG_SO_PATH)
    get_filename_component(_blunder_slang_lib_dir "${SLANG_SO_PATH}" DIRECTORY)
    list(APPEND CMAKE_BUILD_RPATH "${_blunder_slang_lib_dir}")
    unset(_blunder_slang_lib_dir)
endif()

# Root CTestTestfile.cmake so `ctest --test-dir build` sees engine/src/tests.
# enable_testing() only under tests/ leaves the build-tree root with no tests.
enable_testing()

add_subdirectory(engine)
