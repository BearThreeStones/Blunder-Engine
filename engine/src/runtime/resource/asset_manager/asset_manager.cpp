#include "runtime/resource/asset_manager/asset_manager.h"

#include "runtime/function/scene/scene_serializer.h"
#include "runtime/resource/asset/scene_asset.h"
#include "runtime/resource/asset/asset_yaml.h"
#include "runtime/resource/asset/gltf_material_extras.h"
#include "runtime/resource/asset/mesh_material_override.h"
#include "runtime/resource/asset_cook/asset_compiler_service.h"
#include "runtime/resource/asset_cook/mesh_cooker.h"
#include "runtime/resource/asset_cook/texture_cooker.h"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <cgltf.h>
#include <spdlog/fmt/fmt.h>
#include <stb_image.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>

#include <algorithm>
#include <glm/glm.hpp>

#include "EASTL/utility.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset_registry/asset_registry.h"

namespace Blunder {

namespace {
uint64_t querySourceTimestamp(const std::filesystem::path& path) {
  std::error_code ec;
  const auto t = std::filesystem::last_write_time(path, ec);
  if (ec) {
    return 0;
  }
  return static_cast<uint64_t>(t.time_since_epoch().count());
}

const char* cgltfResultToString(cgltf_result result) {
  switch (result) {
    case cgltf_result_success:
      return "success";
    case cgltf_result_data_too_short:
      return "data_too_short";
    case cgltf_result_unknown_format:
      return "unknown_format";
    case cgltf_result_invalid_json:
      return "invalid_json";
    case cgltf_result_invalid_gltf:
      return "invalid_gltf";
    case cgltf_result_invalid_options:
      return "invalid_options";
    case cgltf_result_file_not_found:
      return "file_not_found";
    case cgltf_result_io_error:
      return "io_error";
    case cgltf_result_out_of_memory:
      return "out_of_memory";
    case cgltf_result_legacy_gltf:
      return "legacy_gltf";
    default:
      return "unknown";
  }
}

/// Legacy migration (Task 1.4): load Intermediate COLLADA via Assimp (Y-up → engine Z-up).
eastl::shared_ptr<MeshAsset> loadMeshFromColladaAssimp(
    const std::filesystem::path& absolute, const eastl::string& cache_key) {
  Assimp::Importer importer;
  const aiScene* scene = importer.ReadFile(
      absolute.string(),
      aiProcess_Triangulate | aiProcess_JoinIdenticalVertices |
          aiProcess_GenNormals | aiProcess_CalcTangentSpace |
          aiProcess_PreTransformVertices);
  if (!scene || !scene->mRootNode ||
      (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) != 0u ||
      scene->mNumMeshes == 0) {
    LOG_ERROR(
        "[AssetManager] loadMesh: Assimp failed to read COLLADA {}: {}",
        absolute.generic_string(), importer.GetErrorString());
    return nullptr;
  }

  const aiMesh* mesh = nullptr;
  for (unsigned int mesh_index = 0; mesh_index < scene->mNumMeshes;
       ++mesh_index) {
    const aiMesh* candidate = scene->mMeshes[mesh_index];
    if (candidate != nullptr && candidate->HasPositions() &&
        candidate->mNumFaces > 0 && candidate->mNumVertices > 0) {
      mesh = candidate;
      break;
    }
  }
  if (mesh == nullptr) {
    LOG_ERROR("[AssetManager] loadMesh: no usable mesh in COLLADA {}",
              absolute.generic_string());
    return nullptr;
  }

  eastl::vector<MeshVertex> vertices(mesh->mNumVertices);
  for (unsigned int vertex_index = 0; vertex_index < mesh->mNumVertices;
       ++vertex_index) {
    const aiVector3D& position = mesh->mVertices[vertex_index];
    vertices[vertex_index].position = transformPointGltfToEngine(
        glm::vec3(position.x, position.y, position.z));

    if (mesh->HasNormals()) {
      const aiVector3D& normal = mesh->mNormals[vertex_index];
      const Vec3 transformed_normal = transformDirectionGltfToEngine(
          glm::vec3(normal.x, normal.y, normal.z));
      const float normal_length = glm::length(transformed_normal);
      if (normal_length > 1e-6f) {
        vertices[vertex_index].normal = transformed_normal / normal_length;
      }
    }

    if (mesh->HasTextureCoords(0)) {
      const aiVector3D& uv = mesh->mTextureCoords[0][vertex_index];
      vertices[vertex_index].uv = glm::vec2(uv.x, uv.y);
    }

    if (mesh->HasTangentsAndBitangents()) {
      const aiVector3D& tangent = mesh->mTangents[vertex_index];
      const Vec3 tangent_xyz = transformDirectionGltfToEngine(
          glm::vec3(tangent.x, tangent.y, tangent.z));
      float handedness = 1.0f;
      if (mesh->HasNormals()) {
        const aiVector3D& bitangent = mesh->mBitangents[vertex_index];
        const Vec3 bitangent_xyz = transformDirectionGltfToEngine(
            glm::vec3(bitangent.x, bitangent.y, bitangent.z));
        const Vec3 normal_xyz = vertices[vertex_index].normal;
        if (glm::dot(glm::cross(normal_xyz, tangent_xyz), bitangent_xyz) <
            0.0f) {
          handedness = -1.0f;
        }
      }
      const float tangent_length = glm::length(tangent_xyz);
      if (tangent_length > 1e-6f) {
        vertices[vertex_index].tangent =
            glm::vec4(tangent_xyz / tangent_length, handedness);
      }
    }
  }

  eastl::vector<uint32_t> indices;
  indices.reserve(static_cast<size_t>(mesh->mNumFaces) * 3u);
  for (unsigned int face_index = 0; face_index < mesh->mNumFaces; ++face_index) {
    const aiFace& face = mesh->mFaces[face_index];
    if (face.mNumIndices != 3) {
      continue;
    }
    indices.push_back(face.mIndices[0]);
    indices.push_back(face.mIndices[1]);
    indices.push_back(face.mIndices[2]);
  }
  if (indices.empty()) {
    LOG_ERROR("[AssetManager] loadMesh: no triangle faces in COLLADA {}",
              absolute.generic_string());
    return nullptr;
  }

  Asset::Meta meta;
  meta.virtual_path = cache_key;
  meta.absolute_path = absolute;
  meta.source_timestamp = querySourceTimestamp(absolute);
  return eastl::make_shared<MeshAsset>(
      eastl::move(meta), eastl::move(vertices), eastl::move(indices));
}

bool relativePathEscapesRoot(const std::filesystem::path& relative_path) {
  for (const auto& part : relative_path.lexically_normal()) {
    if (part == ".") {
      continue;
    }
    return part == "..";
  }
  return false;
}

eastl::string buildGeneratedKey(const eastl::string& base_key, const char* kind,
                                size_t index) {
  char suffix[64];
  std::snprintf(suffix, sizeof(suffix), ".generated.%s.%zu", kind, index);

  eastl::string generated_key(base_key);
  generated_key.append(suffix);
  return generated_key;
}

bool startsWithPrefix(const eastl::string& path, const char* prefix) {
  const size_t prefix_length = std::strlen(prefix);
  if (path.size() < prefix_length) {
    return false;
  }
  return path.compare(0, prefix_length, prefix) == 0;
}

eastl::string stripPrefix(const eastl::string& path, const char* prefix) {
  const size_t prefix_length = std::strlen(prefix);
  if (startsWithPrefix(path, prefix)) {
    return eastl::string(path.c_str() + prefix_length);
  }
  return path;
}

eastl::string buildResourceVirtualPath(
    const std::filesystem::path& resources_root,
    const std::filesystem::path& source_path, const char* uri) {
  const std::filesystem::path candidate = std::filesystem::path(uri).is_absolute()
                                              ? std::filesystem::path(uri)
                                              : (source_path.parent_path() / uri);
  const std::filesystem::path normalized = candidate.lexically_normal();

  std::error_code ec;
  const std::filesystem::path relative =
      std::filesystem::relative(normalized, resources_root, ec);
  if (!ec && !relative.empty() && !relativePathEscapesRoot(relative)) {
    eastl::string virtual_path("resources/");
    virtual_path.append(relative.generic_string().c_str());
    return virtual_path;
  }

  return eastl::string(normalized.generic_string().c_str());
}

struct ResolvedContentPath {
  eastl::string canonical_key;
  std::filesystem::path absolute;
};

ResolvedContentPath resolveContentPath(FileSystem* file_system,
                                       const eastl::string& virtual_path,
                                       bool default_to_resources) {
  const eastl::string normalized_key =
      eastl::string(std::filesystem::path(virtual_path.c_str())
                        .lexically_normal()
                        .generic_string()
                        .c_str());

  ResolvedContentPath resolved{};
  resolved.canonical_key = normalized_key;

  if (startsWithPrefix(normalized_key, "resources/")) {
    const eastl::string relative = stripPrefix(normalized_key, "resources/");
    resolved.absolute = file_system->resolveResource(
        std::filesystem::path(relative.c_str()));
    return resolved;
  }

  if (startsWithPrefix(normalized_key, "assets/")) {
    const eastl::string relative = stripPrefix(normalized_key, "assets/");
    resolved.absolute =
        file_system->resolveAsset(std::filesystem::path(relative.c_str()));
    return resolved;
  }

  if (default_to_resources) {
    resolved.canonical_key = eastl::string("resources/");
    resolved.canonical_key.append(normalized_key);
    resolved.absolute = file_system->resolveResource(
        std::filesystem::path(normalized_key.c_str()));
  } else {
    resolved.canonical_key = eastl::string("assets/");
    resolved.canonical_key.append(normalized_key);
    resolved.absolute = file_system->resolveAsset(
        std::filesystem::path(normalized_key.c_str()));
  }
  return resolved;
}

bool parseMeshAssetSource(const eastl::string& json_text,
                          eastl::string& out_source) {
  const char* key = "\"source\"";
  const char* key_pos = std::strstr(json_text.c_str(), key);
  if (key_pos == nullptr) {
    return false;
  }

  const char* colon = std::strchr(key_pos + std::strlen(key), ':');
  if (colon == nullptr) {
    return false;
  }

  const char* quote_start = std::strchr(colon, '"');
  if (quote_start == nullptr) {
    return false;
  }
  ++quote_start;

  const char* quote_end = std::strchr(quote_start, '"');
  if (quote_end == nullptr || quote_end == quote_start) {
    return false;
  }

  out_source.assign(quote_start, static_cast<size_t>(quote_end - quote_start));
  return !out_source.empty();
}

bool endsWithSuffix(const eastl::string& value, const char* suffix) {
  const size_t suffix_length = std::strlen(suffix);
  if (value.size() < suffix_length) {
    return false;
  }
  return value.compare(value.size() - suffix_length, suffix_length, suffix) ==
         0;
}

bool isCookedAssetFresh(FileSystem* file_system, const std::filesystem::path& cooked_path,
                        const std::filesystem::path& meta_path,
                        const std::filesystem::path& source_path,
                        const std::filesystem::path& descriptor_path) {
  if (!file_system->exists(cooked_path) || !file_system->exists(meta_path)) {
    return false;
  }

  CookedAssetMeta meta{};
  if (!readCookMetaFile(meta_path, meta)) {
    return false;
  }

  const uint64_t source_mtime = file_system->lastWriteTime(source_path);
  const uint64_t descriptor_mtime = file_system->lastWriteTime(descriptor_path);
  return meta.source_mtime == source_mtime &&
         meta.descriptor_mtime == descriptor_mtime;
}

eastl::shared_ptr<MeshAsset> loadCookedMeshAsset(
    FileSystem* file_system, const eastl::string& descriptor_key,
    const std::filesystem::path& descriptor_absolute, const eastl::string& guid) {
  const std::filesystem::path cooked_path = cookedMeshPath(*file_system, guid);
  const std::filesystem::path meta_path = cookedMeshMetaPath(*file_system, guid);

  eastl::string yaml_text;
  if (!file_system->readText(descriptor_absolute, yaml_text)) {
    return nullptr;
  }

  MeshAssetDescriptor descriptor{};
  if (!AssetYaml::parseMeshDescriptor(yaml_text, descriptor)) {
    return nullptr;
  }

  const ResolvedContentPath source_resolved =
      resolveContentPath(file_system, descriptor.source, true);
  if (!isCookedAssetFresh(file_system, cooked_path, meta_path,
                          source_resolved.absolute, descriptor_absolute)) {
    return nullptr;
  }

  eastl::vector<MeshVertex> vertices;
  eastl::vector<uint32_t> indices;
  MeshSkinData skin_data;
  MeshletPayload meshlets;
  if (!readMeshCookFile(cooked_path, vertices, indices, &skin_data, &meshlets)) {
    return nullptr;
  }

  Asset::Meta meta;
  meta.virtual_path = descriptor_key;
  meta.absolute_path = descriptor_absolute;
  meta.source_timestamp = querySourceTimestamp(descriptor_absolute);

  eastl::shared_ptr<MeshAsset> asset;
  if (skin_data.isValid()) {
    asset = eastl::make_shared<MeshAsset>(
        eastl::move(meta), eastl::move(vertices), eastl::move(indices),
        AssetHandle{}, nullptr, eastl::move(skin_data), true);
  } else {
    asset = eastl::make_shared<MeshAsset>(
        eastl::move(meta), eastl::move(vertices), eastl::move(indices),
        AssetHandle{}, nullptr, MeshSkinData{}, true, eastl::move(meshlets));
  }
  LOG_DEBUG("[AssetManager] loaded cooked Mesh {} ({})", descriptor_key.c_str(),
           cooked_path.generic_string());
  return asset;
}

bool isDataUri(const char* uri) {
  return uri != nullptr && std::strncmp(uri, "data:", 5) == 0;
}

const cgltf_attribute* findPrimitiveAttribute(const cgltf_primitive& primitive,
                                              cgltf_attribute_type type,
                                              cgltf_int index = 0) {
  for (cgltf_size i = 0; i < primitive.attributes_count; ++i) {
    const cgltf_attribute& attribute = primitive.attributes[i];
    if (attribute.type == type && attribute.index == index) {
      return &attribute;
    }
  }
  return nullptr;
}

const cgltf_skin* findSkinForMeshIndex(const cgltf_data& data,
                                       size_t mesh_index) {
  if (mesh_index >= data.meshes_count) {
    return nullptr;
  }
  const cgltf_mesh& target_mesh = data.meshes[mesh_index];
  for (cgltf_size node_index = 0; node_index < data.nodes_count; ++node_index) {
    const cgltf_node& node = data.nodes[node_index];
    if (node.mesh == &target_mesh && node.skin != nullptr) {
      return node.skin;
    }
  }
  return nullptr;
}
}  // namespace

void AssetManager::initialize(const AssetManagerInitInfo& info) {
  if (m_is_initialized) {
    return;
  }

  if (info.file_system == nullptr) {
    LOG_FATAL("[AssetManager] initialize() requires a non-null FileSystem");
  }

  m_file_system = info.file_system;
  m_gltf_document_open_count = 0;
  m_material_import_rules.clear();
  if (!m_file_system->getProjectRoot().empty()) {
    const std::filesystem::path rules_path =
        m_file_system->getProjectRoot() / "material_import_rules.yaml";
    std::error_code ec;
    if (std::filesystem::is_regular_file(rules_path, ec)) {
      if (m_material_import_rules.loadFromFile(rules_path)) {
        LOG_INFO("[AssetManager] loaded {} material import rules from {}",
                 m_material_import_rules.material_rules.size(),
                 rules_path.generic_string());
      }
    }
  }
  m_is_initialized = true;
  LOG_INFO(
      "[AssetManager] initialized (assets: {}, resources: {})",
      m_file_system->getAssetRoot().generic_string(),
      m_file_system->getResourcesRoot().generic_string());
}

void AssetManager::shutdown() {
  if (!m_is_initialized) {
    return;
  }
  clearCache();
  m_pending_gltf_materials.clear();
  m_asset_compiler.reset();
  m_material_import_rules.clear();
  m_inside_cook_request = false;
  m_file_system = nullptr;
  m_is_initialized = false;
}

void AssetManager::setAssetCompiler(
    eastl::weak_ptr<AssetCompilerService> compiler) {
  m_asset_compiler = eastl::move(compiler);
}

void AssetManager::requestCookAfterFastPath(const eastl::string& guid) {
  if (guid.empty() || m_inside_cook_request) {
    return;
  }
  auto compiler = m_asset_compiler.lock();
  if (!compiler) {
    return;
  }
  // Sync cook for v1 is intentional: Intermediate is already loaded and will
  // be returned to the caller; the next load can prefer Final. Guard against
  // re-entrancy when cookMeshDescriptor loads the same descriptor path.
  m_inside_cook_request = true;
  (void)compiler->cookAsset(guid);
  m_inside_cook_request = false;
}

void AssetManager::queueDeferredGltfMaterial(
    const eastl::shared_ptr<MeshAsset>& mesh) {
  if (!mesh || mesh->getMaterialAsset()) {
    return;
  }
  m_pending_gltf_materials.push_back(mesh);
}

eastl::string AssetManager::meshDescriptorGuid(const MeshAsset& mesh) const {
  if (m_file_system == nullptr) {
    return {};
  }
  const std::filesystem::path& absolute = mesh.getAbsolutePath();
  if (absolute.empty()) {
    return {};
  }
  eastl::string yaml_text;
  if (!m_file_system->readText(absolute, yaml_text)) {
    return {};
  }
  MeshAssetDescriptor descriptor{};
  if (!AssetYaml::parseMeshDescriptor(yaml_text, descriptor)) {
    return {};
  }
  return descriptor.guid;
}

void AssetManager::writeCookedMeshMaterialSidecar(
    const eastl::shared_ptr<MeshAsset>& mesh, const eastl::string& guid) {
  if (!mesh || guid.empty() || m_file_system == nullptr) {
    return;
  }
  const eastl::shared_ptr<MaterialAsset>& material = mesh->getMaterialAsset();
  if (!material) {
    return;
  }
  MeshCookedMaterialSidecar sidecar{};
  sidecar.base_color_factor = material->getBaseColorFactor();
  sidecar.ambient = material->getAmbientColor();
  sidecar.diffuse = material->getDiffuseColor();
  sidecar.specular = material->getSpecularColor();
  sidecar.shininess = material->getShininess();
  sidecar.metallic_factor = material->getMetallicFactor();
  sidecar.roughness_factor = material->getRoughnessFactor();
  sidecar.alpha_mode = static_cast<uint32_t>(material->getAlphaMode());
  sidecar.alpha_cutoff = material->getAlphaCutoff();
  sidecar.double_sided = material->isDoubleSided();
  sidecar.unlit = material->isUnlit();
  sidecar.camera_fade = material->isCameraFadeEnabled();
  sidecar.paper_card = material->isPaperCard();
  sidecar.water_film = material->isWaterFilm();
  if (material->getBaseColorTextureAsset()) {
    sidecar.base_color_texture =
        material->getBaseColorTextureAsset()->getVirtualPath();
  }
  if (material->getMetallicRoughnessTextureAsset()) {
    sidecar.metallic_roughness_texture =
        material->getMetallicRoughnessTextureAsset()->getVirtualPath();
  }
  if (material->getNormalTextureAsset()) {
    sidecar.normal_texture = material->getNormalTextureAsset()->getVirtualPath();
  }
  if (material->getOcclusionTextureAsset()) {
    sidecar.occlusion_texture =
        material->getOcclusionTextureAsset()->getVirtualPath();
  }
  const std::filesystem::path path = cookedMeshMaterialPath(*m_file_system, guid);
  m_file_system->ensureParentDirectory(path);
  (void)m_file_system->writeText(
      path, AssetYaml::serializeMeshCookedMaterialSidecar(sidecar));
}

bool AssetManager::applyCookedMeshMaterialSidecar(
    const eastl::shared_ptr<MeshAsset>& mesh, const eastl::string& guid) {
  if (!mesh || guid.empty() || m_file_system == nullptr) {
    return false;
  }
  if (mesh->getMaterialAsset()) {
    return true;
  }
  const std::filesystem::path path = cookedMeshMaterialPath(*m_file_system, guid);
  if (!m_file_system->exists(path)) {
    return false;
  }
  eastl::string yaml_text;
  if (!m_file_system->readText(path, yaml_text)) {
    return false;
  }
  MeshCookedMaterialSidecar sidecar{};
  if (!AssetYaml::parseMeshCookedMaterialSidecar(yaml_text, sidecar)) {
    return false;
  }

  if (sidecar.base_color_texture.empty() &&
      !m_material_import_rules.rehydrate_empty_albedo_mesh_tokens.empty()) {
    bool rehydrate = m_material_import_rules.shouldRehydrateEmptyAlbedo(
        mesh->getVirtualPath().c_str());
    if (!rehydrate && !mesh->getAbsolutePath().empty()) {
      const auto abs = mesh->getAbsolutePath().generic_string();
      rehydrate = m_material_import_rules.shouldRehydrateEmptyAlbedo(abs.c_str());
    }
    if (!rehydrate) {
      eastl::string desc_yaml;
      MeshAssetDescriptor descriptor{};
      if (!mesh->getAbsolutePath().empty() &&
          m_file_system->readText(mesh->getAbsolutePath(), desc_yaml) &&
          AssetYaml::parseMeshDescriptor(desc_yaml, descriptor)) {
        rehydrate = m_material_import_rules.shouldRehydrateEmptyAlbedo(
            descriptor.source.c_str());
      }
    }
    if (rehydrate) {
      // Old sidecars stored empty albedo URIs for meshes remapped by project
      // material import rules, so re-hydrate from source.
      return false;
    }
  }

  const MaterialImportRuleEval eval = m_material_import_rules.evaluate(
      nullptr, sidecar.base_color_texture.c_str(),
      sidecar.metallic_roughness_texture.c_str());
  const bool roughness_only =
      !eval.roughness_only_exempt &&
      metallicRoughnessUriIsRoughnessOnly(
          sidecar.metallic_roughness_texture.c_str());
  if (sidecar.metallic_factor > 0.999f && roughness_only) {
    sidecar.metallic_factor = 0.0f;
  }

  auto loadSlot = [this](const eastl::string& virtual_path)
      -> eastl::shared_ptr<Texture2DAsset> {
    if (virtual_path.empty()) {
      return nullptr;
    }
    return bindTexture2D(virtual_path);
  };
  eastl::shared_ptr<Texture2DAsset> base_color =
      loadSlot(sidecar.base_color_texture);
  eastl::shared_ptr<Texture2DAsset> metallic_roughness =
      loadSlot(sidecar.metallic_roughness_texture);
  eastl::shared_ptr<Texture2DAsset> normal =
      textureUriIsPaperGrain(sidecar.normal_texture.c_str())
          ? nullptr
          : loadSlot(sidecar.normal_texture);
  eastl::shared_ptr<Texture2DAsset> occlusion =
      loadSlot(sidecar.occlusion_texture);
  AssetHandle base_color_handle;
  if (base_color) {
    base_color_handle =
        makeHandle(Asset::Type::Texture2D, base_color->getVirtualPath());
  }

  Asset::Meta material_meta;
  material_meta.virtual_path = mesh->getVirtualPath() + "#cooked_material";
  material_meta.absolute_path = mesh->getAbsolutePath();
  material_meta.source_timestamp = mesh->getSourceTimestamp();
  auto material = eastl::make_shared<MaterialAsset>(
      eastl::move(material_meta), sidecar.base_color_factor, base_color_handle,
      eastl::move(base_color), eastl::move(metallic_roughness),
      eastl::move(normal), eastl::move(occlusion), sidecar.ambient,
      sidecar.diffuse, sidecar.specular, sidecar.shininess,
      sidecar.metallic_factor, sidecar.roughness_factor,
      static_cast<cgltf_alpha_mode>(sidecar.alpha_mode), sidecar.alpha_cutoff,
      sidecar.double_sided, sidecar.unlit);
  material->setCameraFadeEnabled(sidecar.camera_fade);
  if (eval.has_double_sided && eval.double_sided) {
    material->setDoubleSided(true);
  }
  const bool water_film = sidecar.water_film || eval.water_film;
  if (water_film) {
    material->applyWaterSurfaceFilmRules(
        sidecar.promote_water_to_opaque || eval.promote_water_to_opaque);
  } else if (sidecar.paper_card || eval.paper_card ||
             textureUriIsPaperGrain(sidecar.normal_texture.c_str()) ||
             roughness_only) {
    material->markPaperCard();
  }
  material->promoteOpaqueTexturedBlendToMask();
  mesh->setMaterialAsset(eastl::move(material));
  if (!sidecar.base_color_texture.empty() && mesh->getMaterialAsset() &&
      !mesh->getMaterialAsset()->hasBaseColorTexture()) {
    mesh->setMaterialAsset(nullptr);
    return false;
  }
  return mesh->getMaterialAsset() != nullptr;
}

void AssetManager::adoptStreamedMesh(const eastl::shared_ptr<MeshAsset>& mesh,
                                     const eastl::string& guid) {
  if (!m_is_initialized || !mesh) {
    return;
  }
  const eastl::string key = canonicalKey(mesh->getVirtualPath());
  if (!key.empty()) {
    m_mesh_cache[key] = mesh;
  }
  if (!guid.empty() && applyCookedMeshMaterialSidecar(mesh, guid)) {
    return;
  }
  // New primitive Mesh yaml (pond underwater, creek water, …) has no sidecar
  // yet. MeshLoader only reads vertices; without this bind the hole stays
  // untextured and the Godot pond_underwater.png never shows.
  if (!hydrateMeshGltfMaterial(mesh)) {
    queueDeferredGltfMaterial(mesh);
  }
}

bool AssetManager::hydrateMeshGltfMaterial(
    const eastl::shared_ptr<MeshAsset>& mesh) {
  if (!mesh) {
    return false;
  }
  const eastl::string guid = meshDescriptorGuid(*mesh);
  if (mesh->getMaterialAsset()) {
    writeCookedMeshMaterialSidecar(mesh, guid);
    return true;
  }
  if (applyCookedMeshMaterialSidecar(mesh, guid)) {
    return true;
  }

  eastl::string gltf_virtual;
  if (!resolveGltfSourcePath(mesh->getVirtualPath(), gltf_virtual)) {
    return false;
  }

  uint32_t mesh_index = 0;
  uint32_t primitive_index = 0;
  MeshAssetDescriptor descriptor{};
  eastl::string yaml_text;
  if (!mesh->getAbsolutePath().empty() &&
      m_file_system->readText(mesh->getAbsolutePath(), yaml_text) &&
      AssetYaml::parseMeshDescriptor(yaml_text, descriptor)) {
    mesh_index = descriptor.import.mesh_index;
    primitive_index = descriptor.import.primitive_index;
  }

  GltfImportDocument document{};
  if (!openGltfImportDocument(gltf_virtual, document) ||
      document.data == nullptr) {
    return false;
  }

  eastl::shared_ptr<MaterialAsset> material;
  eastl::shared_ptr<MaterialAsset> textured;
  cgltf_data* data = document.data;
  const auto tryLoadPrimitiveMaterial =
      [&](size_t candidate_mesh, size_t candidate_prim) {
        if (candidate_mesh >= static_cast<size_t>(data->meshes_count)) {
          return;
        }
        const cgltf_mesh& gltf_mesh = data->meshes[candidate_mesh];
        if (candidate_prim >= static_cast<size_t>(gltf_mesh.primitives_count)) {
          return;
        }
        const cgltf_primitive& primitive = gltf_mesh.primitives[candidate_prim];
        if (primitive.material == nullptr) {
          return;
        }
        const size_t material_index =
            static_cast<size_t>(primitive.material - data->materials);
        eastl::shared_ptr<MaterialAsset> candidate = loadGltfMaterial(
            data, material_index, document.absolute, document.canonical_key);
        if (!candidate) {
          return;
        }
        if (!material) {
          material = candidate;
        }
        if (candidate->hasBaseColorTexture()) {
          textured = candidate;
        }
      };

  tryLoadPrimitiveMaterial(static_cast<size_t>(mesh_index),
                           static_cast<size_t>(primitive_index));
  if (!material) {
    for (cgltf_size gi = 0; gi < data->meshes_count && !textured; ++gi) {
      const cgltf_mesh& gltf_mesh = data->meshes[gi];
      for (cgltf_size primitive_i = 0;
           primitive_i < gltf_mesh.primitives_count && !textured;
           ++primitive_i) {
        tryLoadPrimitiveMaterial(static_cast<size_t>(gi),
                                 static_cast<size_t>(primitive_i));
      }
    }
  }
  closeGltfImportDocument(document);
  if (textured) {
    material = textured;
  }
  if (!material) {
    return false;
  }
  mesh->setMaterialAsset(eastl::move(material));
  writeCookedMeshMaterialSidecar(mesh, guid);
  return true;
}

size_t AssetManager::tickDeferredGltfMaterials(uint32_t max_items) {
  size_t hydrated = 0;
  while (hydrated < max_items && !m_pending_gltf_materials.empty()) {
    eastl::shared_ptr<MeshAsset> mesh = m_pending_gltf_materials.front().lock();
    m_pending_gltf_materials.erase(m_pending_gltf_materials.begin());
    if (!mesh || mesh->getMaterialAsset()) {
      continue;
    }
    if (hydrateMeshGltfMaterial(mesh)) {
      ++hydrated;
    }
  }
  return hydrated;
}

eastl::shared_ptr<Texture2DAsset> AssetManager::bindTexture2D(
    const eastl::string& virtual_path) {
  if (!m_is_initialized || virtual_path.empty() || m_file_system == nullptr) {
    return nullptr;
  }
  const eastl::string request_key = canonicalKey(virtual_path);
  if (auto it = m_texture_cache.find(request_key); it != m_texture_cache.end()) {
    if (auto cached = it->second.lock()) {
      return cached;
    }
    m_texture_cache.erase(it);
  }
  const ResolvedContentPath resolved =
      resolveContentPath(m_file_system, virtual_path, true);
  const eastl::string& key = resolved.canonical_key;
  if (auto it = m_texture_cache.find(key); it != m_texture_cache.end()) {
    if (auto cached = it->second.lock()) {
      return cached;
    }
    m_texture_cache.erase(it);
  }
  if (!m_file_system->exists(resolved.absolute)) {
    LOG_ERROR("[AssetManager] bindTexture2D: missing {}",
              resolved.absolute.generic_string());
    return nullptr;
  }
  Asset::Meta meta;
  meta.virtual_path = key;
  meta.absolute_path = resolved.absolute;
  meta.source_timestamp = querySourceTimestamp(resolved.absolute);
  auto asset = eastl::make_shared<Texture2DAsset>(eastl::move(meta), 0u, 0u, 4u,
                                                  eastl::vector<uint8_t>{});
  m_texture_cache[key] = asset;
  return asset;
}

eastl::shared_ptr<Texture2DAsset> AssetManager::loadTexture2D(
    const eastl::string& virtual_path) {
  if (!m_is_initialized) {
    LOG_ERROR("[AssetManager] loadTexture2D before initialize()");
    return nullptr;
  }
  if (virtual_path.empty()) {
    LOG_ERROR("[AssetManager] loadTexture2D: empty path");
    return nullptr;
  }

  const eastl::string request_key = canonicalKey(virtual_path);
  if (endsWithSuffix(request_key, ".texture.yaml")) {
    const ResolvedContentPath descriptor_path =
        resolveContentPath(m_file_system, virtual_path, false);
    eastl::string yaml_text;
    if (!m_file_system->readText(descriptor_path.absolute, yaml_text)) {
      LOG_ERROR("[AssetManager] loadTexture2D: cannot read texture descriptor {}",
                descriptor_path.absolute.generic_string());
      return nullptr;
    }

    TextureAssetDescriptor descriptor{};
    if (!AssetYaml::parseTextureDescriptor(yaml_text, descriptor)) {
      LOG_ERROR("[AssetManager] loadTexture2D: invalid texture descriptor {}",
                descriptor_path.absolute.generic_string());
      return nullptr;
    }

    const eastl::string& key = descriptor_path.canonical_key;
    if (auto it = m_texture_cache.find(key); it != m_texture_cache.end()) {
      if (auto cached = it->second.lock()) {
        return cached;
      }
      m_texture_cache.erase(it);
    }

    const std::filesystem::path cooked_path =
        cookedTexturePath(*m_file_system, descriptor.guid);
    const std::filesystem::path meta_path =
        cookedTextureMetaPath(*m_file_system, descriptor.guid);
    const ResolvedContentPath source_resolved =
        resolveContentPath(m_file_system, descriptor.source, true);

    if (isCookedAssetFresh(m_file_system, cooked_path, meta_path,
                           source_resolved.absolute, descriptor_path.absolute)) {
      uint32_t width = 0;
      uint32_t height = 0;
      eastl::vector<uint8_t> pixels;
      if (readTextureCookFile(cooked_path, width, height, pixels)) {
        Asset::Meta meta;
        meta.virtual_path = key;
        meta.absolute_path = descriptor_path.absolute;
        meta.source_timestamp = querySourceTimestamp(descriptor_path.absolute);
        auto asset = eastl::make_shared<Texture2DAsset>(
            eastl::move(meta), width, height, 4u, eastl::move(pixels));
        m_texture_cache[key] = asset;
        LOG_INFO("[AssetManager] loaded cooked Texture2D {} ({})", key.c_str(),
                 cooked_path.generic_string());
        return asset;
      }
    }

    LOG_WARN(
        "[AssetManager] cooked texture missing/stale for {}, Fast Path "
        "Intermediate + request Cook",
        key.c_str());
    eastl::shared_ptr<Texture2DAsset> intermediate =
        loadTexture2D(descriptor.source);
    if (intermediate) {
      requestCookAfterFastPath(descriptor.guid);
    }
    return intermediate;
  }

  const ResolvedContentPath resolved =
      resolveContentPath(m_file_system, virtual_path, true);
  const eastl::string& key = resolved.canonical_key;
  if (auto it = m_texture_cache.find(key);
      it != m_texture_cache.end()) {
    if (auto cached = it->second.lock()) {
      return cached;
    }
    m_texture_cache.erase(it);
  }

  const auto& absolute = resolved.absolute;

  eastl::vector<uint8_t> bytes;
  if (!m_file_system->readBinary(absolute, bytes)) {
    LOG_ERROR("[AssetManager] loadTexture2D: cannot read {}",
              absolute.generic_string());
    return nullptr;
  }

  int width = 0;
  int height = 0;
  int channels = 0;
  // Always decode to 4 channels (RGBA8) so the GPU upload path stays uniform.
  stbi_uc* decoded = stbi_load_from_memory(
      bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels,
      STBI_rgb_alpha);

  if (decoded == nullptr) {
    LOG_ERROR("[AssetManager] loadTexture2D: stb_image failed for {} ({})",
              absolute.generic_string(),
              stbi_failure_reason() ? stbi_failure_reason() : "unknown");
    return nullptr;
  }

  const size_t pixel_byte_size =
      static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
  eastl::vector<uint8_t> pixels(pixel_byte_size);
  std::memcpy(pixels.data(), decoded, pixel_byte_size);
  stbi_image_free(decoded);

  Asset::Meta meta;
  meta.virtual_path = key;
  meta.absolute_path = absolute;
  meta.source_timestamp = querySourceTimestamp(absolute);
  auto asset = eastl::make_shared<Texture2DAsset>(
      eastl::move(meta), static_cast<uint32_t>(width),
      static_cast<uint32_t>(height), 4u, eastl::move(pixels));

  m_texture_cache[key] = asset;

  LOG_INFO("[AssetManager] loaded Texture2D {} (resolved: {}, {}x{}, src_channels={})",
           key.c_str(), absolute.generic_string(), width, height, channels);
  return asset;
}

eastl::shared_ptr<ShaderAsset> AssetManager::loadShader(
    const eastl::string& virtual_path) {
  if (!m_is_initialized) {
    LOG_ERROR("[AssetManager] loadShader before initialize()");
    return nullptr;
  }
  if (virtual_path.empty()) {
    LOG_ERROR("[AssetManager] loadShader: empty path");
    return nullptr;
  }

  const eastl::string key = canonicalKey(virtual_path);
  if (auto it = m_shader_cache.find(key); it != m_shader_cache.end()) {
    if (auto cached = it->second.lock()) {
      return cached;
    }
    m_shader_cache.erase(it);
  }

  const auto absolute =
      m_file_system->resolveShader(std::filesystem::path(key.c_str()));
  eastl::vector<uint8_t> bytes;
  if (!m_file_system->readBinary(absolute, bytes)) {
    LOG_ERROR("[AssetManager] loadShader: cannot read {}",
              absolute.generic_string());
    return nullptr;
  }

  ShaderAsset::Stage stage = ShaderAsset::Stage::Unknown;
  const eastl::string ext = eastl::string(absolute.extension().generic_string().c_str());
  if (ext == ".vert") {
    stage = ShaderAsset::Stage::Vertex;
  } else if (ext == ".frag") {
    stage = ShaderAsset::Stage::Fragment;
  } else if (ext == ".comp") {
    stage = ShaderAsset::Stage::Compute;
  }

  Asset::Meta meta;
  meta.virtual_path = key;
  meta.absolute_path = absolute;
  meta.source_timestamp = querySourceTimestamp(absolute);
  auto asset =
      eastl::make_shared<ShaderAsset>(eastl::move(meta), stage, eastl::move(bytes));
  m_shader_cache[key] = asset;
  LOG_INFO("[AssetManager] loaded Shader {} (resolved: {}, bytes={})",
           key.c_str(), absolute.generic_string(), asset->getByteSize());
  return asset;
}

eastl::shared_ptr<SceneAsset> AssetManager::loadScene(
    const eastl::string& virtual_path) {
  if (!m_is_initialized) {
    LOG_ERROR("[AssetManager] loadScene before initialize()");
    return nullptr;
  }
  if (virtual_path.empty()) {
    LOG_ERROR("[AssetManager] loadScene: empty path");
    return nullptr;
  }

  const eastl::string request_key = canonicalKey(virtual_path);
  const ResolvedContentPath resolved =
      resolveContentPath(m_file_system, virtual_path, false);
  const eastl::string& key = resolved.canonical_key;

  if (auto it = m_scene_cache.find(key); it != m_scene_cache.end()) {
    if (auto cached = it->second.lock()) {
      return cached;
    }
    m_scene_cache.erase(it);
  }

  const auto& absolute = resolved.absolute;
  AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
  if (registry != nullptr) {
    (void)registry->ensureSceneAssetRegistered(key);
  }

  eastl::string json_text;
  if (!m_file_system->readText(absolute, json_text)) {
    LOG_ERROR("[AssetManager] loadScene: cannot read {}",
              absolute.generic_string());
    return nullptr;
  }

  // Index the file text before building the Scene entity tree, so a field
  // can be addressed from the original bytes.
  auto document = eastl::make_shared<SceneDocument>();
  if (!document->open(json_text)) {
    LOG_WARN("[AssetManager] scene index skipped for {} (file still opens)",
             absolute.generic_string().c_str());
    document.reset();
  }

  Scene scene;
  if (!SceneSerializer::deserialize(json_text, scene, registry)) {
    LOG_ERROR("[AssetManager] loadScene: deserialize failed for {}",
              absolute.generic_string());
    return nullptr;
  }

  scene.setName(eastl::string(absolute.stem().generic_string().c_str()));

  Asset::Meta meta;
  meta.virtual_path = key;
  meta.absolute_path = absolute;
  meta.source_timestamp = querySourceTimestamp(absolute);
  auto asset = eastl::make_shared<SceneAsset>(eastl::move(meta), eastl::move(scene));
  asset->setDocument(eastl::move(document));
  m_scene_cache[key] = asset;

  LOG_INFO("[AssetManager] loaded Scene {} (resolved: {}, entities={})",
           key.c_str(), absolute.generic_string(),
           asset->getScene().getEntities().size());
  return asset;
}

eastl::string AssetManager::resolveGuidPath(
    const eastl::string& guid, const AssetRegistry& registry) const {
  if (guid.empty()) {
    return eastl::string();
  }
  return registry.resolveGuid(guid);
}

eastl::shared_ptr<MeshAsset> AssetManager::loadMeshByGuid(
    const eastl::string& guid, const AssetRegistry& registry) {
  const eastl::string path = resolveGuidPath(guid, registry);
  if (path.empty()) {
    LOG_ERROR("[AssetManager] loadMeshByGuid: unknown guid {}", guid.c_str());
    return nullptr;
  }
  return loadMesh(path);
}

eastl::shared_ptr<Texture2DAsset> AssetManager::loadTexture2DByGuid(
    const eastl::string& guid, const AssetRegistry& registry) {
  const eastl::string path = resolveGuidPath(guid, registry);
  if (path.empty()) {
    LOG_ERROR("[AssetManager] loadTexture2DByGuid: unknown guid {}",
              guid.c_str());
    return nullptr;
  }
  return loadTexture2D(path);
}

eastl::shared_ptr<SceneAsset> AssetManager::loadSceneByGuid(
    const eastl::string& guid, const AssetRegistry& registry) {
  const eastl::string path = resolveGuidPath(guid, registry);
  if (path.empty()) {
    LOG_ERROR("[AssetManager] loadSceneByGuid: unknown guid {}", guid.c_str());
    return nullptr;
  }
  return loadScene(path);
}

bool AssetManager::resolveGltfSourcePath(const eastl::string& virtual_path,
                                         eastl::string& out_gltf_source) const {
  out_gltf_source.clear();
  if (!m_is_initialized || virtual_path.empty()) {
    return false;
  }

  eastl::string request_key = canonicalKey(virtual_path);
  const char* mesh_frag = std::strstr(request_key.c_str(), "#mesh");
  if (mesh_frag != nullptr) {
    request_key = eastl::string(
        request_key.c_str(),
        static_cast<size_t>(mesh_frag - request_key.c_str()));
  }
  if (endsWithSuffix(request_key, ".mesh.yaml")) {
    const ResolvedContentPath descriptor_path =
        resolveContentPath(m_file_system, virtual_path, false);
    eastl::string yaml_text;
    if (!m_file_system->readText(descriptor_path.absolute, yaml_text)) {
      LOG_ERROR("[AssetManager] resolveGltfSourcePath: cannot read {}",
                descriptor_path.absolute.generic_string());
      return false;
    }
    if (!AssetYaml::parseSourceField(yaml_text, out_gltf_source)) {
      LOG_ERROR("[AssetManager] resolveGltfSourcePath: missing source in {}",
                descriptor_path.absolute.generic_string());
      return false;
    }
    return true;
  }

  if (endsWithSuffix(request_key, ".mesh.asset")) {
    const ResolvedContentPath descriptor_path =
        resolveContentPath(m_file_system, virtual_path, false);
    eastl::string descriptor_text;
    if (!m_file_system->readText(descriptor_path.absolute, descriptor_text)) {
      LOG_ERROR("[AssetManager] resolveGltfSourcePath: cannot read {}",
                descriptor_path.absolute.generic_string());
      return false;
    }
    if (!parseMeshAssetSource(descriptor_text, out_gltf_source)) {
      LOG_ERROR("[AssetManager] resolveGltfSourcePath: missing source in {}",
                descriptor_path.absolute.generic_string());
      return false;
    }
    return true;
  }

  if (endsWithSuffix(request_key, ".gltf") || endsWithSuffix(request_key, ".glb")) {
    out_gltf_source = request_key;
    return true;
  }

  LOG_ERROR("[AssetManager] resolveGltfSourcePath: unsupported path {}", virtual_path.c_str());
  return false;
}

bool AssetManager::openGltfDocumentRaw(const eastl::string& virtual_path,
                                       GltfImportDocument& out_document) {
  out_document = {};
  if (!m_is_initialized || virtual_path.empty()) {
    return false;
  }

  const ResolvedContentPath resolved =
      resolveContentPath(m_file_system, virtual_path, true);
  const eastl::string mesh_extension(
      resolved.absolute.extension().generic_string().c_str());
  if (mesh_extension != ".gltf" && mesh_extension != ".glb") {
    LOG_ERROR("[AssetManager] openGltfDocumentRaw: unsupported format {}",
              resolved.absolute.generic_string());
    return false;
  }

  eastl::vector<uint8_t> bytes;
  if (!m_file_system->readBinary(resolved.absolute, bytes)) {
    LOG_ERROR("[AssetManager] openGltfDocumentRaw: cannot read {}",
              resolved.absolute.generic_string());
    return false;
  }

  cgltf_options options{};
  cgltf_data* data = nullptr;
  const cgltf_result parse_result =
      cgltf_parse(&options, bytes.data(), bytes.size(), &data);
  if (parse_result != cgltf_result_success || data == nullptr) {
    LOG_ERROR("[AssetManager] openGltfDocumentRaw: cgltf_parse failed for {} ({})",
              resolved.absolute.generic_string(), cgltfResultToString(parse_result));
    return false;
  }

  const std::string absolute_string = resolved.absolute.string();
  const cgltf_result buffer_result =
      cgltf_load_buffers(&options, data, absolute_string.c_str());
  if (buffer_result != cgltf_result_success) {
    cgltf_free(data);
    LOG_ERROR(
        "[AssetManager] openGltfDocumentRaw: cgltf_load_buffers failed for {} ({})",
        resolved.absolute.generic_string(), cgltfResultToString(buffer_result));
    return false;
  }

  const cgltf_result validate_result = cgltf_validate(data);
  if (validate_result != cgltf_result_success) {
    cgltf_free(data);
    LOG_ERROR(
        "[AssetManager] openGltfDocumentRaw: cgltf_validate failed for {} ({})",
        resolved.absolute.generic_string(), cgltfResultToString(validate_result));
    return false;
  }

  out_document.absolute = resolved.absolute;
  out_document.canonical_key = resolved.canonical_key;
  out_document.data = data;
  return true;
}

bool AssetManager::openGltfImportDocument(const eastl::string& virtual_path,
                                          GltfImportDocument& out_document) {
  if (!openGltfDocumentRaw(virtual_path, out_document)) {
    return false;
  }
  ++m_gltf_document_open_count;
  return true;
}

void AssetManager::closeGltfImportDocument(GltfImportDocument& document) {
  if (document.data != nullptr) {
    cgltf_free(document.data);
    document.data = nullptr;
  }
}

eastl::shared_ptr<MeshAsset> AssetManager::loadMesh(
    const eastl::string& virtual_path) {
  if (!m_is_initialized) {
    LOG_ERROR("[AssetManager] loadMesh before initialize()");
    return nullptr;
  }
  if (virtual_path.empty()) {
    LOG_ERROR("[AssetManager] loadMesh: empty path");
    return nullptr;
  }

  const eastl::string request_key = canonicalKey(virtual_path);
  if (endsWithSuffix(request_key, ".mesh.yaml")) {
    const ResolvedContentPath descriptor_path =
        resolveContentPath(m_file_system, virtual_path, false);
    const eastl::string& key = descriptor_path.canonical_key;
    if (auto it = m_mesh_cache.find(key); it != m_mesh_cache.end()) {
      if (auto cached = it->second.lock()) {
        return cached;
      }
      m_mesh_cache.erase(it);
    }

    eastl::string yaml_text;
    if (!m_file_system->readText(descriptor_path.absolute, yaml_text)) {
      LOG_ERROR("[AssetManager] loadMesh: cannot read mesh descriptor {}",
                descriptor_path.absolute.generic_string());
      return nullptr;
    }

    MeshAssetDescriptor descriptor{};
    if (!AssetYaml::parseMeshDescriptor(yaml_text, descriptor)) {
      LOG_ERROR("[AssetManager] loadMesh: invalid mesh descriptor {}",
                descriptor_path.absolute.generic_string());
      return nullptr;
    }

    eastl::shared_ptr<MeshAsset> loaded = loadCookedMeshAsset(
        m_file_system, key, descriptor_path.absolute, descriptor.guid);
    if (!loaded) {
      LOG_WARN(
          "[AssetManager] cooked mesh missing/stale for {}, Fast Path "
          "Intermediate + request Cook",
          key.c_str());
      GltfImportDocument document{};
      if (openGltfDocumentRaw(descriptor.source, document) &&
          document.data != nullptr) {
        const cgltf_skin* skin = findSkinForMeshIndex(
            *document.data, static_cast<size_t>(descriptor.import.mesh_index));
        loaded = loadMeshPrimitive(
            document.data, static_cast<size_t>(descriptor.import.mesh_index),
            static_cast<size_t>(descriptor.import.primitive_index),
            document.absolute, document.canonical_key, skin);
        closeGltfImportDocument(document);
      }
      if (loaded) {
        requestCookAfterFastPath(descriptor.guid);
      } else if (endsWithSuffix(canonicalKey(descriptor.source), ".dae")) {
        // ADR 0019 fail-soft: keep legacy COLLADA descriptors loadable via Assimp.
        loaded = loadMesh(descriptor.source);
      }
    }
    if (!loaded) {
      return nullptr;
    }
    const AssetRegistry* registry =
        g_runtime_global_context.m_asset_registry.get();
    eastl::shared_ptr<MeshAsset> yaml_mesh = instantiateMeshWithMaterialOverride(
        loaded, descriptor, this, registry);
    if (yaml_mesh && descriptor.import.materials &&
        !yaml_mesh->getMaterialAsset()) {
      if (!hydrateMeshGltfMaterial(yaml_mesh)) {
        queueDeferredGltfMaterial(yaml_mesh);
      }
    }
    m_mesh_cache[key] = yaml_mesh;
    return yaml_mesh;
  }
  if (endsWithSuffix(request_key, ".mesh.asset")) {
    const ResolvedContentPath descriptor_path =
        resolveContentPath(m_file_system, virtual_path, false);
    eastl::string descriptor_text;
    if (!m_file_system->readText(descriptor_path.absolute, descriptor_text)) {
      LOG_ERROR("[AssetManager] loadMesh: cannot read mesh descriptor {}",
                descriptor_path.absolute.generic_string());
      return nullptr;
    }

    eastl::string source_path;
    if (!parseMeshAssetSource(descriptor_text, source_path)) {
      LOG_ERROR("[AssetManager] loadMesh: missing source in {}",
                descriptor_path.absolute.generic_string());
      return nullptr;
    }
    LOG_WARN(
        "[AssetManager] legacy .mesh.asset descriptor {} — migrate to .mesh.yaml",
        descriptor_path.absolute.generic_string());
    return loadMesh(source_path);
  }

  const ResolvedContentPath resolved =
      resolveContentPath(m_file_system, virtual_path, true);
  const eastl::string& key = resolved.canonical_key;
  if (auto it = m_mesh_cache.find(key); it != m_mesh_cache.end()) {
    if (auto cached = it->second.lock()) {
      return cached;
    }
    m_mesh_cache.erase(it);
  }

  const auto& absolute = resolved.absolute;
  const eastl::string mesh_extension(
      absolute.extension().generic_string().c_str());

  // Intermediate glTF/GLB (ADR 0019): cgltf. Legacy COLLADA migration: Assimp.
  if (mesh_extension == ".gltf" || mesh_extension == ".glb") {
    eastl::vector<uint8_t> bytes;
    if (!m_file_system->readBinary(absolute, bytes)) {
      LOG_ERROR("[AssetManager] loadMesh: cannot read {}",
                absolute.generic_string());
      return nullptr;
    }

    cgltf_options options{};
    cgltf_data* data = nullptr;
    const auto fail_mesh_load = [&](const char* format,
                                    auto&&... args) -> eastl::shared_ptr<MeshAsset> {
      LOG_ERROR("{}", fmt::vformat(fmt::string_view(format),
                                    fmt::make_format_args(args...)));
      if (data != nullptr) {
        cgltf_free(data);
        data = nullptr;
      }
      return nullptr;
    };

    const cgltf_result parse_result =
        cgltf_parse(&options, bytes.data(), bytes.size(), &data);
    if (parse_result != cgltf_result_success || data == nullptr) {
      return fail_mesh_load(
          "[AssetManager] loadMesh: cgltf_parse failed for {} ({})",
          absolute.generic_string(), cgltfResultToString(parse_result));
    }

    const std::string absolute_string = absolute.string();
    const cgltf_result buffer_result =
        cgltf_load_buffers(&options, data, absolute_string.c_str());
    if (buffer_result != cgltf_result_success) {
      return fail_mesh_load(
          "[AssetManager] loadMesh: cgltf_load_buffers failed for {} ({})",
          absolute.generic_string(), cgltfResultToString(buffer_result));
    }

    const cgltf_result validate_result = cgltf_validate(data);
    if (validate_result != cgltf_result_success) {
      return fail_mesh_load(
          "[AssetManager] loadMesh: cgltf_validate failed for {} ({})",
          absolute.generic_string(), cgltfResultToString(validate_result));
    }

    size_t selected_mesh_index = 0;
    size_t selected_primitive_index = 0;
    bool found_primitive = false;
    for (cgltf_size mesh_index = 0; mesh_index < data->meshes_count; ++mesh_index) {
      const cgltf_mesh& mesh = data->meshes[mesh_index];
      for (cgltf_size primitive_index = 0;
           primitive_index < mesh.primitives_count; ++primitive_index) {
        if (!found_primitive) {
          selected_mesh_index = static_cast<size_t>(mesh_index);
          selected_primitive_index = static_cast<size_t>(primitive_index);
          found_primitive = true;
          break;
        }
      }
      if (found_primitive) {
        break;
      }
    }

    if (!found_primitive) {
      return fail_mesh_load(
          "[AssetManager] loadMesh: no mesh primitives found in {}",
          absolute.generic_string());
    }

    const cgltf_skin* skin =
        findSkinForMeshIndex(*data, selected_mesh_index);
    const eastl::shared_ptr<MeshAsset> loaded = loadMeshPrimitive(
        data, selected_mesh_index, selected_primitive_index, absolute, key, skin);
    cgltf_free(data);
    if (loaded) {
      m_mesh_cache[key] = loaded;
      LOG_INFO(
          "[AssetManager] loaded Mesh {} (glTF cgltf: {}, mesh_index={}, "
          "primitive_index={})",
          key.c_str(), absolute.generic_string(), selected_mesh_index,
          selected_primitive_index);
    }
    return loaded;
  }

  if (mesh_extension == ".dae") {
    eastl::shared_ptr<MeshAsset> loaded =
        loadMeshFromColladaAssimp(absolute, key);
    if (loaded) {
      m_mesh_cache[key] = loaded;
      LOG_INFO("[AssetManager] loaded Mesh {} (legacy COLLADA Assimp: {})",
               key.c_str(), absolute.generic_string());
    }
    return loaded;
  }

  LOG_ERROR("[AssetManager] loadMesh: unsupported mesh format {} for {}",
            mesh_extension.c_str(), absolute.generic_string());
  return nullptr;
}

AssetHandle AssetManager::makeHandle(Asset::Type type,
                                     const eastl::string& virtual_path) const {
  AssetHandle handle;
  handle.type = type;
  handle.key = canonicalKey(virtual_path);
  handle.generation = 0;
  return handle;
}

eastl::shared_ptr<Asset> AssetManager::get(const AssetHandle& handle) const {
  if (!handle.isValid()) {
    return nullptr;
  }

  switch (handle.type) {
    case Asset::Type::Texture2D: {
      auto it = m_texture_cache.find(handle.key);
      if (it == m_texture_cache.end()) {
        return nullptr;
      }
      auto ptr = it->second.lock();
      if (!ptr) {
        return nullptr;
      }
      return eastl::static_pointer_cast<Asset>(ptr);
    }
    case Asset::Type::Shader: {
      auto it = m_shader_cache.find(handle.key);
      if (it == m_shader_cache.end()) {
        return nullptr;
      }
      auto ptr = it->second.lock();
      if (!ptr) {
        return nullptr;
      }
      return eastl::static_pointer_cast<Asset>(ptr);
    }
    case Asset::Type::Mesh: {
      auto it = m_mesh_cache.find(handle.key);
      if (it == m_mesh_cache.end()) {
        return nullptr;
      }
      auto ptr = it->second.lock();
      if (!ptr) {
        return nullptr;
      }
      return eastl::static_pointer_cast<Asset>(ptr);
    }
    case Asset::Type::Material: {
      auto it = m_material_cache.find(handle.key);
      if (it == m_material_cache.end()) {
        return nullptr;
      }
      auto ptr = it->second.lock();
      if (!ptr) {
        return nullptr;
      }
      return eastl::static_pointer_cast<Asset>(ptr);
    }
    case Asset::Type::Scene: {
      auto it = m_scene_cache.find(handle.key);
      if (it == m_scene_cache.end()) {
        return nullptr;
      }
      auto ptr = it->second.lock();
      if (!ptr) {
        return nullptr;
      }
      return eastl::static_pointer_cast<Asset>(ptr);
    }
    default:
      return nullptr;
  }
}

void AssetManager::garbageCollect() {
  for (auto it = m_texture_cache.begin(); it != m_texture_cache.end();) {
    if (it->second.expired()) {
      it = m_texture_cache.erase(it);
    } else {
      ++it;
    }
  }
  for (auto it = m_shader_cache.begin(); it != m_shader_cache.end();) {
    if (it->second.expired()) {
      it = m_shader_cache.erase(it);
    } else {
      ++it;
    }
  }
  for (auto it = m_mesh_cache.begin(); it != m_mesh_cache.end();) {
    if (it->second.expired()) {
      it = m_mesh_cache.erase(it);
    } else {
      ++it;
    }
  }
  for (auto it = m_material_cache.begin(); it != m_material_cache.end();) {
    if (it->second.expired()) {
      it = m_material_cache.erase(it);
    } else {
      ++it;
    }
  }
  for (auto it = m_scene_cache.begin(); it != m_scene_cache.end();) {
    if (it->second.expired()) {
      it = m_scene_cache.erase(it);
    } else {
      ++it;
    }
  }
}

void AssetManager::clearCache() {
  m_texture_cache.clear();
  m_shader_cache.clear();
  m_mesh_cache.clear();
  m_material_cache.clear();
  m_scene_cache.clear();
}

void AssetManager::invalidateMeshCache(const eastl::string& virtual_path_or_key) {
  if (!m_is_initialized || virtual_path_or_key.empty()) {
    return;
  }
  const eastl::string key = canonicalKey(virtual_path_or_key);
  auto it = m_mesh_cache.find(key);
  if (it != m_mesh_cache.end()) {
    m_mesh_cache.erase(it);
  }
  if (key != virtual_path_or_key) {
    auto raw = m_mesh_cache.find(virtual_path_or_key);
    if (raw != m_mesh_cache.end()) {
      m_mesh_cache.erase(raw);
    }
  }
}

void AssetManager::refreshMeshMaterialOverride(
    const eastl::string& descriptor_virtual_path) {
  if (!m_is_initialized || descriptor_virtual_path.empty()) {
    return;
  }

  const eastl::string key = canonicalKey(descriptor_virtual_path);
  eastl::shared_ptr<MeshAsset> cached;
  if (auto it = m_mesh_cache.find(key); it != m_mesh_cache.end()) {
    cached = it->second.lock();
  }
  if (!cached) {
    (void)loadMesh(descriptor_virtual_path);
    return;
  }

  const ResolvedContentPath descriptor_path =
      resolveContentPath(m_file_system, descriptor_virtual_path, false);
  eastl::string yaml_text;
  if (!m_file_system->readText(descriptor_path.absolute, yaml_text)) {
    return;
  }

  MeshAssetDescriptor descriptor{};
  if (!AssetYaml::parseMeshDescriptor(yaml_text, descriptor)) {
    return;
  }

  eastl::shared_ptr<MeshAsset> import_source;
  if (!cached->isFromCookedFinal() && !descriptor.source.empty()) {
    import_source = loadMesh(descriptor.source);
  }
  const AssetRegistry* registry =
      g_runtime_global_context.m_asset_registry.get();
  reapplyMeshMaterialOverride(*cached, import_source.get(),
                              descriptor.material_override, this, registry);
}

void AssetManager::previewMeshMaterialOverride(
    const eastl::string& descriptor_virtual_path,
    const MeshMaterialOverride& overlay) {
  if (!m_is_initialized || descriptor_virtual_path.empty()) {
    return;
  }

  const eastl::string key = canonicalKey(descriptor_virtual_path);
  eastl::shared_ptr<MeshAsset> cached;
  if (auto it = m_mesh_cache.find(key); it != m_mesh_cache.end()) {
    cached = it->second.lock();
  }
  if (!cached) {
    (void)loadMesh(descriptor_virtual_path);
    if (auto it = m_mesh_cache.find(key); it != m_mesh_cache.end()) {
      cached = it->second.lock();
    }
  }
  if (!cached) {
    return;
  }

  const ResolvedContentPath descriptor_path =
      resolveContentPath(m_file_system, descriptor_virtual_path, false);
  eastl::string yaml_text;
  MeshAssetDescriptor descriptor{};
  if (m_file_system->readText(descriptor_path.absolute, yaml_text)) {
    (void)AssetYaml::parseMeshDescriptor(yaml_text, descriptor);
  }

  eastl::shared_ptr<MeshAsset> import_source;
  if (!cached->isFromCookedFinal() && !descriptor.source.empty()) {
    import_source = loadMesh(descriptor.source);
  }
  const AssetRegistry* registry =
      g_runtime_global_context.m_asset_registry.get();
  reapplyMeshMaterialOverride(*cached, import_source.get(), overlay, this,
                              registry);
}

void AssetManager::invalidateSceneCache(const eastl::string& virtual_path_or_key) {
  if (!m_is_initialized || virtual_path_or_key.empty()) {
    return;
  }
  const eastl::string key = canonicalKey(virtual_path_or_key);
  auto it = m_scene_cache.find(key);
  if (it != m_scene_cache.end()) {
    m_scene_cache.erase(it);
  }
  if (key != virtual_path_or_key) {
    auto raw = m_scene_cache.find(virtual_path_or_key);
    if (raw != m_scene_cache.end()) {
      m_scene_cache.erase(raw);
    }
  }
}

eastl::string AssetManager::canonicalKey(const eastl::string& virtual_path) const {
  const std::filesystem::path normalized =
      std::filesystem::path(virtual_path.c_str()).lexically_normal();
  return eastl::string(normalized.generic_string().c_str());
}

}  // namespace Blunder
