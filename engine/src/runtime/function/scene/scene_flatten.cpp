#include "runtime/function/scene/scene_flatten.h"
#include "runtime/project/editor_session_restore.h"

#include <cgltf.h>
#include <yaml-cpp/yaml.h>

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "EASTL/hash_map.h"
#include "EASTL/hash_set.h"
#include "EASTL/vector.h"

#include "runtime/core/base/macro.h"
#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/scene/gltf_collision_extras.h"
#include "runtime/function/scene/gltf_node_extras.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/function/scene/scene_starter.h"
#include "runtime/function/scene/skeleton_from_gltf.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset/guid.h"
#include "runtime/resource/asset/asset_descriptor.h"
#include "runtime/resource/asset/asset_yaml.h"
#include "runtime/resource/asset_import/asset_import_service.h"
#include "runtime/resource/asset_registry/asset_registry.h"

namespace Blunder {
namespace {

namespace fs = std::filesystem;

enum class FlattenKind { root, set, library };

struct AssetIndexEntry {
  eastl::string name;
  eastl::string filepath;
};

eastl::string toLowerCopy(eastl::string value) {
  for (size_t i = 0; i < value.size(); ++i) {
    const char c = value[i];
    if (c >= 'A' && c <= 'Z') {
      value[i] = static_cast<char>(c - 'A' + 'a');
    }
  }
  return value;
}

eastl::string genericSlash(eastl::string value) {
  for (size_t i = 0; i < value.size(); ++i) {
    if (value[i] == '\\') {
      value[i] = '/';
    }
  }
  return value;
}

bool containsAnyLowerToken(const eastl::string& lower,
                           const eastl::vector<eastl::string>& tokens) {
  for (const eastl::string& token : tokens) {
    if (token.empty()) {
      continue;
    }
    const eastl::string lower_token = toLowerCopy(genericSlash(token));
    if (lower.find(lower_token) != eastl::string::npos) {
      return true;
    }
  }
  return false;
}

bool shouldSkipSuite(const eastl::string& filepath,
                     const SceneFlattenRules& rules) {
  if (rules.skip_suite_tokens.empty()) {
    return false;
  }
  const eastl::string lower = toLowerCopy(genericSlash(filepath));
  return containsAnyLowerToken(lower, rules.skip_suite_tokens);
}

bool isSetFilepath(const eastl::string& filepath,
                   const SceneFlattenRules& rules) {
  if (rules.set_path_tokens.empty()) {
    return false;
  }
  const eastl::string lower = toLowerCopy(genericSlash(filepath));
  return containsAnyLowerToken(lower, rules.set_path_tokens);
}

bool isLibraryOrPropFilepath(const eastl::string& filepath,
                             const SceneFlattenRules& rules) {
  const eastl::string lower = toLowerCopy(genericSlash(filepath));
  if (!rules.library_path_tokens.empty()) {
    return containsAnyLowerToken(lower, rules.library_path_tokens);
  }
  return lower.find("assets/lib/") != eastl::string::npos ||
         lower.find("assets/props/") != eastl::string::npos;
}

/// Walk-through foliage and trigger-only libraries matched by project rules
/// bake their primitive `collision_info` shapes as query-only Areas
/// (layer 5 = bit 16).
bool looksLikeAreaOnlyColliderLibrary(const fs::path& path,
                                      const SceneFlattenRules& rules) {
  if (rules.area_only_collider_tokens.empty()) {
    return false;
  }
  const eastl::string lower =
      toLowerCopy(genericSlash(eastl::string(path.generic_string().c_str())));
  return containsAnyLowerToken(lower, rules.area_only_collider_tokens);
}

const char* resolveMissingAssetIdAlias(const eastl::string& asset_id,
                                       const SceneFlattenRules& rules) {
  for (const SceneFlattenAssetIdAlias& alias :
       rules.missing_asset_id_aliases) {
    if (alias.from_id == asset_id && !alias.to_id.empty()) {
      return alias.to_id.c_str();
    }
  }
  return nullptr;
}

/// Assigns project-configured gameplay groups based on the library path of an
/// instanced prop (first matching rule wins).
void appendGameplayGroupsForLibrary(const fs::path& path,
                                    const SceneFlattenRules& rules,
                                    eastl::vector<eastl::string>& out_groups,
                                    SceneFlattenStats& stats) {
  if (rules.gameplay_group_rules.empty()) {
    return;
  }
  const eastl::string lower =
      toLowerCopy(genericSlash(eastl::string(path.generic_string().c_str())));
  for (const SceneFlattenGameplayGroupRule& rule :
       rules.gameplay_group_rules) {
    if (rule.path_contains.empty()) {
      continue;
    }
    const eastl::string needle = toLowerCopy(genericSlash(rule.path_contains));
    if (lower.find(needle) == eastl::string::npos) {
      continue;
    }
    bool counted_wiggle = false;
    bool counted_topple = false;
    for (const eastl::string& g : rule.groups) {
      out_groups.push_back(g);
      if (!counted_wiggle && g == "WiggleBush") {
        ++stats.wiggle_bush_entities;
        counted_wiggle = true;
      } else if (!counted_topple &&
                 (g == "ToppleFoliage" || g == "ToppleHazard")) {
        ++stats.topple_foliage_entities;
        counted_topple = true;
      }
    }
    return;
  }
}

bool looksLikeMultiGeoLibrary(const fs::path& path,
                              const SceneFlattenRules& rules) {
  if (rules.multi_geo_library_tokens.empty()) {
    return false;
  }
  const eastl::string lower =
      toLowerCopy(genericSlash(eastl::string(path.generic_string().c_str())));
  return containsAnyLowerToken(lower, rules.multi_geo_library_tokens);
}

eastl::string jsonStringAfterKey(const char* object_begin, const char* object_end,
                                 const char* key) {
  eastl::string out;
  if (object_begin == nullptr || object_end == nullptr || key == nullptr ||
      object_begin >= object_end) {
    return out;
  }
  const size_t key_len = std::strlen(key);
  for (const char* p = object_begin; p + key_len < object_end; ++p) {
    if (std::strncmp(p, key, key_len) != 0) {
      continue;
    }
    const char* colon = std::strchr(p + key_len, ':');
    if (colon == nullptr || colon >= object_end) {
      continue;
    }
    const char* quote = std::strchr(colon, '"');
    if (quote == nullptr || quote >= object_end) {
      continue;
    }
    const char* end = std::strchr(quote + 1, '"');
    if (end == nullptr || end > object_end) {
      continue;
    }
    out.assign(quote + 1, static_cast<eastl::string::size_type>(end - quote - 1));
    return out;
  }
  return out;
}

bool parseAssetIndexJson(const eastl::string& json,
                         eastl::hash_map<eastl::string, AssetIndexEntry>& out) {
  out.clear();
  const char* p = json.c_str();
  const char* end = p + json.size();
  while (p < end) {
    const char* filepath_key = std::strstr(p, "\"filepath\"");
    if (filepath_key == nullptr || filepath_key >= end) {
      break;
    }
    const char* object_start = filepath_key;
    while (object_start > json.c_str() && *object_start != '{') {
      --object_start;
    }
    if (*object_start != '{') {
      p = filepath_key + 10;
      continue;
    }
    const char* object_end = std::strchr(filepath_key, '}');
    if (object_end == nullptr || object_end > end) {
      break;
    }
    AssetIndexEntry entry;
    entry.filepath = jsonStringAfterKey(object_start, object_end, "\"filepath\"");
    entry.name = jsonStringAfterKey(object_start, object_end, "\"name\"");

    eastl::string id;
    const char* cursor = object_start;
    while (cursor > json.c_str() &&
           std::isspace(static_cast<unsigned char>(*(cursor - 1)))) {
      --cursor;
    }
    if (cursor > json.c_str() && *(cursor - 1) == ':') {
      --cursor;
      while (cursor > json.c_str() &&
             std::isspace(static_cast<unsigned char>(*(cursor - 1)))) {
        --cursor;
      }
      if (cursor > json.c_str() && *(cursor - 1) == '"') {
        const char* id_end = cursor - 1;
        const char* id_start = id_end;
        while (id_start > json.c_str() && *(id_start - 1) != '"') {
          --id_start;
        }
        id.assign(id_start, static_cast<eastl::string::size_type>(id_end - id_start));
      }
    }
    if (!id.empty() && !entry.filepath.empty()) {
      out[id] = entry;
    }
    p = object_end + 1;
  }
  return !out.empty();
}

bool readTextFile(const fs::path& path, eastl::string& out) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    return false;
  }
  std::ostringstream buffer;
  buffer << stream.rdbuf();
  const std::string text = buffer.str();
  out.assign(text.c_str(), static_cast<eastl::string::size_type>(text.size()));
  return true;
}

