#include <chrono>
#include <cmath>

#include "runtime/function/scene/gltf_scene_importer.h"

#include <cgltf.h>

#include <cstdio>
#include <cstring>
#include <filesystem>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "EASTL/string.h"
#include "EASTL/unordered_map.h"
#include "EASTL/unordered_set.h"
#include "EASTL/vector.h"

#include "runtime/core/base/macro.h"
#include "runtime/core/math/coordinate_system.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/mesh_loader.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/gltf_collision_extras.h"
#include "runtime/function/scene/gltf_node_extras.h"
#include "runtime/function/scene/gltf_unit_scale.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset/asset_yaml.h"
#include "runtime/resource/asset/guid.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset_cook/mesh_cooker.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/asset_manager/asset_manager_gltf.h"
#include "runtime/resource/asset_registry/asset_registry.h"
#include "runtime/function/scene/skeleton_from_gltf.h"

namespace Blunder {

namespace {

void expandWorldAabb(AABB& bounds, bool& has_bounds, const glm::vec3& world) {
  if (!has_bounds) {
    bounds.min = world;
    bounds.max = world;
    has_bounds = true;
  } else {
    bounds.expandToInclude(world);
  }
}

void expandBoundsWithMesh(AABB& bounds, bool& has_bounds, const MeshAsset& mesh,
                          const glm::mat4& world_matrix) {
  const AABB& local = mesh.getLocalBounds();
  const glm::vec3 corners[8] = {
      {local.min.x, local.min.y, local.min.z},
      {local.min.x, local.min.y, local.max.z},
      {local.min.x, local.max.y, local.min.z},
      {local.min.x, local.max.y, local.max.z},
      {local.max.x, local.min.y, local.min.z},
      {local.max.x, local.min.y, local.max.z},
      {local.max.x, local.max.y, local.min.z},
      {local.max.x, local.max.y, local.max.z},
  };
  for (const glm::vec3& corner : corners) {
    expandWorldAabb(bounds, has_bounds,
                    glm::vec3(world_matrix * glm::vec4(corner, 1.0f)));
  }
}

EntityId findUnusedDirectChild(SceneInstance& scene, EntityId parent_id,
                               const eastl::string& name,
                               const eastl::unordered_set<EntityId>& used) {
  EntityId found = k_invalid_entity_id;
  if (!isValid(parent_id) || name.empty()) {
    return found;
  }
  scene.forEachChild(parent_id, [&](EntityId id, const Entity& entity) {
    if (isValid(found) || entity.isTombstoned()) {
      return;
    }
    if (used.find(id) != used.end()) {
      return;
    }
    if (entity.getName() == name) {
      found = id;
    }
  });
  return found;
}

bool isEntityOrDescendantOf(const SceneInstance& scene, EntityId root,
                            EntityId candidate) {
  EntityId current = candidate;
  while (isValid(current)) {
    if (current == root) {
      return true;
    }
    const Entity* entity = scene.getEntity(current);
    if (entity == nullptr) {
      break;
    }
    current = entity->getParentId();
  }
  return false;
}

EntityId findUnusedDescendant(SceneInstance& scene, EntityId root,
                              const eastl::string& name,
                              const eastl::unordered_set<EntityId>& used) {
  EntityId found = k_invalid_entity_id;
  if (!isValid(root) || name.empty()) {
    return found;
  }
  scene.forEachEntity([&](EntityId id, const Entity& entity) {
    if (isValid(found) || entity.isTombstoned() || id == root) {
      return;
    }
    if (used.find(id) != used.end() || entity.getName() != name) {
      return;
    }
    if (isEntityOrDescendantOf(scene, root, id)) {
      found = id;
    }
  });
  return found;
}

bool entityHoldsUniqueComponents(const SceneInstance& scene, EntityId id) {
  return scene.getLight(id) != nullptr || scene.getCamera(id) != nullptr ||
         scene.getFog(id) != nullptr || scene.getCollider(id) != nullptr ||
         scene.getCharacterController(id) != nullptr;
}

EntityId findReusableNamedEntity(SceneInstance& scene, EntityId attach_root,
                                 EntityId parent_id, const eastl::string& name,
                                 const eastl::unordered_set<EntityId>& used) {
  EntityId found = findUnusedDirectChild(scene, parent_id, name, used);
  if (isValid(found) && !entityHoldsUniqueComponents(scene, found)) {
    return found;
  }
  found = findUnusedDescendant(scene, attach_root, name, used);
  if (isValid(found) && entityHoldsUniqueComponents(scene, found)) {
    return k_invalid_entity_id;
  }
  return found;
}

bool copyGltfExtrasJson(const cgltf_data* data, const cgltf_extras& extras,
                        eastl::string& out_json) {
  if (data == nullptr) {
    return false;
  }
  cgltf_size size = 0;
  cgltf_copy_extras_json(data, &extras, nullptr, &size);
  if (size <= 1) {
    return false;
  }
  out_json.resize(size);
  if (cgltf_copy_extras_json(data, &extras, out_json.data(), &size) !=
      cgltf_result_success) {
    out_json.clear();
    return false;
  }
  if (!out_json.empty() && out_json.back() == '\0') {
    out_json.pop_back();
  }
  return !out_json.empty();
}

void maybeAttachCollisionExtras(SceneInstance& scene, EntityId entity_id,
                                const cgltf_data* data, const cgltf_mesh& mesh,
                                cgltf_size primitive_index) {
  ColliderComponent collider{};
  eastl::string extras_json;
  bool attached = false;
  if (copyGltfExtrasJson(data, mesh.extras, extras_json) &&
      parseCollisionExtrasJson(extras_json.c_str(), extras_json.size(), collider)) {
    attached = true;
  } else if (primitive_index < mesh.primitives_count &&
             copyGltfExtrasJson(data, mesh.primitives[primitive_index].extras,
                                extras_json) &&
             parseCollisionExtrasJson(extras_json.c_str(), extras_json.size(),
                                      collider)) {
    attached = true;
  }
  if (attached) {
    scene.setCollider(entity_id, eastl::move(collider));
  }
}

bool ancestorChainHasUniformScale(const SceneInstance& scene, EntityId start_parent,
                                  float scale) {
  EntityId current = start_parent;
  while (isValid(current)) {
    Vec3 position{};
    Quat rotation = glm::identity<Quat>();
    Vec3 parent_scale(1.0f);
    if (!scene.getTransform(current, position, rotation, parent_scale)) {
      break;
    }
    if (isUniformScale(parent_scale) &&
        std::fabs(parent_scale.x - scale) <= 1e-4f) {
      return true;
    }
    const Entity* entity = scene.getEntity(current);
    if (entity == nullptr) {
      break;
    }
    current = entity->getParentId();
  }
  return false;
}

void maybeAbsorbNodeScaleIntoAncestor(const SceneInstance& scene,
                                      EntityId parent_entity_id, Vec3& local_scale) {
  if (!isGltfCentimeterUniformScale(local_scale)) {
    return;
  }
  // Drop nodesQ0S 0.008 under an attach Unique so mesh verts stay centimetre
  // (matching identity GPU draws and courtyard Uniques). Also drop it when an
  // ancestor already carries the same uniform scale (no double 0.008).
  if (isValid(parent_entity_id) ||
      ancestorChainHasUniformScale(scene, parent_entity_id, local_scale.x)) {
    local_scale = Vec3(1.0f);
  }
}

void convertMeterSpaceUniquesBesideGltfScale(SceneInstance& scene,
                                             EntityId attach_root) {
  if (!isValid(attach_root)) {
    return;
  }
  Vec3 root_position{};
  Quat root_rotation = glm::identity<Quat>();
  Vec3 root_scale(1.0f);
  if (!scene.getTransform(attach_root, root_position, root_rotation, root_scale) ||
      !isGltfCentimeterUniformScale(root_scale)) {
    return;
  }

  const auto convert_if_meters = [&](EntityId id) {
    Entity* entity = scene.getEntity(id);
    if (entity == nullptr || entity->getParentId() != attach_root) {
      return;
    }
    const Vec3 local = entity->getPosition();
    if (!looksLikeMeterSpaceTranslation(local)) {
      return;
    }
    scene.setTransform(id, meterTranslationToGltfLocal(local, root_scale.x),
                       entity->getRotation(), entity->getScale());
  };

  scene.forEachLight(
      [&](EntityId id, const LightComponent&) { convert_if_meters(id); });
  scene.forEachCamera(
      [&](EntityId id, const CameraComponent&) { convert_if_meters(id); });
}

GltfSceneImporter::ImportResult importGltfDocument(
    AssetManager* asset_manager, GltfImportDocument& document,
    SceneInstance& scene_instance, EntityId attach_parent_entity) {
  GltfSceneImporter::ImportResult result{};
  cgltf_data* data = document.data;
  if (data == nullptr) {
    result.error_message = "glTF document is not open";
    return result;
  }
  const std::filesystem::path& absolute = document.absolute;
  const eastl::string& gltf_key = document.canonical_key;
  eastl::vector<EntityId> new_primitive_entities;
  eastl::unordered_set<EntityId> reused_ids;

  const auto visit_node = [&](const auto& visit_self, cgltf_node* node,
                              EntityId parent_entity_id) -> void {
    if (node == nullptr) {
      return;
    }

    const eastl::string node_name = gltfNodeDisplayName(node);
    // COL-* or collision_info extras → Collider Unique (no MeshRenderer). Detection Areas skip.
    if (gltfNodeNameStartsWith(node, "COL-") || gltfNodeHasCollisionExtras(node)) {
      eastl::string lower = node_name;
      for (size_t i = 0; i < lower.size(); ++i) {
        if (lower[i] >= 'A' && lower[i] <= 'Z') {
          lower[i] = static_cast<char>(lower[i] - 'A' + 'a');
        }
      }
      if (lower.find("detection") == eastl::string::npos) {
        ColliderComponent collider{};
        if (buildColliderFromGltfNode(node, collider)) {
          Vec3 local_position{};
          Quat local_rotation = glm::identity<Quat>();
          Vec3 local_scale(1.0f);
          decomposeCgltfNodeLocal(node, local_position, local_rotation, local_scale);
          maybeAbsorbNodeScaleIntoAncestor(scene_instance, parent_entity_id,
                                           local_scale);
          EntityId col_entity_id = findReusableNamedEntity(
              scene_instance, attach_parent_entity, parent_entity_id, node_name,
              reused_ids);
          if (isValid(col_entity_id)) {
            reused_ids.insert(col_entity_id);
            if (const Entity* existing = scene_instance.getEntity(col_entity_id);
                existing != nullptr &&
                existing->getParentId() != parent_entity_id) {
              scene_instance.setEntityParent(col_entity_id, parent_entity_id);
            }
            scene_instance.setTransform(col_entity_id, local_position, local_rotation,
                                        local_scale);
          } else {
            col_entity_id = scene_instance.createEntity(
                node_name, local_position, local_rotation, local_scale,
                parent_entity_id);
          }
          scene_instance.setCollider(col_entity_id, eastl::move(collider));
        }
      }
      for (cgltf_size child_index = 0; child_index < node->children_count;
           ++child_index) {
        visit_self(visit_self, node->children[child_index], parent_entity_id);
      }
      return;
    }
    eastl::string instance_asset_id;
    // Runtime attach/import is not the flatten bake: ignore instance_asset_id.
    if (gltfNodeInstanceAssetId(node, instance_asset_id)) {
      return;
    }
    Vec3 local_position{};
    Quat local_rotation = glm::identity<Quat>();
    Vec3 local_scale(1.0f);
    decomposeCgltfNodeLocal(node, local_position, local_rotation, local_scale);
    maybeAbsorbNodeScaleIntoAncestor(scene_instance, parent_entity_id,
                                     local_scale);

    EntityId node_entity_id = findReusableNamedEntity(
        scene_instance, attach_parent_entity, parent_entity_id, node_name,
        reused_ids);
    if (isValid(node_entity_id)) {
      reused_ids.insert(node_entity_id);
      if (const Entity* existing = scene_instance.getEntity(node_entity_id);
          existing != nullptr && existing->getParentId() != parent_entity_id) {
        scene_instance.setEntityParent(node_entity_id, parent_entity_id);
      }
      scene_instance.setTransform(node_entity_id, local_position, local_rotation,
                                  local_scale);
    } else {
      node_entity_id = scene_instance.createEntity(
          node_name, local_position, local_rotation, local_scale,
          parent_entity_id);
    }

    if (node->skin != nullptr) {
      // Host the skin Skeleton on the attach root (character Object that owns
      // AnimationTree / AnimationPlayer), not on every GEO mesh node. Multi-part
      // rigs ship skin on each GEO-*; populating per-node left mesh renderers
      // bound to rest-pose child Skeletons while the root Tree wrote poses
      // nowhere the GPU palette read.
      const EntityId skeleton_host_id =
          isValid(attach_parent_entity) ? attach_parent_entity : node_entity_id;
      Object* skin_object = scene_instance.ensureBoundObject(skeleton_host_id);
      if (skin_object != nullptr) {
        Skeleton* skeleton = skin_object->ensureSkeleton();
        const size_t joint_count =
            static_cast<size_t>(node->skin->joints_count);
        if (skeleton->getBoneCount() != joint_count) {
          if (skeleton->getBoneCount() > 0 && joint_count >= 200) {
            LOG_WARN(
                "[GltfSceneImporter] replace skeleton bones={} with joints={} "
                "on host {}",
                skeleton->getBoneCount(), joint_count,
                static_cast<unsigned>(skeleton_host_id));
          }
          populateSkeletonFromSkin(node->skin, *skeleton);
        }
      }
    }

    if (node->mesh != nullptr) {
      const size_t mesh_index = static_cast<size_t>(node->mesh - data->meshes);
      const cgltf_mesh& mesh = *node->mesh;
      for (cgltf_size primitive_index = 0;
           primitive_index < mesh.primitives_count; ++primitive_index) {
        const eastl::shared_ptr<MeshAsset> mesh_asset =
            asset_manager->loadMeshPrimitive(data, mesh_index,
                                             static_cast<size_t>(primitive_index),
                                             absolute, gltf_key, node->skin);
        if (!mesh_asset) {
          continue;
        }

        MeshRendererComponent renderer{};
        renderer.mesh = mesh_asset;
        renderer.material = mesh_asset->getMaterialAsset();
        if (renderer.material) {
          renderer.alpha_mode = renderer.material->getAlphaMode();
          renderer.alpha_cutoff = renderer.material->getAlphaCutoff();
          renderer.double_sided = renderer.material->isDoubleSided();
        }

        char primitive_name[128];
        std::snprintf(primitive_name, sizeof(primitive_name), "%s_prim%zu",
                      node_name.c_str(),
                      static_cast<size_t>(primitive_index));
        EntityId primitive_entity_id = findReusableNamedEntity(
            scene_instance, attach_parent_entity, node_entity_id,
            eastl::string(primitive_name), reused_ids);
        if (isValid(primitive_entity_id)) {
          reused_ids.insert(primitive_entity_id);
          if (const Entity* existing =
                  scene_instance.getEntity(primitive_entity_id);
              existing != nullptr && existing->getParentId() != node_entity_id) {
            scene_instance.setEntityParent(primitive_entity_id, node_entity_id);
          }
        } else {
          primitive_entity_id = scene_instance.createEntity(
              primitive_name, Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f),
              node_entity_id);
        }
        scene_instance.setMeshRenderer(primitive_entity_id, eastl::move(renderer));
        maybeAttachCollisionExtras(scene_instance, primitive_entity_id, data, mesh,
                                   primitive_index);
        new_primitive_entities.push_back(primitive_entity_id);
        ++result.mesh_primitive_count;
      }
    }

    for (cgltf_size child_index = 0; child_index < node->children_count;
         ++child_index) {
      visit_self(visit_self, node->children[child_index], node_entity_id);
    }
  };

