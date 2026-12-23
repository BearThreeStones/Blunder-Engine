# MeshOptimizer via FetchContent (cook-time Meshlets only).
# Do not vendor under engine/3rdparty/.

include(FetchContent)

set(MESHOPT_BUILD_DEMO OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_GLTFPACK OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(MESHOPT_INSTALL OFF CACHE BOOL "" FORCE)

set(_blunder_deps_cache "")
if(DEFINED BLUNDER_DEPS_CACHE_DIR AND NOT BLUNDER_DEPS_CACHE_DIR STREQUAL "")
  set(_blunder_deps_cache "${BLUNDER_DEPS_CACHE_DIR}")
elseif(DEFINED ENV{BLUNDER_DEPS_CACHE_DIR} AND NOT "$ENV{BLUNDER_DEPS_CACHE_DIR}" STREQUAL "")
  set(_blunder_deps_cache "$ENV{BLUNDER_DEPS_CACHE_DIR}")
endif()

if(_blunder_deps_cache AND EXISTS "${_blunder_deps_cache}/meshoptimizer-v0.24/CMakeLists.txt")
  message(STATUS "[meshoptimizer] Reusing shared deps cache source: ${_blunder_deps_cache}/meshoptimizer-v0.24")
  FetchContent_Declare(
    meshoptimizer
    SOURCE_DIR "${_blunder_deps_cache}/meshoptimizer-v0.24"
  )
else()
  FetchContent_Declare(
    meshoptimizer
    GIT_REPOSITORY https://github.com/zeux/meshoptimizer.git
    GIT_TAG v0.24
    GIT_SHALLOW TRUE
  )
endif()

FetchContent_MakeAvailable(meshoptimizer)