bool writeTextFile(const fs::path& path, const eastl::string& text,
                   FileSystem* file_system) {
  if (file_system != nullptr) {
    file_system->ensureParentDirectory(path);
    return file_system->writeText(path, text);
  }
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  std::ofstream stream(path, std::ios::binary | std::ios::trunc);
  if (!stream) {
    return false;
  }
  stream.write(text.c_str(), static_cast<std::streamsize>(text.size()));
  return static_cast<bool>(stream);
}

bool pathEscapesRoot(const fs::path& relative) {
  for (const auto& part : relative.lexically_normal()) {
    if (part == ".") {
      continue;
    }
    return part == "..";
  }
  return false;
}

bool pathIsUnder(const fs::path& path, const fs::path& root) {
  if (root.empty()) {
    return true;
  }
  std::error_code ec;
  const fs::path rel =
      fs::relative(path.lexically_normal(), root.lexically_normal(), ec);
  return !ec && !pathEscapesRoot(rel);
}

bool copyFileIfMissing(const fs::path& src, const fs::path& dst) {
  std::error_code ec;
  if (!fs::is_regular_file(src, ec)) {
    return false;
  }
  if (fs::exists(dst, ec)) {
    return true;
  }
  fs::create_directories(dst.parent_path(), ec);
  if (ec) {
    return false;
  }
  fs::copy_file(src, dst, ec);
  return !ec;
}

