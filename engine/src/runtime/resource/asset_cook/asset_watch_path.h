#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <filesystem>

#include "EASTL/string.h"
#include "EASTL/vector.h"

namespace Blunder {

class AssetDependencyGraph;
class AssetRegistry;
class FileSystem;

/// Classification of a filesystem event path for Asset Watch (task 4.3+).
enum class AssetWatchPathClass : uint8_t {
  Ignored = 0,
  AssetsTree,             // under Assets/ — browser refresh + descriptor invalidate
  IntermediateResource,   // under Resources/ excluding Source — Intermediate invalidate
  SourceArchive,          // under Resources/Source/ — auto-Reimport (4.4); no Intermediate invalidate
};

/// Classify an absolute file path relative to Assets and Resources roots.
/// SourceArchive is never treated as IntermediateResource.
BLUNDER_CORE_API AssetWatchPathClass classifyAssetWatchPath(
    const std::filesystem::path& absolute_file_path,
    const std::filesystem::path& assets_root,
    const std::filesystem::path& resources_root);

/// Map a classified watch path to Asset GUID(s) that should receive
/// invalidateAssetAndDependents. SourceArchive and Ignored return empty.
BLUNDER_CORE_API eastl::vector<eastl::string> guidsToInvalidateForWatchedPath(
    AssetWatchPathClass path_class,
    const std::filesystem::path& absolute_file_path,
    const std::filesystem::path& assets_root,
    const std::filesystem::path& resources_root,
    const AssetRegistry& registry,
    const AssetDependencyGraph& graph);

/// Map an absolute SourceArchive path to Asset GUID(s) whose descriptor
/// `archived_source` points at that file (task 4.4).
BLUNDER_CORE_API eastl::vector<eastl::string> guidsForArchivedSourcePath(
    const std::filesystem::path& absolute_source_path,
    const std::filesystem::path& resources_root,
    const AssetRegistry& registry,
    FileSystem& file_system);

/// Map Intermediate (or sidecar) path to GUID(s) whose descriptor `source`
/// points at the exchange body (ADR 0029 Detection).
BLUNDER_CORE_API eastl::vector<eastl::string> guidsForIntermediateSourcePath(
    const std::filesystem::path& absolute_file_path,
    const std::filesystem::path& resources_root,
    const AssetRegistry& registry, FileSystem& file_system);

/// Expand a watched Resources path to exchange body path(s) for Detection
/// attribution (gltf/glb as-is; sibling .bin → stem.gltf/.glb; images in a
/// folder attribute nearby glTF/GLB files).
BLUNDER_CORE_API eastl::vector<std::filesystem::path> resolveDetectionExchangePaths(
    const std::filesystem::path& absolute_file_path);

/// Unified Detection attribution for SourceArchive or IntermediateResource
/// (including sidecars). AssetsTree / Ignored return empty.
BLUNDER_CORE_API eastl::vector<eastl::string> guidsForDetectionWatchedPath(
    AssetWatchPathClass path_class,
    const std::filesystem::path& absolute_file_path,
    const std::filesystem::path& resources_root,
    const AssetRegistry& registry, FileSystem& file_system);

/// Normalize a virtual or relative path for equality (lowercase, `/`, no `./`).
BLUNDER_CORE_API eastl::string normalizeWatchVirtualPath(const eastl::string& path);

}  // namespace Blunder