  const EntityId root_parent =
      isValid(attach_parent_entity) ? attach_parent_entity : k_invalid_entity_id;

  if (data->scene != nullptr && data->scene->nodes_count > 0) {
    for (cgltf_size root_index = 0; root_index < data->scene->nodes_count;
         ++root_index) {
      visit_node(visit_node, data->scene->nodes[root_index], root_parent);
    }
  } else {
    for (cgltf_size node_index = 0; node_index < data->nodes_count; ++node_index) {
      cgltf_node* node = &data->nodes[node_index];
      if (node->parent == nullptr) {
        visit_node(visit_node, node, root_parent);
      }
    }
  }

  convertMeterSpaceUniquesBesideGltfScale(scene_instance, attach_parent_entity);
  scene_instance.markTransformsDirty();
  scene_instance.tick(0.0f);

  for (const EntityId entity_id : new_primitive_entities) {
    const MeshRendererComponent* renderer = scene_instance.getMeshRenderer(entity_id);
    if (renderer == nullptr || !renderer->mesh) {
      continue;
    }
    expandBoundsWithMesh(result.world_bounds, result.has_world_bounds,
                         *renderer->mesh, scene_instance.getWorldMatrix(entity_id));
  }

  result.success = result.mesh_primitive_count > 0;
  if (!result.success) {
    result.error_message = "No mesh primitives imported";
  }
  return result;
}

}  // namespace