void bakeNodeLocal(const cgltf_node* node, Vec3& out_position, Quat& out_rotation,
                   Vec3& out_scale) {
  out_position = Vec3(0.0f);
  out_rotation = glm::identity<Quat>();
  out_scale = Vec3(1.0f);
  if (node == nullptr) {
    return;
  }
  if (node->has_matrix) {
    Mat4 gltf_matrix(1.0f);
    std::memcpy(glm::value_ptr(gltf_matrix), node->matrix, sizeof(cgltf_float) * 16);
    const Mat4 local = similarityGltfToEngine(gltf_matrix);
    out_position = Vec3(local[3]);
    Vec3 basis_x(local[0]);
    Vec3 basis_y(local[1]);
    Vec3 basis_z(local[2]);
    out_scale = Vec3(glm::length(basis_x), glm::length(basis_y), glm::length(basis_z));
    constexpr float k_epsilon = 1e-8f;
    if (out_scale.x > k_epsilon) {
      basis_x /= out_scale.x;
    }
    if (out_scale.y > k_epsilon) {
      basis_y /= out_scale.y;
    }
    if (out_scale.z > k_epsilon) {
      basis_z /= out_scale.z;
    }
    Mat3 rotation_matrix(basis_x, basis_y, basis_z);
    if (glm::determinant(rotation_matrix) < 0.0f) {
      out_scale.z = -out_scale.z;
      basis_z = -basis_z;
      rotation_matrix = Mat3(basis_x, basis_y, basis_z);
    }
    out_rotation = glm::normalize(glm::quat_cast(rotation_matrix));
    return;
  }
  if (node->has_translation) {
    out_position = transformPointGltfToEngine(
        Vec3(node->translation[0], node->translation[1], node->translation[2]));
  }
  if (node->has_rotation) {
    const Quat gltf_rotation(node->rotation[3], node->rotation[0], node->rotation[1],
                             node->rotation[2]);
    out_rotation = transformRotationGltfToEngine(gltf_rotation);
  }
  if (node->has_scale) {
    out_scale = transformScaleGltfToEngine(
        Vec3(node->scale[0], node->scale[1], node->scale[2]));
  }
}

bool nodeHasDrawableMesh(const cgltf_node* node) {
  if (node == nullptr || node->mesh == nullptr) {
    return false;
  }
  if (gltfNodeNameStartsWith(node, "COL-") || gltfNodeHasCollisionExtras(node)) {
    return false;
  }
  eastl::string instance_id;
  if (gltfNodeInstanceAssetId(node, instance_id)) {
    return false;
  }
  return true;
}

struct FlattenBaker {
  const SceneFlattenOptions* options{nullptr};
  const SceneFlattenRules* rules{nullptr};
  SceneFlattenStats* stats{nullptr};
  Scene* scene{nullptr};
  eastl::hash_map<eastl::string, AssetIndexEntry> index;
  eastl::hash_map<eastl::string, cgltf_data*> documents;
  eastl::hash_map<eastl::string, eastl::string> guid_by_primitive;
  eastl::hash_set<eastl::string> used_names;
  eastl::vector<eastl::string> expand_stack;

  ~FlattenBaker() {
    for (auto& entry : documents) {
      if (entry.second != nullptr) {
        cgltf_free(entry.second);
      }
    }
  }

  eastl::string uniquify(const eastl::string& stem) {
    eastl::string name = stem.empty() ? eastl::string("node") : stem;
    if (used_names.find(name) == used_names.end()) {
      used_names.insert(name);
      return name;
    }
    for (uint32_t i = 1; i < 100000; ++i) {
      char candidate[256];
      std::snprintf(candidate, sizeof(candidate), "%s_%u", name.c_str(), i);
      const eastl::string next(candidate);
      if (used_names.find(next) == used_names.end()) {
        used_names.insert(next);
        return next;
      }
    }
    used_names.insert(name);
    return name;
  }

  eastl::string emitEntity(const eastl::string& stem, const Vec3& position,
                           const Quat& rotation, const Vec3& scale,
                           const eastl::string& parent,
                           const eastl::string& mesh_guid,
                           eastl::vector<eastl::string> groups = {}) {
    SceneEntityDefinition entity;
    entity.name = uniquify(stem);
    entity.position = position;
    entity.rotation = rotation;
    entity.scale = scale;
    entity.parent_name = parent;
    entity.mesh_virtual_path = mesh_guid;
    entity.groups = eastl::move(groups);
    scene->getEntities().push_back(eastl::move(entity));
    return scene->getEntities().back().name;
  }

  eastl::string emitColColliderEntity(const eastl::string& stem, const Vec3& position,
                                      const Quat& rotation, const Vec3& scale,
                                      const eastl::string& parent,
                                      ColliderComponent collider) {
    SceneEntityDefinition entity;
    entity.name = uniquify(stem);
    entity.position = position;
    entity.rotation = rotation;
    entity.scale = scale;
    entity.parent_name = parent;
    entity.has_collider = true;
    entity.collider = eastl::move(collider);
    scene->getEntities().push_back(eastl::move(entity));
    return scene->getEntities().back().name;
  }

  bool shouldSkipColNode(const cgltf_node* node) const {
    if (node == nullptr) {
      return true;
    }
    const eastl::string lower = toLowerCopy(gltfNodeDisplayName(node));
    // Triggers / Area detection meshes stay fall-through (Q8).
    return lower.find("detection") != eastl::string::npos;
  }

