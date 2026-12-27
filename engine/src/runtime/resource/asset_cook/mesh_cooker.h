#pragma once

#include "runtime/core/base/core_export.h"

#include <filesystem>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/meshlet.h"
#include "runtime/resource/asset_cook/asset_cook_types.h"

namespace Blunder {

class FileSystem;

BLUNDER_CORE_API bool writeMeshCookFile(const std::filesystem::path& output_path,
                       const eastl::vector<MeshVertex>& vertices,
                       const eastl::vector<uint32_t>& indices,
                       const MeshSkinData* skin_data = nullptr,
                       const MeshletPayload* meshlets = nullptr);

BLUNDER_CORE_API bool readMeshCookFile(const std::filesystem::path& input_path,
                      eastl::vector<MeshVertex>& out_vertices,
                      eastl::vector<uint32_t>& out_indices,
                      MeshSkinData* out_skin_data = nullptr,
                      MeshletPayload* out_meshlets = nullptr);

BLUNDER_CORE_API bool writeCookMetaFile(const std::filesystem::path& meta_path,
                       const CookedAssetMeta& meta);

BLUNDER_CORE_API bool readCookMetaFile(const std::filesystem::path& meta_path,
                      CookedAssetMeta& out_meta);

BLUNDER_CORE_API std::filesystem::path cookedMeshPath(FileSystem& file_system,
                                     const eastl::string& guid);
BLUNDER_CORE_API std::filesystem::path cookedMeshMetaPath(FileSystem& file_system,
                                         const eastl::string& guid);
BLUNDER_CORE_API std::filesystem::path cookedMeshMaterialPath(FileSystem& file_system,
                                             const eastl::string& guid);
BLUNDER_CORE_API std::filesystem::path cookedTexturePath(FileSystem& file_system,
                                        const eastl::string& guid);
BLUNDER_CORE_API std::filesystem::path cookedTextureMetaPath(FileSystem& file_system,
                                            const eastl::string& guid);

BLUNDER_CORE_API std::filesystem::path cookedRoot(FileSystem& file_system);

}  // namespace Blunder