GltfSceneImporter::ImportResult GltfSceneImporter::importIntoScene(
    AssetManager* asset_manager, const eastl::string& virtual_path,
    SceneInstance& scene_instance) {
  ImportResult result{};
  if (asset_manager == nullptr) {
    result.error_message = "AssetManager is null";
    return result;
  }

  GltfImportDocument document{};
  if (!asset_manager->openGltfImportDocument(virtual_path, document)) {
    result.error_message = "Failed to open glTF document";
    return result;
  }

  scene_instance.clear();
  scene_instance.setSourcePath(virtual_path);

  result = importGltfDocument(asset_manager, document, scene_instance,
                              k_invalid_entity_id);
  asset_manager->closeGltfImportDocument(document);

  if (result.has_world_bounds) {
    scene_instance.setWorldBounds(result.world_bounds);
  }

  LOG_INFO("[GltfSceneImporter] imported {} primitives from {} (bounds={})",
           result.mesh_primitive_count, virtual_path.c_str(),
           result.has_world_bounds ? "yes" : "no");

  return result;
}

GltfSceneImporter::ImportResult GltfSceneImporter::importUnderEntity(
    AssetManager* asset_manager, const eastl::string& mesh_or_gltf_path,
    SceneInstance& scene_instance, EntityId parent_entity_id) {
  ImportResult result{};
  if (asset_manager == nullptr) {
    result.error_message = "AssetManager is null";
    return result;
  }
  if (!isValid(parent_entity_id)) {
    result.error_message = "Parent entity is invalid";
    return result;
  }

  eastl::string gltf_virtual_path;
  if (!asset_manager->resolveGltfSourcePath(mesh_or_gltf_path, gltf_virtual_path)) {
    result.error_message = "Failed to resolve glTF source path";
    return result;
  }

  GltfImportDocument document{};
  if (!asset_manager->openGltfImportDocument(gltf_virtual_path, document)) {
    result.error_message = "Failed to open glTF document";
    return result;
  }

  result = importUnderOpenDocument(asset_manager, document, scene_instance,
                                   parent_entity_id);
  asset_manager->closeGltfImportDocument(document);

  LOG_INFO(
      "[GltfSceneImporter] imported {} primitives under entity from {} (bounds={})",
      result.mesh_primitive_count, mesh_or_gltf_path.c_str(),
      result.has_world_bounds ? "yes" : "no");

  return result;
}