  void bakeColNode(const cgltf_node* node, const eastl::string& parent_name,
                   const fs::path& gltf_absolute) {
    if (node == nullptr || shouldSkipColNode(node)) {
      return;
    }
    ColliderComponent collider{};
    if (!buildColliderFromGltfNode(node, collider)) {
      return;
    }
    if (collider.shape != ColliderShapeKind::TriangleMesh &&
        looksLikeAreaOnlyColliderLibrary(gltf_absolute, *rules)) {
      collider.body_kind = ColliderBodyKind::Area;
      collider.layer = 16u;
      collider.mask = 0xFFFFFFFFu;
    }
    const ColliderShapeKind shape = collider.shape;
    const ColliderBodyKind body_kind = collider.body_kind;
    Vec3 position{};
    Quat rotation = glm::identity<Quat>();
    Vec3 scale(1.0f);
    bakeNodeLocal(node, position, rotation, scale);
    emitColColliderEntity(gltfNodeDisplayName(node), position, rotation, scale,
                          parent_name, eastl::move(collider));
    ++stats->col_collider_entities;
    switch (shape) {
      case ColliderShapeKind::Box:
        ++stats->col_box_entities;
        break;
      case ColliderShapeKind::Sphere:
        ++stats->col_sphere_entities;
        break;
      case ColliderShapeKind::Capsule:
        ++stats->col_capsule_entities;
        break;
      case ColliderShapeKind::Cylinder:
        ++stats->col_cylinder_entities;
        break;
      case ColliderShapeKind::TriangleMesh:
        ++stats->col_trimesh_entities;
        break;
    }
    if (body_kind == ColliderBodyKind::Area) {
      ++stats->col_area_entities;
    } else {
      ++stats->col_static_entities;
    }
  }

  cgltf_data* loadGltf(const fs::path& absolute) {
    const eastl::string key(absolute.generic_string().c_str());
    const auto found = documents.find(key);
    if (found != documents.end()) {
      return found->second;
    }
    cgltf_options parse_options{};
    cgltf_data* data = nullptr;
    const cgltf_result result =
        cgltf_parse_file(&parse_options, absolute.string().c_str(), &data);
    if (result != cgltf_result_success || data == nullptr) {
      if (data != nullptr) {
        cgltf_free(data);
      }
      documents[key] = nullptr;
      return nullptr;
    }
    const cgltf_result buffers =
        cgltf_load_buffers(&parse_options, data, absolute.string().c_str());
    if (buffers != cgltf_result_success) {
      LOG_WARN("[scene-flatten] cgltf_load_buffers failed for {} ({})",
               absolute.generic_string().c_str(), static_cast<int>(buffers));
    }
    documents[key] = data;
    return data;
  }

  bool stageGltfUri(const char* uri, const fs::path& source_gltf,
                    const fs::path& dest_gltf, const fs::path& dest_root,
                    bool required) {
    if (uri == nullptr || uri[0] == '\0' || std::strncmp(uri, "data:", 5) == 0) {
      return true;
    }
    std::vector<char> decoded(uri, uri + std::strlen(uri) + 1);
    cgltf_decode_uri(decoded.data());
    const fs::path relative(decoded.data());
    if (relative.empty() || relative.is_absolute() || relative.has_root_name()) {
      return !required;
    }
    const fs::path source = (source_gltf.parent_path() / relative).lexically_normal();
    const fs::path dest = (dest_gltf.parent_path() / relative).lexically_normal();
    if (!pathIsUnder(dest, dest_root)) {
      return !required;
    }
    std::error_code ec;
    if (!fs::is_regular_file(source, ec)) {
      if (!required) {
        LOG_WARN("[scene-flatten] optional sidecar missing {}",
                 source.generic_string().c_str());
        return true;
      }
      return false;
    }
    return copyFileIfMissing(source, dest);
  }

  fs::path stageGltfWithSidecars(const fs::path& godot_absolute) {
    if (options->file_system == nullptr) {
      return godot_absolute;
    }
    std::error_code ec;
    const fs::path rel = fs::relative(godot_absolute, options->godot_root, ec);
    if (ec || rel.empty() || pathEscapesRoot(rel)) {
      return {};
    }
    const char* subfolder = options->resources_subfolder.empty()
                                ? "flattened"
                                : options->resources_subfolder.c_str();
    const fs::path dest_root =
        options->file_system->getResourcesRoot() / subfolder;
    const fs::path dest_gltf = (dest_root / rel).lexically_normal();
    if (!pathIsUnder(dest_gltf, dest_root)) {
      return {};
    }
    if (!copyFileIfMissing(godot_absolute, dest_gltf)) {
      return {};
    }
    cgltf_data* data = loadGltf(godot_absolute);
    if (data == nullptr) {
      return {};
    }
    for (cgltf_size i = 0; i < data->buffers_count; ++i) {
      if (!stageGltfUri(data->buffers[i].uri, godot_absolute, dest_gltf, dest_root,
                        true)) {
        return {};
      }
    }
    for (cgltf_size i = 0; i < data->images_count; ++i) {
      if (!stageGltfUri(data->images[i].uri, godot_absolute, dest_gltf, dest_root,
                        false)) {
        return {};
      }
    }
    return dest_gltf;
  }

