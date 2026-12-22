# yaml-cpp via FetchContent (cached under .cmake_deps)
include(FetchContent)

set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_INSTALL OFF CACHE BOOL "" FORCE)
set(YAML_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

set(_blunder_deps_cache "")
if(DEFINED BLUNDER_DEPS_CACHE_DIR AND NOT BLUNDER_DEPS_CACHE_DIR STREQUAL "")
  set(_blunder_deps_cache "${BLUNDER_DEPS_CACHE_DIR}")
elseif(DEFINED ENV{BLUNDER_DEPS_CACHE_DIR} AND NOT "$ENV{BLUNDER_DEPS_CACHE_DIR}" STREQUAL "")
  set(_blunder_deps_cache "$ENV{BLUNDER_DEPS_CACHE_DIR}")
endif()

if(_blunder_deps_cache AND EXISTS "${_blunder_deps_cache}/yaml-cpp-0.8.0/CMakeLists.txt")
  message(STATUS "[yaml-cpp] Reusing shared deps cache source: ${_blunder_deps_cache}/yaml-cpp-0.8.0")
  FetchContent_Declare(
    yaml-cpp
    SOURCE_DIR "${_blunder_deps_cache}/yaml-cpp-0.8.0"
  )
else()
  FetchContent_Declare(
    yaml-cpp
    GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
    GIT_TAG 0.8.0
  )
endif()

FetchContent_MakeAvailable(yaml-cpp)