GltfSceneImporter::ImportResult GltfSceneImporter::importUnderOpenDocument(
    AssetManager* asset_manager, GltfImportDocument& document,
    SceneInstance& scene_instance, EntityId parent_entity_id) {
  ImportResult result{};
  if (asset_manager == nullptr) {
    result.error_message = "AssetManager is null";
    return result;
  }
  if (!isValid(parent_entity_id)) {
    result.error_message = "Parent entity is invalid";
    return result;
  }
  if (document.data == nullptr) {
    result.error_message = "glTF document is not open";
    return result;
  }

  result = importGltfDocument(asset_manager, document, scene_instance,
                              parent_entity_id);

  if (result.has_world_bounds) {
    if (scene_instance.hasWorldBounds()) {
      AABB merged = scene_instance.getWorldBounds();
      merged.expandToInclude(result.world_bounds.min);
      merged.expandToInclude(result.world_bounds.max);
      scene_instance.setWorldBounds(merged);
    } else {
      scene_instance.setWorldBounds(result.world_bounds);
    }
  }

  return result;
}

namespace {

bool endsWithInsensitive(const eastl::string& value, const char* suffix) {
  const size_t suffix_length = std::strlen(suffix);
  if (value.size() < suffix_length) {
    return false;
  }
  for (size_t i = 0; i < suffix_length; ++i) {
    char a = value[value.size() - suffix_length + i];
    char b = suffix[i];
    if (a >= 'A' && a <= 'Z') {
      a = static_cast<char>(a - 'A' + 'a');
    }
    if (b >= 'A' && b <= 'Z') {
      b = static_cast<char>(b - 'A' + 'a');
    }
    if (a != b) {
      return false;
    }
  }
  return true;
}

bool meshRefLooksLikeAsset(const eastl::string& mesh_ref) {
  return isValidGuidFormat(mesh_ref) ||
         endsWithInsensitive(mesh_ref, ".mesh.yaml") ||
         endsWithInsensitive(mesh_ref, ".mesh.asset");
}

void bindMeshAssetRenderer(SceneInstance& instance, EntityId entity_id,
                           const eastl::shared_ptr<MeshAsset>& mesh) {
  MeshRendererComponent renderer{};
  renderer.mesh = mesh;
  renderer.material = mesh->getMaterialAsset();
  if (renderer.material) {
    renderer.alpha_mode = renderer.material->getAlphaMode();
    renderer.alpha_cutoff = renderer.material->getAlphaCutoff();
    renderer.double_sided = renderer.material->isDoubleSided();
  }
  instance.setMeshRenderer(entity_id, eastl::move(renderer));
}

void bindPendingMeshRenderer(SceneInstance& instance, EntityId entity_id,
                             const eastl::string& key) {
  MeshRendererComponent renderer{};
  renderer.pending_mesh_key = key;
  instance.setMeshRenderer(entity_id, eastl::move(renderer));
}

bool containsInsensitive(const eastl::string& value, const char* needle) {
  if (needle == nullptr || needle[0] == '\0') {
    return false;
  }
  const size_t needle_len = std::strlen(needle);
  if (value.size() < needle_len) {
    return false;
  }
  for (size_t i = 0; i + needle_len <= value.size(); ++i) {
    bool match = true;
    for (size_t j = 0; j < needle_len; ++j) {
      char a = value[i + j];
      char b = needle[j];
      if (a >= 'A' && a <= 'Z') {
        a = static_cast<char>(a - 'A' + 'a');
      }
      if (b >= 'A' && b <= 'Z') {
        b = static_cast<char>(b - 'A' + 'a');
      }
      if (a != b) {
        match = false;
        break;
      }
    }
    if (match) {
      return true;
    }
  }
  return false;
}

Vec3 resolveStreamFocus(const SceneInstance& instance) {
  Vec3 focus(0.0f);
  bool found_main = false;
  bool found_any = false;
  instance.forEachCamera([&](EntityId id, const CameraComponent& camera) {
    Vec3 position{};
    Quat rotation{};
    Vec3 scale{};
    if (!instance.getTransform(id, position, rotation, scale)) {
      return;
    }
    if (camera.is_main) {
      focus = position;
      found_main = true;
      return;
    }
    if (!found_main && !found_any) {
      focus = position;
      found_any = true;
    }
  });
  return focus;
}

uint32_t streamPriorityForEntity(const eastl::string& name, const Vec3& position,
                                 const Vec3& focus) {
  const float dx = position.x - focus.x;
  const float dy = position.y - focus.y;
  const float dz = position.z - focus.z;
  const float dist_sq = dx * dx + dy * dy + dz * dz;
  uint32_t priority = 100000u;
  if (dist_sq < 25.0f) {
    priority = 500000u;
  } else if (dist_sq < 400.0f) {
    priority = 400000u;
  } else if (dist_sq < 2500.0f) {
    priority = 300000u;
  } else if (dist_sq < 10000.0f) {
    priority = 200000u;
  }
  if (containsInsensitive(name, "rig") || containsInsensitive(name, "armature")) {
    priority += 1000000u;
  } else if (containsInsensitive(name, "hub")) {
    priority += 500000u;
  } else if (containsInsensitive(name, "player") ||
             containsInsensitive(name, "character")) {
    priority += 400000u;
  }
  return priority;
}

bool enqueueUniqueMesh(AssetManager* asset_manager, MeshLoader* mesh_loader,
                       const eastl::string& definition_ref,
                       const eastl::string& resolved_ref, uint32_t priority,
                       eastl::string& out_key) {
  out_key.clear();
  if (asset_manager == nullptr || mesh_loader == nullptr) {
    return false;
  }
  FileSystem* file_system = asset_manager->fileSystem();
  if (file_system == nullptr) {
    return false;
  }

  MeshLoader::Request request{};
  eastl::string virtual_path = resolved_ref.empty() ? definition_ref : resolved_ref;
  if (isValidGuidFormat(definition_ref)) {
    request.key = definition_ref;
    request.guid = definition_ref;
    if (!resolved_ref.empty() && !isValidGuidFormat(resolved_ref)) {
      virtual_path = resolved_ref;
    }
  } else {
    request.key = virtual_path;
  }
  request.virtual_path = virtual_path;
  request.priority = priority;

  if (endsWithInsensitive(virtual_path, ".mesh.yaml") ||
      endsWithInsensitive(virtual_path, ".mesh.asset")) {
    const char* relative = virtual_path.c_str();
    if (virtual_path.size() >= 7 &&
        (std::strncmp(relative, "assets/", 7) == 0 ||
         std::strncmp(relative, "Assets/", 7) == 0)) {
      relative += 7;
    }
    request.descriptor_path =
        file_system->resolveAsset(std::filesystem::path(relative));
    eastl::string yaml_text;
    MeshAssetDescriptor descriptor{};
    if (file_system->readText(request.descriptor_path, yaml_text) &&
        AssetYaml::parseMeshDescriptor(yaml_text, descriptor)) {
      if (request.guid.empty()) {
        request.guid = descriptor.guid;
      }
      if (!descriptor.source.empty()) {
        const char* source = descriptor.source.c_str();
        if (descriptor.source.size() >= 10 &&
            (std::strncmp(source, "resources/", 10) == 0 ||
             std::strncmp(source, "Resources/", 10) == 0)) {
          source += 10;
        }
        request.source_path =
            file_system->resolveResource(std::filesystem::path(source));
      }
      request.mesh_index = descriptor.import.mesh_index;
      request.primitive_index = descriptor.import.primitive_index;
    }
  }

  if (!request.guid.empty()) {
    request.cooked_path = cookedMeshPath(*file_system, request.guid);
    if (!isValidGuidFormat(request.key)) {
      request.key = request.guid;
    }
  }
  if (request.key.empty()) {
    request.key = definition_ref;
  }
  out_key = request.key;
  mesh_loader->request(request);
  return true;
}

}  // namespace