  eastl::string meshDescriptorVirtual(const eastl::string& stem) const {
    eastl::string descriptor = options->mesh_assets_folder;
    if (!descriptor.empty() && descriptor.back() != '/') {
      descriptor.push_back('/');
    }
    descriptor.append(stem.c_str());
    descriptor.append(".mesh.yaml");
    return descriptor;
  }

  eastl::string virtualSourceFromStaged(const fs::path& staged) const {
    if (options->file_system == nullptr) {
      return {};
    }
    std::error_code ec;
    const fs::path rel =
        fs::relative(staged, options->file_system->getResourcesRoot(), ec);
    if (ec || rel.empty() || pathEscapesRoot(rel)) {
      return {};
    }
    eastl::string virtual_path("resources/");
    virtual_path.append(rel.generic_string().c_str());
    return virtual_path;
  }

  eastl::string ensurePrimitiveMeshGuid(const fs::path& godot_absolute,
                                        size_t mesh_index, size_t prim_index) {
    const eastl::string path_key(godot_absolute.generic_string().c_str());
    char suffix[64];
    std::snprintf(suffix, sizeof(suffix), "#mesh%zu#prim%zu", mesh_index,
                  prim_index);
    eastl::string prim_key = path_key;
    prim_key.append(suffix);
    const auto found = guid_by_primitive.find(prim_key);
    if (found != guid_by_primitive.end()) {
      return found->second;
    }

    fs::path import_path = godot_absolute;
    if (options->import_service != nullptr && options->file_system != nullptr) {
      import_path = stageGltfWithSidecars(godot_absolute);
      if (import_path.empty()) {
        LOG_WARN("[scene-flatten] failed to stage glTF {}",
                 godot_absolute.generic_string().c_str());
        return {};
      }
    }

    const eastl::string file_stem(import_path.stem().generic_string().c_str());
    eastl::string descriptor_stem = file_stem;
    if (mesh_index != 0 || prim_index != 0) {
      char mesh_tag[32];
      std::snprintf(mesh_tag, sizeof(mesh_tag), "-m%zup%zu", mesh_index,
                    prim_index);
      descriptor_stem.append(mesh_tag);
    }

    eastl::string guid;
    const eastl::string descriptor_virtual = meshDescriptorVirtual(descriptor_stem);
    if (options->asset_registry != nullptr) {
      guid = options->asset_registry->findGuidForPath(descriptor_virtual);
    }

    if (guid.empty() && options->import_service != nullptr &&
        options->file_system != nullptr && options->asset_registry != nullptr) {
      if (mesh_index == 0 && prim_index == 0) {
        MeshImportSettings settings{};
        settings.animations = false;
        const ImportResult imported = options->import_service->importMesh(
            import_path, options->mesh_assets_folder, settings);
        if (imported.success) {
          guid = imported.guid;
          ++stats->imported_mesh_assets;
        } else {
          LOG_WARN("[scene-flatten] Import failed for {}",
                   import_path.generic_string().c_str());
        }
      } else {
        const eastl::string source_virtual = virtualSourceFromStaged(import_path);
        if (source_virtual.empty()) {
          LOG_WARN("[scene-flatten] missing staged source for {}",
                   import_path.generic_string().c_str());
        } else {
          MeshAssetDescriptor descriptor{};
          descriptor.guid = options->asset_registry->allocateGuid();
          descriptor.source = source_virtual;
          descriptor.import.materials = true;
          descriptor.import.animations = false;
          descriptor.import.mesh_index = static_cast<uint32_t>(mesh_index);
          descriptor.import.primitive_index = static_cast<uint32_t>(prim_index);
          eastl::string relative = descriptor_virtual;
          if (relative.size() >= 7 &&
              std::strncmp(relative.c_str(), "assets/", 7) == 0) {
            relative.erase(0, 7);
          }
          const fs::path descriptor_absolute =
              options->file_system->resolveAsset(fs::path(relative.c_str()));
          options->file_system->ensureParentDirectory(descriptor_absolute);
          if (options->file_system->writeText(
                  descriptor_absolute,
                  AssetYaml::serializeMeshDescriptor(descriptor)) &&
              options->asset_registry->registerAsset(descriptor.guid,
                                                     descriptor_virtual)) {
            guid = descriptor.guid;
            ++stats->imported_mesh_assets;
          }
        }
      }
    } else if (guid.empty()) {
      guid = generateGuidV4();
    }

    if (!guid.empty()) {
      guid_by_primitive[prim_key] = guid;
    }
    return guid;
  }

