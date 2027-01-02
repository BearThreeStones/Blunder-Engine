#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/functional.h"
#include "EASTL/shared_ptr.h"
#include "EASTL/string.h"

#include "runtime/resource/asset/asset_descriptor.h"

namespace Blunder {

class AssetManager;
class AssetRegistry;
class MaterialAsset;
class MeshAsset;
class Texture2DAsset;

using MeshOverrideTextureResolver =
    eastl::function<eastl::shared_ptr<Texture2DAsset>(const eastl::string&)>;

BLUNDER_CORE_API eastl::shared_ptr<MaterialAsset> cloneMaterialAsset(const MaterialAsset& source);

BLUNDER_CORE_API eastl::shared_ptr<MaterialAsset> makeMeshShadingDefaultMaterial(
    const MeshAsset& mesh);

BLUNDER_CORE_API eastl::shared_ptr<MeshAsset> cloneMeshAsset(
    const MeshAsset& source, eastl::shared_ptr<MaterialAsset> material);

BLUNDER_CORE_API void applyMeshMaterialOverride(
    MaterialAsset& material, const MeshMaterialOverride& overlay,
    const MeshOverrideTextureResolver& resolve_texture);

/// Overlay the sparse bag onto a private MaterialAsset clone when the bag is
/// non-empty. Empty overlay returns `source` so large scenes skip copying cooks.
BLUNDER_CORE_API eastl::shared_ptr<MeshAsset> instantiateMeshWithMaterialOverride(
    const eastl::shared_ptr<MeshAsset>& source,
    const MeshAssetDescriptor& descriptor, AssetManager* assets,
    const AssetRegistry* registry);

BLUNDER_CORE_API void reapplyMeshMaterialOverride(
    MeshAsset& yaml_mesh, const MeshAsset* import_source,
    const MeshMaterialOverride& overlay, AssetManager* assets,
    const AssetRegistry* registry);

}  // namespace Blunder
