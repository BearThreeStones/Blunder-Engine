#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <filesystem>

#include "EASTL/shared_ptr.h"
#include "EASTL/string.h"
#include "EASTL/unordered_map.h"
#include "EASTL/vector.h"
#include "EASTL/weak_ptr.h"

#include <cgltf.h>

#include "runtime/resource/asset/asset.h"
#include "runtime/resource/asset/asset_descriptor.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/material_import_rules.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/scene_asset.h"
#include "runtime/resource/asset/shader_asset.h"
#include "runtime/resource/asset/texture2d_asset.h"
#include "runtime/resource/asset_manager/asset_manager_gltf.h"

namespace Blunder {

class AssetCompilerService;
class AssetRegistry;
class FileSystem;

struct AssetManagerInitInfo {
  /// Required. AssetManager performs all IO through this.
  FileSystem* file_system{nullptr};
};

template <typename T>
struct AssetTypeTraits;

template <>
struct AssetTypeTraits<Texture2DAsset> {
  static constexpr Asset::Type k_type = Asset::Type::Texture2D;
};

template <>
struct AssetTypeTraits<ShaderAsset> {
  static constexpr Asset::Type k_type = Asset::Type::Shader;
};

template <>
struct AssetTypeTraits<MeshAsset> {
  static constexpr Asset::Type k_type = Asset::Type::Mesh;
};

template <>
struct AssetTypeTraits<MaterialAsset> {
  static constexpr Asset::Type k_type = Asset::Type::Material;
};

template <>
struct AssetTypeTraits<SceneAsset> {
  static constexpr Asset::Type k_type = Asset::Type::Scene;
};

/// AssetManager owns the lifetime of CPU-side resources loaded from disk.
///
/// Lookup is by virtual path (relative to the FileSystem's asset root). A
/// per-type weak cache lets identical paths share a single in-memory copy
/// while still letting assets be released once nothing holds a strong handle.
class BLUNDER_CORE_API AssetManager final {
 public:
  AssetManager() = default;
  ~AssetManager() = default;

  AssetManager(const AssetManager&) = delete;
  AssetManager& operator=(const AssetManager&) = delete;

  void initialize(const AssetManagerInitInfo& info);
  void shutdown();

  /// Optional Pull cook request target. Weak so AssetManager does not own the
  /// compiler lifetime; clear on shutdown / before destroying the compiler.
  void setAssetCompiler(eastl::weak_ptr<AssetCompilerService> compiler);

  // ---- Loading -----------------------------------------------------------

  /// Load (or fetch from cache) a 2D texture. `virtual_path` is interpreted
  /// relative to the FileSystem's asset root; absolute paths are also
  /// accepted. Returns nullptr on failure (the call site is responsible for
  /// reacting; the manager logs the cause).
  ///
  /// The returned texture is RGBA8 (4 channels), regardless of source
  /// channel count, to keep upload paths uniform.
  eastl::shared_ptr<Texture2DAsset> loadTexture2D(
      const eastl::string& virtual_path);
  eastl::shared_ptr<ShaderAsset> loadShader(const eastl::string& virtual_path);
  eastl::shared_ptr<MeshAsset> loadMesh(const eastl::string& virtual_path);
  eastl::shared_ptr<MeshAsset> loadMeshPrimitive(
      cgltf_data* data, size_t mesh_index, size_t primitive_index,
      const std::filesystem::path& absolute,
      const eastl::string& gltf_canonical_key, const cgltf_skin* skin = nullptr);
  eastl::shared_ptr<MaterialAsset> loadGltfMaterial(
      cgltf_data* data, size_t material_index,
      const std::filesystem::path& absolute,
      const eastl::string& gltf_canonical_key);
  eastl::shared_ptr<SceneAsset> loadScene(const eastl::string& virtual_path);

  /// Resolve GUID → descriptor virtual path via registry. Empty if unknown.
  /// Path-based APIs remain for migration and display.
  eastl::string resolveGuidPath(const eastl::string& guid,
                                const AssetRegistry& registry) const;

  /// Load by GUID: resolve descriptor path then call the path-based load*.
  eastl::shared_ptr<MeshAsset> loadMeshByGuid(const eastl::string& guid,
                                              const AssetRegistry& registry);
  eastl::shared_ptr<Texture2DAsset> loadTexture2DByGuid(
      const eastl::string& guid, const AssetRegistry& registry);
  eastl::shared_ptr<SceneAsset> loadSceneByGuid(const eastl::string& guid,
                                                const AssetRegistry& registry);

  /// Opens a glTF/GLB file for import. On success, `out_document.data` must be
  /// released with closeGltfImportDocument().
  bool openGltfImportDocument(const eastl::string& virtual_path,
                              GltfImportDocument& out_document);
  void closeGltfImportDocument(GltfImportDocument& document);

  /// Successful openGltfImportDocument calls since initialize (parse, not cache hits).
  size_t gltfDocumentOpenCount() const { return m_gltf_document_open_count; }