  eastl::string firstDrawableMeshGuid(cgltf_data* data,
                                      const fs::path& gltf_absolute) {
    if (data == nullptr) {
      return {};
    }
    eastl::vector<const cgltf_node*> stack;
    if (data->scene != nullptr && data->scene->nodes_count > 0) {
      for (cgltf_size i = 0; i < data->scene->nodes_count; ++i) {
        stack.push_back(data->scene->nodes[i]);
      }
    } else {
      for (cgltf_size i = 0; i < data->nodes_count; ++i) {
        if (data->nodes[i].parent == nullptr) {
          stack.push_back(&data->nodes[i]);
        }
      }
    }
    for (size_t i = 0; i < stack.size(); ++i) {
      const cgltf_node* node = stack[i];
      if (node == nullptr) {
        continue;
      }
      eastl::string instance_id;
      if (gltfNodeInstanceAssetId(node, instance_id)) {
        continue;
      }
      if (nodeHasDrawableMesh(node) && node->mesh != nullptr && data != nullptr) {
        const size_t mesh_index = static_cast<size_t>(node->mesh - data->meshes);
        for (cgltf_size prim_index = 0; prim_index < node->mesh->primitives_count;
             ++prim_index) {
          if (node->mesh->primitives[prim_index].type !=
              cgltf_primitive_type_triangles) {
            continue;
          }
          return ensurePrimitiveMeshGuid(gltf_absolute, mesh_index,
                                         static_cast<size_t>(prim_index));
        }
      }
      for (cgltf_size c = 0; c < node->children_count; ++c) {
        stack.push_back(node->children[c]);
      }
    }
    return {};
  }

  void expandInstance(const cgltf_node* node, const eastl::string& parent_name,
                      FlattenKind parent_kind) {
    eastl::string asset_id;
    if (!gltfNodeInstanceAssetId(node, asset_id)) {
      return;
    }
    auto found = index.find(asset_id);
    if (found == index.end()) {
      if (const char* alias_id = resolveMissingAssetIdAlias(asset_id, *rules)) {
        found = index.find(eastl::string(alias_id));
        if (found != index.end()) {
          ++stats->aliased_missing_id;
          LOG_INFO("[scene-flatten] alias missing asset id {} -> {} ({})",
                   asset_id.c_str(), alias_id, found->second.name.c_str());
        }
      }
    }
    if (found == index.end()) {
      ++stats->skipped_missing_id;
      stats->skipped_ids.push_back(asset_id);
      LOG_WARN("[scene-flatten] skip missing asset id {}", asset_id.c_str());
      return;
    }
    const AssetIndexEntry& entry = found->second;
    if (shouldSkipSuite(entry.filepath, *rules)) {
      ++stats->skipped_suite;
      return;
    }

    for (const eastl::string& stacked : expand_stack) {
      if (stacked == asset_id) {
        LOG_WARN("[scene-flatten] skip cycle at {}", asset_id.c_str());
        return;
      }
    }

    const fs::path absolute = options->godot_root / fs::path(entry.filepath.c_str());
    std::error_code ec;
    if (!fs::is_regular_file(absolute, ec)) {
      ++stats->skipped_missing_file;
      stats->skipped_ids.push_back(asset_id);
      LOG_WARN("[scene-flatten] skip missing glTF {} ({})",
               absolute.generic_string().c_str(), asset_id.c_str());
      return;
    }

    cgltf_data* child_data = loadGltf(absolute);
    if (child_data == nullptr) {
      ++stats->skipped_missing_file;
      LOG_WARN("[scene-flatten] skip unreadable glTF {}",
               absolute.generic_string().c_str());
      return;
    }

    FlattenKind child_kind = parent_kind;
    if (isSetFilepath(entry.filepath, *rules)) {
      child_kind = FlattenKind::set;
    } else if (isLibraryOrPropFilepath(entry.filepath, *rules)) {
      child_kind = FlattenKind::library;
    }

    Vec3 position{};
    Quat rotation = glm::identity<Quat>();
    Vec3 scale(1.0f);
    bakeNodeLocal(node, position, rotation, scale);
    const eastl::string stem = gltfNodeDisplayName(node);
    eastl::string mesh_guid;
    if (child_kind == FlattenKind::library &&
        !looksLikeMultiGeoLibrary(absolute, *rules)) {
      // Layout LI/PR keep one MeshRenderer on the instance so foliage cards do
      // not explode the scene. Multi-GEO libraries configured by project rules
      // expand all drawable GEO child meshes.
      mesh_guid = firstDrawableMeshGuid(child_data, absolute);
    }
    eastl::vector<eastl::string> groups;
    if (child_kind == FlattenKind::library) {
      appendGameplayGroupsForLibrary(absolute, *rules, groups, *stats);
    }
    const eastl::string entity_name =
        emitEntity(stem, position, rotation, scale, parent_name, mesh_guid,
                   eastl::move(groups));

    if (child_kind == FlattenKind::library) {
      if (parent_kind == FlattenKind::library) {
        ++stats->nested_instances;
      } else {
        ++stats->layout_instances;
      }
    } else {
      ++stats->grouping_entities;
    }

    expand_stack.push_back(asset_id);
    visitGltf(child_data, entity_name, child_kind, absolute);
    expand_stack.pop_back();
  }