void GltfSceneImporter::attachEntityMeshes(AssetManager* asset_manager,
                                           SceneInstance& instance,
                                           const Scene& scene,
                                           MeshLoader* mesh_loader) {
  if (asset_manager == nullptr || !instance.instantiateCompleted()) {
    return;
  }

  eastl::unordered_map<eastl::string, GltfImportDocument> open_documents;
  eastl::unordered_map<eastl::string, eastl::shared_ptr<MeshAsset>> mesh_by_ref;
  eastl::unordered_map<eastl::string, eastl::string> stream_key_by_ref;
  eastl::unordered_map<eastl::string, bool> expand_hierarchy_by_ref;
  auto endsWithInsensitive = [](const eastl::string& value, const char* suffix) {
    const size_t suffix_len = std::strlen(suffix);
    if (value.size() < suffix_len) {
      return false;
    }
    const size_t start = value.size() - suffix_len;
    for (size_t i = 0; i < suffix_len; ++i) {
      char a = value[start + i];
      char b = suffix[i];
      if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
      if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
      if (a != b) return false;
    }
    return true;
  };
  auto meshDescriptorRequestsExpand = [&](const eastl::string& ref) -> bool {
    if (auto it = expand_hierarchy_by_ref.find(ref);
        it != expand_hierarchy_by_ref.end()) {
      return it->second;
    }
    bool expand = false;
    if (endsWithInsensitive(ref, ".mesh.yaml") ||
        endsWithInsensitive(ref, ".mesh.asset")) {
      FileSystem* fs = g_runtime_global_context.m_file_system.get();
      if (fs != nullptr) {
        eastl::string yaml_text;
        const std::filesystem::path abs =
            fs->resolveContentPath(std::filesystem::path(ref.c_str()));
        if (!abs.empty() && fs->readText(abs, yaml_text)) {
          MeshAssetDescriptor descriptor{};
          if (AssetYaml::parseMeshDescriptor(yaml_text, descriptor)) {
            expand = descriptor.import.expand_hierarchy;
          }
        }
      }
    }
    expand_hierarchy_by_ref[ref] = expand;
    return expand;
  };
  size_t mesh_asset_binds = 0;
  size_t gltf_imports = 0;
  size_t stream_enqueues = 0;
  size_t sibling_submeshes_attached = 0;

  struct SiblingSubmeshEntry {
    eastl::string virtual_path;
    eastl::string suffix;
    uint32_t mesh_index{0};
    uint32_t primitive_index{0};
  };
  struct NodeTrs {
    Vec3 position{0.0f};
    Quat rotation{glm::identity<Quat>()};
    Vec3 scale{1.0f};
    Mat4 matrix{1.0f};
  };
  struct GltfNodeTransformCacheEntry {
    bool has_mesh0{false};
    bool has_skin{false};
    Mat4 mesh0_engine{1.0f};
    eastl::unordered_map<uint32_t, NodeTrs> by_mesh_index;
  };
  eastl::unordered_map<eastl::string,
                       eastl::unordered_map<eastl::string, eastl::vector<SiblingSubmeshEntry>>>
      siblings_by_dir;
  eastl::unordered_map<eastl::string, eastl::string> gltf_source_by_ref;
  eastl::unordered_map<eastl::string, GltfNodeTransformCacheEntry> node_trs_by_gltf;

  auto parseMeshPrimSuffix = [](const eastl::string& stem,
                                eastl::string& out_base,
                                uint32_t& out_mesh_idx,
                                uint32_t& out_prim_idx,
                                eastl::string& out_suffix) -> bool {
    const size_t p_pos = stem.rfind('p');
    if (p_pos == eastl::string::npos || p_pos + 1 >= stem.size()) {
      return false;
    }
    for (size_t i = p_pos + 1; i < stem.size(); ++i) {
      if (stem[i] < '0' || stem[i] > '9') return false;
    }
    const size_t m_pos = stem.rfind("-m", p_pos);
    if (m_pos == eastl::string::npos || m_pos + 2 >= p_pos) {
      return false;
    }
    for (size_t i = m_pos + 2; i < p_pos; ++i) {
      if (stem[i] < '0' || stem[i] > '9') return false;
    }
    out_base = stem.substr(0, m_pos);
    out_suffix = stem.substr(m_pos);
    out_mesh_idx = static_cast<uint32_t>(std::strtoul(stem.c_str() + m_pos + 2, nullptr, 10));
    out_prim_idx = static_cast<uint32_t>(std::strtoul(stem.c_str() + p_pos + 1, nullptr, 10));
    return true;
  };

  auto splitMeshYamlPath = [&](const eastl::string& ref,
                               eastl::string& out_dir,
                               eastl::string& out_stem) -> bool {
    eastl::string lower_ext;
    if (endsWithInsensitive(ref, ".mesh.yaml")) {
      lower_ext = ref.substr(0, ref.size() - 10);
    } else if (endsWithInsensitive(ref, ".mesh.asset")) {
      lower_ext = ref.substr(0, ref.size() - 11);
    } else {
      return false;
    }
    const size_t slash = lower_ext.find_last_of("/\\");
    if (slash == eastl::string::npos) {
      return false;
    }
    out_dir = lower_ext.substr(0, slash);
    out_stem = lower_ext.substr(slash + 1);
    return !out_dir.empty() && !out_stem.empty();
  };

  auto getSiblings = [&](const eastl::string& dir,
                         const eastl::string& base_stem)
      -> const eastl::vector<SiblingSubmeshEntry>* {
    auto dir_it = siblings_by_dir.find(dir);
    if (dir_it == siblings_by_dir.end()) {
      auto& map = siblings_by_dir[dir];
      FileSystem* fs = g_runtime_global_context.m_file_system.get();
      if (fs != nullptr) {
        const std::filesystem::path abs_dir =
            fs->resolveContentPath(std::filesystem::path(dir.c_str()));
        std::error_code ec;
        if (!abs_dir.empty() && std::filesystem::is_directory(abs_dir, ec)) {
          for (const auto& entry : std::filesystem::directory_iterator(abs_dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string fname = entry.path().filename().generic_string();
            eastl::string fn(fname.c_str());
            if (!endsWithInsensitive(fn, ".mesh.yaml") &&
                !endsWithInsensitive(fn, ".mesh.asset")) {
              continue;
            }
            const size_t ext_len = endsWithInsensitive(fn, ".mesh.yaml") ? 10 : 11;
            const eastl::string stem = fn.substr(0, fn.size() - ext_len);
            eastl::string base, suffix;
            uint32_t m_idx = 0, p_idx = 0;
            if (!parseMeshPrimSuffix(stem, base, m_idx, p_idx, suffix)) {
              continue;
            }
            if (m_idx == 0 && p_idx == 0) continue;
            SiblingSubmeshEntry sib{};
            sib.virtual_path = dir + "/" + fn;
            sib.suffix = suffix;
            sib.mesh_index = m_idx;
            sib.primitive_index = p_idx;
            map[base].push_back(eastl::move(sib));
          }
        }
      }
      dir_it = siblings_by_dir.find(dir);
    }
    auto it = dir_it->second.find(base_stem);
    return it != dir_it->second.end() ? &it->second : nullptr;
  };

  auto getMeshSourceGltf = [&](const eastl::string& ref) -> eastl::string {
    if (auto it = gltf_source_by_ref.find(ref); it != gltf_source_by_ref.end()) {
      return it->second;
    }
    eastl::string source;
    FileSystem* fs = g_runtime_global_context.m_file_system.get();
    if (fs != nullptr) {
      eastl::string yaml_text;
      const std::filesystem::path abs =
          fs->resolveContentPath(std::filesystem::path(ref.c_str()));
      if (!abs.empty() && fs->readText(abs, yaml_text)) {
        MeshAssetDescriptor descriptor{};
        if (AssetYaml::parseMeshDescriptor(yaml_text, descriptor)) {
          source = descriptor.source;
        }
      }
    }
    gltf_source_by_ref[ref] = source;
    return source;
  };

  auto getNodeTransforms = [&](const eastl::string& gltf_virtual)
      -> const GltfNodeTransformCacheEntry* {
    if (gltf_virtual.empty()) {
      return nullptr;
    }
    auto it = node_trs_by_gltf.find(gltf_virtual);
    if (it != node_trs_by_gltf.end()) {
      return &it->second;
    }
    GltfNodeTransformCacheEntry cache{};
    GltfImportDocument doc{};
    if (asset_manager->openGltfImportDocument(gltf_virtual, doc)) {
      const cgltf_data* data = doc.data;
      if (data != nullptr) {
        for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
          const cgltf_node* node = &data->nodes[ni];
          if (node->skin != nullptr) {
            cache.has_skin = true;
          }
          if (node->mesh == nullptr) continue;
          const uint32_t m_idx = static_cast<uint32_t>(node->mesh - data->meshes);
          if (cache.by_mesh_index.find(m_idx) != cache.by_mesh_index.end()) {
            continue;
          }
          float world_gltf_raw[16]{};
          cgltf_node_transform_world(node, world_gltf_raw);
          const Mat4 world_gltf = glm::make_mat4(world_gltf_raw);
          const Mat4 world_eng = similarityGltfToEngine(world_gltf);
          NodeTrs trs{};
          trs.matrix = world_eng;
          trs.position = Vec3(world_eng[3]);
          trs.scale = Vec3(glm::length(Vec3(world_eng[0])),
                           glm::length(Vec3(world_eng[1])),
                           glm::length(Vec3(world_eng[2])));
          if (trs.scale.x > 1e-6f && trs.scale.y > 1e-6f && trs.scale.z > 1e-6f) {
            Mat3 rot_m(Vec3(world_eng[0]) / trs.scale.x,
                       Vec3(world_eng[1]) / trs.scale.y,
                       Vec3(world_eng[2]) / trs.scale.z);
            trs.rotation = glm::normalize(glm::quat_cast(rot_m));
          }
          if (m_idx == 0) {
            cache.has_mesh0 = true;
            cache.mesh0_engine = world_eng;
          }
          cache.by_mesh_index[m_idx] = trs;
        }
      }
      asset_manager->closeGltfImportDocument(doc);
    }
    return &node_trs_by_gltf.emplace(gltf_virtual, eastl::move(cache)).first->second;
  };

  auto decomposeTrs = [](const Mat4& m, Vec3& out_pos, Quat& out_rot,
                         Vec3& out_scale) {
    out_pos = Vec3(m[3]);
    out_scale = Vec3(glm::length(Vec3(m[0])), glm::length(Vec3(m[1])),
                     glm::length(Vec3(m[2])));
    out_rot = glm::identity<Quat>();
    if (out_scale.x > 1e-6f && out_scale.y > 1e-6f && out_scale.z > 1e-6f) {
      Mat3 rot_m(Vec3(m[0]) / out_scale.x, Vec3(m[1]) / out_scale.y,
                 Vec3(m[2]) / out_scale.z);
      out_rot = glm::normalize(glm::quat_cast(rot_m));
    }
  };

  auto shouldApplyLocalMesh0Transform = [&](const eastl::string& base_ref,
                                            const Vec3& entity_pos,
                                            const GltfNodeTransformCacheEntry** out_cache,
                                            Vec3& out_pos, Quat& out_rot,
                                            Vec3& out_scale) -> bool {
    *out_cache = nullptr;
    eastl::string dir, stem;
    if (!splitMeshYamlPath(base_ref, dir, stem)) return false;
    eastl::string dummy_base, dummy_suffix;
    uint32_t dm = 0, dp = 0;
    if (parseMeshPrimSuffix(stem, dummy_base, dm, dp, dummy_suffix)) {
      return false;
    }
    const eastl::string gltf_src = getMeshSourceGltf(base_ref);
    const auto* node_cache = getNodeTransforms(gltf_src);
    if (node_cache == nullptr || node_cache->has_skin ||
        !node_cache->has_mesh0) {
      return false;
    }
    decomposeTrs(node_cache->mesh0_engine, out_pos, out_rot, out_scale);
    // Apply mesh0's local glTF node transform for compact rotated props (e.g.
    // angled foliage patches, grass cards, knotholes). World-space scene-layer
    // glTFs (large mesh0 offsets) and entities whose position already equals
    // mesh0's offset keep the existing path to avoid double-applying offsets.
    const bool is_local = glm::length(out_pos) < 1.5f;
    const bool has_rotation = std::fabs(std::fabs(out_rot.w) - 1.0f) > 0.05f;
    const bool not_already_baked = glm::length(entity_pos - out_pos) > 0.05f;
    if (!is_local || !has_rotation || !not_already_baked) {
      return false;
    }
    *out_cache = node_cache;
    return true;
  };

  auto resolveMesh0Target = [&](EntityId host_id,
                                const eastl::string& host_name,
                                const Vec3& entity_pos,
                                const eastl::string& base_ref) -> EntityId {
    const GltfNodeTransformCacheEntry* node_cache = nullptr;
    Vec3 m0_pos(0.0f);
    Quat m0_rot = glm::identity<Quat>();
    Vec3 m0_scale(1.0f);
    if (!shouldApplyLocalMesh0Transform(base_ref, entity_pos, &node_cache,
                                        m0_pos, m0_rot, m0_scale)) {
      return host_id;
    }
    return instance.createEntity(host_name + "-m0p0", m0_pos, m0_rot, m0_scale,
                                 host_id);
  };

  auto attachSiblingSubmeshes = [&](EntityId host_id,
                                    const eastl::string& host_name,
                                    const Vec3& entity_pos,
                                    const eastl::string& base_ref,
                                    uint32_t stream_priority) {
    eastl::string dir, stem;
    if (!splitMeshYamlPath(base_ref, dir, stem)) return;
    eastl::string dummy_base, dummy_suffix;
    uint32_t dm = 0, dp = 0;
    if (parseMeshPrimSuffix(stem, dummy_base, dm, dp, dummy_suffix)) return;
    const auto* sibs = getSiblings(dir, stem);
    if (sibs == nullptr || sibs->empty()) return;
    const eastl::string gltf_src = getMeshSourceGltf(base_ref);
    const auto* node_cache = getNodeTransforms(gltf_src);
    if (node_cache != nullptr && node_cache->has_skin) return;

    const GltfNodeTransformCacheEntry* direct_cache = nullptr;
    Vec3 m0_pos(0.0f);
    Quat m0_rot = glm::identity<Quat>();
    Vec3 m0_scale(1.0f);
    const bool use_direct = shouldApplyLocalMesh0Transform(
        base_ref, entity_pos, &direct_cache, m0_pos, m0_rot, m0_scale);
    const Mat4 inv_mesh0 =
        (!use_direct && node_cache != nullptr && node_cache->has_mesh0)
            ? glm::inverse(node_cache->mesh0_engine)
            : Mat4(1.0f);

    for (const SiblingSubmeshEntry& sib : *sibs) {
      Vec3 local_pos(0.0f);
      Quat local_rot = glm::identity<Quat>();
      Vec3 local_scale(1.0f);
      if (node_cache != nullptr) {
        if (auto tit = node_cache->by_mesh_index.find(sib.mesh_index);
            tit != node_cache->by_mesh_index.end()) {
          const Mat4 rel =
              use_direct ? tit->second.matrix : (inv_mesh0 * tit->second.matrix);
          decomposeTrs(rel, local_pos, local_rot, local_scale);
        }
      }
      const eastl::string child_name = host_name + sib.suffix;
      const EntityId child_id = instance.createEntity(
          child_name, local_pos, local_rot, local_scale, host_id);
      if (auto streamed = stream_key_by_ref.find(sib.virtual_path);
          streamed != stream_key_by_ref.end()) {
        if (mesh_loader != nullptr) {
          mesh_loader->boostPriority(streamed->second, stream_priority);
        }
        bindPendingMeshRenderer(instance, child_id, streamed->second);
        ++sibling_submeshes_attached;
        continue;
      }
      if (auto cached = mesh_by_ref.find(sib.virtual_path);
          cached != mesh_by_ref.end()) {
        bindMeshAssetRenderer(instance, child_id, cached->second);
        ++sibling_submeshes_attached;
        continue;
      }
      if (mesh_loader != nullptr) {
        eastl::string stream_key;
        if (enqueueUniqueMesh(asset_manager, mesh_loader, sib.virtual_path,
                              sib.virtual_path, stream_priority, stream_key)) {
          stream_key_by_ref[sib.virtual_path] = stream_key;
          bindPendingMeshRenderer(instance, child_id, stream_key);
          ++stream_enqueues;
          ++sibling_submeshes_attached;
          continue;
        }
      }
      eastl::shared_ptr<MeshAsset> mesh = asset_manager->loadMesh(sib.virtual_path);
      if (mesh) {
        mesh_by_ref[sib.virtual_path] = mesh;
        bindMeshAssetRenderer(instance, child_id, mesh);
        ++sibling_submeshes_attached;
      }
    }
  };

  LOG_INFO("[GltfSceneImporter] attachEntityMeshes begin (entities={})",
           scene.getEntities().size());
  const auto attach_begin = std::chrono::steady_clock::now();
  const Vec3 stream_focus = resolveStreamFocus(instance);

  // Walk live entities, not findEntityByName. Duplicate names (character root
  // vs SubRoot bone) last-win the name map and would bind the glTF under the
  // wrong host. Snapshot count: import push_back must not visit new children.
  const size_t authored_count = instance.getEntityCount();
  for (size_t entity_index = 0; entity_index < authored_count; ++entity_index) {
    const EntityId entity_id = instance.getEntityIdAtIndex(entity_index);
    const Entity* entity = instance.getEntity(entity_id);
    if (entity == nullptr || entity->isTombstoned() ||
        entity->getMeshVirtualPath().empty()) {
      continue;
    }

    const eastl::string name = entity->getName();
    const Vec3 position = entity->getPosition();
    const eastl::string mesh_virtual_path = entity->getMeshVirtualPath();

    const uint32_t stream_priority =
        streamPriorityForEntity(name, position, stream_focus);

    auto resolveMeshRef = [&](const eastl::string& vpath) -> eastl::string {
      eastl::string ref = vpath;
      AssetRegistry* reg = g_runtime_global_context.m_asset_registry.get();
      if (isValidGuidFormat(ref) && reg != nullptr) {
        const eastl::string path = asset_manager->resolveGuidPath(ref, *reg);
        if (!path.empty()) {
          ref = path;
        }
      }
      return ref;
    };

    if (auto streamed = stream_key_by_ref.find(mesh_virtual_path);
        streamed != stream_key_by_ref.end()) {
      if (mesh_loader != nullptr) {
        mesh_loader->boostPriority(streamed->second, stream_priority);
      }
      const eastl::string resolved_ref = resolveMeshRef(mesh_virtual_path);
      const EntityId target_id =
          resolveMesh0Target(entity_id, name, position, resolved_ref);
      bindPendingMeshRenderer(instance, target_id, streamed->second);
      attachSiblingSubmeshes(entity_id, name, position, resolved_ref,
                             stream_priority);
      ++mesh_asset_binds;
      continue;
    }

    if (auto cached = mesh_by_ref.find(mesh_virtual_path);
        cached != mesh_by_ref.end()) {
      const eastl::string resolved_ref = resolveMeshRef(mesh_virtual_path);
      const EntityId target_id =
          resolveMesh0Target(entity_id, name, position, resolved_ref);
      bindMeshAssetRenderer(instance, target_id, cached->second);
      attachSiblingSubmeshes(entity_id, name, position, resolved_ref,
                             stream_priority);
      ++mesh_asset_binds;
      continue;
    }

    eastl::string mesh_ref = resolveMeshRef(mesh_virtual_path);
    AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();

    // Flattened Scene Assets stamp a Mesh Asset GUID on each instance entity.
    // Re-importing the source glTF graph under every copy walks/ticks the
    // whole document ~N times (large test scene: ~10k) and never leaves AppInit.
    // Meshes whose descriptor explicitly sets `import.expandHierarchy: true`
    // expand the full multi-mesh glTF hierarchy under the entity instead.
    if (!meshDescriptorRequestsExpand(mesh_ref) &&
        (meshRefLooksLikeAsset(mesh_virtual_path) ||
         meshRefLooksLikeAsset(mesh_ref))) {
      if (mesh_loader != nullptr) {
        eastl::string stream_key;
        if (enqueueUniqueMesh(asset_manager, mesh_loader, mesh_virtual_path,
                              mesh_ref, stream_priority, stream_key)) {
          stream_key_by_ref[mesh_virtual_path] = stream_key;
          const EntityId target_id =
              resolveMesh0Target(entity_id, name, position, mesh_ref);
          bindPendingMeshRenderer(instance, target_id, stream_key);
          attachSiblingSubmeshes(entity_id, name, position, mesh_ref,
                                 stream_priority);
          ++mesh_asset_binds;
          ++stream_enqueues;
          continue;
        }
      }
      eastl::shared_ptr<MeshAsset> mesh;
      if (isValidGuidFormat(mesh_virtual_path) && registry != nullptr) {
        mesh = asset_manager->loadMeshByGuid(mesh_virtual_path, *registry);
      }
      if (!mesh) {
        mesh = asset_manager->loadMesh(mesh_ref);
      }
      if (mesh) {
        mesh_by_ref[mesh_virtual_path] = mesh;
        const EntityId target_id =
            resolveMesh0Target(entity_id, name, position, mesh_ref);
        bindMeshAssetRenderer(instance, target_id, mesh);
        attachSiblingSubmeshes(entity_id, name, position, mesh_ref,
                               stream_priority);
        ++mesh_asset_binds;
        if (mesh_asset_binds % 1000 == 0) {
          LOG_INFO("[GltfSceneImporter] Mesh Asset binds so far: {}",
                   mesh_asset_binds);
        }
        continue;
      }
      LOG_WARN(
          "[GltfSceneImporter] Mesh Asset bind failed for '{}' ({}); "
          "falling back to glTF import",
          name.c_str(), mesh_ref.c_str());
    }

    eastl::string gltf_virtual_path;
    if (!asset_manager->resolveGltfSourcePath(mesh_ref, gltf_virtual_path)) {
      LOG_ERROR("[GltfSceneImporter] failed to resolve glTF source for '{}'",
                mesh_ref.c_str());
      continue;
    }

    auto cached = open_documents.find(gltf_virtual_path);
    if (cached == open_documents.end()) {
      GltfImportDocument document{};
      if (!asset_manager->openGltfImportDocument(gltf_virtual_path, document)) {
        LOG_ERROR("[GltfSceneImporter] failed to open glTF '{}' for entity '{}'",
                  gltf_virtual_path.c_str(), name.c_str());
        continue;
      }
      cached = open_documents.emplace(gltf_virtual_path, document).first;
    }

    const ImportResult import_result = importUnderOpenDocument(
        asset_manager, cached->second, instance, entity_id);
    if (!import_result.success) {
      LOG_ERROR("[GltfSceneImporter] failed to import mesh '{}' for entity '{}': {}",
                mesh_ref.c_str(), name.c_str(),
                import_result.error_message.c_str());
      continue;
    }
    ++gltf_imports;
  }

  if (sibling_submeshes_attached > 0) {
    instance.markTransformsDirty();
    instance.tick(0.0f);
  }

  for (auto& entry : open_documents) {
    asset_manager->closeGltfImportDocument(entry.second);
  }

  size_t hydrated = 0;
  if (mesh_loader == nullptr) {
    hydrated = asset_manager->tickDeferredGltfMaterials(~0u);
    instance.rebindMeshRendererMaterialsFromMeshes();
  }

  LOG_INFO(
      "[GltfSceneImporter] attached MeshRenderers in '{}' (mesh assets={}, "
      "gltf imports={}, unique={}, streamed={}, siblings={}, deferred_hydrate={}, {:.1f}ms)",
      instance.getSourcePath().c_str(), mesh_asset_binds, gltf_imports,
      mesh_by_ref.size() + stream_key_by_ref.size(), stream_enqueues,
      sibling_submeshes_attached, hydrated,
      std::chrono::duration<double, std::milli>(
          std::chrono::steady_clock::now() - attach_begin)
          .count());
}

}  // namespace Blunder