  /// Resolves a `.mesh.yaml` / `.mesh.asset` descriptor or glTF path to a glTF source path.
  bool resolveGltfSourcePath(const eastl::string& virtual_path,
                             eastl::string& out_gltf_source) const;

  AssetHandle makeHandle(Asset::Type type, const eastl::string& virtual_path) const;
  eastl::shared_ptr<Asset> get(const AssetHandle& handle) const;

  template <typename T>
  eastl::shared_ptr<T> getTyped(const AssetHandle& handle) const {
    if (handle.type != AssetTypeTraits<T>::k_type) {
      return nullptr;
    }
    auto base = get(handle);
    if (!base || base->getType() != AssetTypeTraits<T>::k_type) {
      return nullptr;
    }
    return eastl::static_pointer_cast<T>(base);
  }

  // ---- Maintenance -------------------------------------------------------

  /// Drop expired cache entries (entries whose only reference was the cache
  /// itself). Safe to call any time; cheap O(n) over the cache.
  void garbageCollect();

  /// Drop all cached references. Strong handles held elsewhere stay valid
  /// until their owners release them.
  void clearCache();

  /// Drop Mesh cache entries for a virtual path / GUID key so the next load
  /// rebuilds from Intermediate/Final (Editor Asset Hot Reload seam).
  void invalidateMeshCache(const eastl::string& virtual_path_or_key);
  void invalidateSceneCache(const eastl::string& virtual_path_or_key);

  /// Re-overlay the Mesh YAML bag onto a cached descriptor MeshAsset in place
  /// so live MeshRenderer / Mesh Preview pointers stay valid.
  void refreshMeshMaterialOverride(const eastl::string& descriptor_virtual_path);

  /// Re-overlay `overlay` onto the cached MeshAsset without writing the descriptor.
  void previewMeshMaterialOverride(const eastl::string& descriptor_virtual_path,
                                   const MeshMaterialOverride& overlay);

  /// Cooked Mesh bins store geometry only. Bind glTF albedo from a sidecar
  /// (or hydrate once and write that sidecar) so the first draw is not checker.
  void queueDeferredGltfMaterial(const eastl::shared_ptr<MeshAsset>& mesh);
  size_t tickDeferredGltfMaterials(uint32_t max_items);
  size_t pendingGltfMaterialCount() const { return m_pending_gltf_materials.size(); }
  bool hydrateMeshGltfMaterial(const eastl::shared_ptr<MeshAsset>& mesh);

  /// Publish a Mesh Loader CPU mesh into the Mesh cache and bind the cooked
  /// material sidecar on the owner thread.
  void adoptStreamedMesh(const eastl::shared_ptr<MeshAsset>& mesh,
                         const eastl::string& guid);

  FileSystem* fileSystem() const { return m_file_system; }

  const ProjectMaterialImportRules& materialImportRules() const {
    return m_material_import_rules;
  }
  void setMaterialImportRules(ProjectMaterialImportRules rules) {
    m_material_import_rules = eastl::move(rules);
  }

  eastl::shared_ptr<Texture2DAsset> bindTexture2D(
      const eastl::string& virtual_path);

 private:
  template <typename T>
  using Cache = eastl::unordered_map<eastl::string, eastl::weak_ptr<T>>;

  eastl::string canonicalKey(const eastl::string& virtual_path) const;

  /// After Fast Path Intermediate load: request cookAsset(guid). Sync is OK
  /// for v1; Intermediate is already loaded and returned regardless of Cook
  /// duration. Reentrancy-guarded so cookMeshDescriptor → loadMesh does not
  /// recurse into another cook request.
  void requestCookAfterFastPath(const eastl::string& guid);

  /// Parses, loads buffers, and validates a glTF/GLB document without bumping
  /// m_gltf_document_open_count (used by the uncooked .mesh.yaml fast path).
  bool openGltfDocumentRaw(const eastl::string& virtual_path,
                           GltfImportDocument& out_document);

  bool applyCookedMeshMaterialSidecar(const eastl::shared_ptr<MeshAsset>& mesh,
                                      const eastl::string& guid);
  void writeCookedMeshMaterialSidecar(const eastl::shared_ptr<MeshAsset>& mesh,
                                      const eastl::string& guid);
  eastl::string meshDescriptorGuid(const MeshAsset& mesh) const;

  FileSystem* m_file_system{nullptr};
  eastl::weak_ptr<AssetCompilerService> m_asset_compiler;
  Cache<Texture2DAsset> m_texture_cache;
  Cache<ShaderAsset> m_shader_cache;
  Cache<MeshAsset> m_mesh_cache;
  Cache<MaterialAsset> m_material_cache;
  Cache<SceneAsset> m_scene_cache;
  bool m_is_initialized{false};
  bool m_inside_cook_request{false};
  size_t m_gltf_document_open_count{0};
  eastl::vector<eastl::weak_ptr<MeshAsset>> m_pending_gltf_materials;
  ProjectMaterialImportRules m_material_import_rules;
};

}  // namespace Blunder