  void visitNode(const cgltf_node* node, const eastl::string& parent_name,
                 FlattenKind parent_kind, cgltf_data* data,
                 const fs::path& gltf_absolute) {
    if (node == nullptr) {
      return;
    }
    // COL-* or collision_info extras → Collider Unique (no MeshRenderer).
    // Detection Areas skip (handled separately as terrain detection volumes).
    if (gltfNodeNameStartsWith(node, "COL-") || gltfNodeHasCollisionExtras(node)) {
      bakeColNode(node, parent_name, gltf_absolute);
      return;
    }
    eastl::string instance_id;
    if (gltfNodeInstanceAssetId(node, instance_id)) {
      expandInstance(node, parent_name, parent_kind);
      return;
    }

    eastl::string current_parent = parent_name;
    const bool expand_drawable_geo =
        parent_kind != FlattenKind::library ||
        looksLikeMultiGeoLibrary(gltf_absolute, *rules);
    if (expand_drawable_geo && nodeHasDrawableMesh(node) &&
        data != nullptr && node->mesh != nullptr) {
      const size_t mesh_index = static_cast<size_t>(node->mesh - data->meshes);
      Vec3 position{};
      Quat rotation = glm::identity<Quat>();
      Vec3 scale(1.0f);
      bakeNodeLocal(node, position, rotation, scale);
      const eastl::string stem = gltfNodeDisplayName(node);
      for (cgltf_size prim_index = 0; prim_index < node->mesh->primitives_count;
           ++prim_index) {
        if (node->mesh->primitives[prim_index].type !=
            cgltf_primitive_type_triangles) {
          continue;
        }
        const eastl::string guid = ensurePrimitiveMeshGuid(
            gltf_absolute, mesh_index, static_cast<size_t>(prim_index));
        const eastl::string entity_name =
            emitEntity(stem, position, rotation, scale, parent_name, guid);
        if (current_parent == parent_name) {
          current_parent = entity_name;
        }
        if (parent_kind == FlattenKind::set) {
          ++stats->set_geo_mesh_refs;
        }
      }
    }
    for (cgltf_size i = 0; i < node->children_count; ++i) {
      visitNode(node->children[i], current_parent, parent_kind, data,
                gltf_absolute);
    }
  }

  void visitGltf(cgltf_data* data, const eastl::string& parent_name,
                 FlattenKind parent_kind, const fs::path& gltf_absolute) {
    if (data == nullptr) {
      return;
    }
    if (data->scene != nullptr && data->scene->nodes_count > 0) {
      for (cgltf_size i = 0; i < data->scene->nodes_count; ++i) {
        visitNode(data->scene->nodes[i], parent_name, parent_kind, data,
                  gltf_absolute);
      }
      return;
    }
    for (cgltf_size i = 0; i < data->nodes_count; ++i) {
      if (data->nodes[i].parent == nullptr) {
        visitNode(&data->nodes[i], parent_name, parent_kind, data,
                  gltf_absolute);
      }
    }
  }
};

}  // namespace

bool SceneFlattenRules::loadFromFile(const fs::path& path) {
  eastl::string text;
  if (!readTextFile(path, text)) {
    return false;
  }
  return loadFromYamlText(text);
}

bool SceneFlattenRules::loadFromYamlText(const eastl::string& yaml_text) {
  clear();
  if (yaml_text.empty()) {
    return true;
  }
  auto readStringList = [](const YAML::Node& node,
                           eastl::vector<eastl::string>& out) {
    if (!node || !node.IsSequence()) {
      return;
    }
    for (const YAML::Node& item : node) {
      if (item.IsScalar()) {
        out.push_back(item.as<std::string>().c_str());
      }
    }
  };
  try {
    const YAML::Node root =
        YAML::Load(std::string(yaml_text.c_str(), yaml_text.size()));
    if (!root || !root.IsMap()) {
      return false;
    }
    readStringList(root["skip_suite_tokens"], skip_suite_tokens);
    readStringList(root["set_path_tokens"], set_path_tokens);
    readStringList(root["library_path_tokens"], library_path_tokens);
    readStringList(root["area_only_collider_tokens"], area_only_collider_tokens);
    readStringList(root["multi_geo_library_tokens"], multi_geo_library_tokens);
    if (const YAML::Node aliases = root["missing_asset_id_aliases"];
        aliases && aliases.IsSequence()) {
      for (const YAML::Node& item : aliases) {
        if (!item || !item.IsMap()) {
          continue;
        }
        SceneFlattenAssetIdAlias alias{};
        if (const YAML::Node from = item["from_id"]; from && from.IsScalar()) {
          alias.from_id = from.as<std::string>().c_str();
        }
        if (const YAML::Node to = item["to_id"]; to && to.IsScalar()) {
          alias.to_id = to.as<std::string>().c_str();
        }
        if (!alias.from_id.empty() && !alias.to_id.empty()) {
          missing_asset_id_aliases.push_back(eastl::move(alias));
        }
      }
    }
    if (const YAML::Node group_rules = root["gameplay_group_rules"];
        group_rules && group_rules.IsSequence()) {
      for (const YAML::Node& item : group_rules) {
        if (!item || !item.IsMap()) {
          continue;
        }
        SceneFlattenGameplayGroupRule rule{};
        if (const YAML::Node pc = item["path_contains"]; pc && pc.IsScalar()) {
          rule.path_contains = pc.as<std::string>().c_str();
        }
        readStringList(item["groups"], rule.groups);
        if (!rule.path_contains.empty() && !rule.groups.empty()) {
          gameplay_group_rules.push_back(eastl::move(rule));
        }
      }
    }
    return true;
  } catch (const YAML::Exception& ex) {
    LOG_WARN("[scene-flatten] rules YAML parse failed: {}", ex.what());
    clear();
    return false;
  }
}

SceneFlattenStats bakeSceneFlattenScene(const SceneFlattenOptions& options,
                                         Scene& out_scene) {
  SceneFlattenStats stats;
  if (options.layout_gltf.empty() || options.asset_index_json.empty()) {
    stats.error_message = "layout glTF and asset_index.json are required";
    return stats;
  }

  SceneFlattenRules loaded_rules;
  const SceneFlattenRules* active_rules = &options.rules;
  if (options.rules.empty() && !options.rules_yaml.empty()) {
    if (!loaded_rules.loadFromFile(options.rules_yaml)) {
      stats.error_message = "failed to load scene_flatten rules YAML";
      return stats;
    }
    active_rules = &loaded_rules;
  }

  eastl::string index_json;
  if (!readTextFile(options.asset_index_json, index_json)) {
    stats.error_message = "failed to read asset_index.json";
    return stats;
  }

  FlattenBaker baker;
  baker.options = &options;
  baker.rules = active_rules;
  baker.stats = &stats;
  baker.scene = &out_scene;
  if (!parseAssetIndexJson(index_json, baker.index)) {
    stats.error_message = "failed to parse asset_index.json";
    return stats;
  }

  cgltf_data* layout = baker.loadGltf(options.layout_gltf);
  if (layout == nullptr) {
    stats.error_message = "failed to parse layout glTF";
    return stats;
  }

  out_scene.getEntities().clear();
  appendNewSceneStarterEntities(out_scene.getEntities());
  for (const SceneEntityDefinition& entity : out_scene.getEntities()) {
    baker.used_names.insert(entity.name);
  }

  eastl::string root_stem("FlattenedScene");
  if (layout->scene != nullptr && layout->scene->name != nullptr &&
      layout->scene->name[0] != '\0') {
    root_stem = layout->scene->name;
  } else if (!options.layout_gltf.empty()) {
    root_stem = eastl::string(options.layout_gltf.stem().generic_string().c_str());
  }
  out_scene.setName(root_stem);
  const eastl::string root_name = baker.emitEntity(
      root_stem, Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f), {}, {});
  ++stats.grouping_entities;
  baker.visitGltf(layout, root_name, FlattenKind::root, options.layout_gltf);

  eastl::string scene_virtual_path;
  if (options.file_system != nullptr && !options.output_scene.empty()) {
    std::error_code ec;
    const fs::path rel =
        fs::relative(options.output_scene, options.file_system->getAssetRoot(), ec);
    if (!ec && !rel.empty() && !pathEscapesRoot(rel)) {
      scene_virtual_path = eastl::string("assets/") + rel.generic_string().c_str();
    }
  }

  if (options.asset_registry != nullptr) {
    eastl::string existing;
    if (!scene_virtual_path.empty()) {
      existing = options.asset_registry->findGuidForPath(scene_virtual_path);
    }
    if (existing.empty()) {
      existing = options.asset_registry->allocateGuid();
    }
    out_scene.setGuid(existing);
  } else if (out_scene.getGuid().empty()) {
    out_scene.setGuid(generateGuidV4());
  }
  stats.scene_guid = out_scene.getGuid();
  stats.success = true;
  return stats;
}

SceneFlattenStats bakeSceneFlatten(const SceneFlattenOptions& options) {
  Scene scene;
  SceneFlattenStats stats = bakeSceneFlattenScene(options, scene);
  if (!stats.success) {
    return stats;
  }
  if (options.output_scene.empty()) {
    stats.success = false;
    stats.error_message = "output scene path is required";
    return stats;
  }

  eastl::string json;
  if (!SceneSerializer::serialize(scene, json, options.asset_registry)) {
    stats.success = false;
    stats.error_message = "SceneSerializer::serialize failed";
    return stats;
  }
  if (!writeTextFile(options.output_scene, json, options.file_system)) {
    stats.success = false;
    stats.error_message = "failed to write Scene Asset";
    return stats;
  }
  if (options.asset_registry != nullptr && options.file_system != nullptr) {
    std::error_code ec;
    const fs::path rel =
        fs::relative(options.output_scene, options.file_system->getAssetRoot(), ec);
    if (!ec && !rel.empty() && !pathEscapesRoot(rel)) {
      const eastl::string scene_virtual_path =
          eastl::string("assets/") + rel.generic_string().c_str();
      (void)options.asset_registry->ensureSceneAssetRegistered(scene_virtual_path);
      (void)options.asset_registry->save();
    }
  }
  LOG_INFO(
      "[scene-flatten] wrote {} (layout={}, nested={}, grouping={}, "
      "skip_id={}, alias_id={}, skip_file={}, meshes={}, col={} [box={}, "
      "sphere={}, capsule={}, cylinder={}, trimesh={}, static={}, area={}], "
      "topple={}, wiggle={})",
      options.output_scene.generic_string().c_str(), stats.layout_instances,
      stats.nested_instances, stats.grouping_entities, stats.skipped_missing_id,
      stats.aliased_missing_id, stats.skipped_missing_file,
      stats.imported_mesh_assets, stats.col_collider_entities,
      stats.col_box_entities, stats.col_sphere_entities,
      stats.col_capsule_entities, stats.col_cylinder_entities,
      stats.col_trimesh_entities, stats.col_static_entities,
      stats.col_area_entities, stats.topple_foliage_entities,
      stats.wiggle_bush_entities);
  return stats;
}

}  // namespace Blunder
