#include "runtime/function/editor/editor_scene_edit_system.h"

#include <cstdio>
#include <cstring>

#include <glm/gtc/quaternion.hpp>

#include "runtime/core/base/macro.h"
#include "runtime/core/log/log_system.h"
#include "runtime/function/editor/ground_placement.h"
#include "runtime/resource/content_browser/content_browser_drop.h"
#include "runtime/function/scene/gltf_scene_importer.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/function/scene/scene_starter.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/editor/document_history.h"
#include "runtime/function/editor/document_history_helpers.h"
#include "runtime/function/editor/editor_commands.h"
#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/editor/hierarchy_system.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/project/editor_session_restore.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/scene_asset.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/asset_registry/asset_registry.h"
#include <filesystem>

namespace Blunder {

namespace {

constexpr const char* k_default_scene_path = "assets/Scenes/root.scene.asset";

std::filesystem::path resolveSceneAssetAbsolute(FileSystem* file_system,
                                                const eastl::string& virtual_path) {
  if (file_system == nullptr || virtual_path.empty()) {
    return {};
  }
  const eastl::string prefix_assets = "assets/";
  if (virtual_path.size() > prefix_assets.size() &&
      virtual_path.compare(0, prefix_assets.size(), prefix_assets) == 0) {
    const eastl::string relative =
        virtual_path.substr(prefix_assets.size(), virtual_path.size());
    return file_system->resolveAsset(std::filesystem::path(relative.c_str()));
  }
  return file_system->resolveAsset(std::filesystem::path(virtual_path.c_str()));
}

bool endsWithSuffix(const eastl::string& value, const char* suffix) {
  const size_t suffix_length = std::strlen(suffix);
  if (value.size() < suffix_length) {
    return false;
  }
  return value.compare(value.size() - suffix_length, suffix_length, suffix) ==
         0;
}

eastl::string entityStemFromAssetPath(const eastl::string& virtual_path) {
  const size_t slash = virtual_path.find_last_of('/');
  const eastl::string file_name =
      slash == eastl::string::npos
          ? virtual_path
          : virtual_path.substr(slash + 1, virtual_path.size());
  const size_t dot = file_name.find_last_of('.');
  if (dot == eastl::string::npos) {
    return file_name;
  }
  return file_name.substr(0, dot);
}

eastl::string makeUniqueEntityName(SceneInstance& instance,
                                   const eastl::string& stem) {
  if (instance.findEntityByName(stem) == k_invalid_entity_id) {
    return stem;
  }

  for (uint32_t index = 1; index < 10000; ++index) {
    char candidate[128];
    std::snprintf(candidate, sizeof(candidate), "%s_%u", stem.c_str(), index);
    if (instance.findEntityByName(eastl::string(candidate)) ==
        k_invalid_entity_id) {
      return eastl::string(candidate);
    }
  }
  return stem;
}

}  // namespace

void EditorSceneEditSystem::initialize(FileSystem* file_system,
                                       AssetManager* asset_manager,
                                       SceneSystem* scene_system) {
  m_file_system = file_system;
  m_asset_manager = asset_manager;
  m_scene_system = scene_system;
}

void EditorSceneEditSystem::setActiveScenePath(eastl::string virtual_path) {
  m_active_scene_virtual_path = eastl::move(virtual_path);
  m_dirty = false;
}

void EditorSceneEditSystem::retargetActiveScenePath(eastl::string virtual_path) {
  m_active_scene_virtual_path = eastl::move(virtual_path);
}

void EditorSceneEditSystem::closeActiveScene() {
  if (m_scene_system != nullptr) {
    if (SceneInstance* active = m_scene_system->getActiveInstance()) {
      m_scene_system->unloadSceneInstance(active);
      m_scene_system->setActiveInstance(nullptr);
    }
  }
  m_active_scene_virtual_path.clear();
  m_dirty = false;
  if (g_runtime_global_context.m_document_history) {
    g_runtime_global_context.m_document_history->clear();
  }
  g_runtime_global_context.closeAttachmentPreviewCards();
  if (g_runtime_global_context.m_editor_selection) {
    g_runtime_global_context.m_editor_selection->clearSelection();
  }
}

bool EditorSceneEditSystem::openScene(const eastl::string& virtual_path) {
  if (!m_scene_system || virtual_path.empty()) {
    return false;
  }

  if (g_runtime_global_context.m_asset_registry) {
    (void)g_runtime_global_context.m_asset_registry->ensureSceneAssetRegistered(
        virtual_path);
  }

  SceneInstance* active = m_scene_system->getActiveInstance();
  if (active != nullptr && active->getSourcePath() == virtual_path) {
    if (m_scene_system->needsMeshAttach(*active)) {
      LOG_WARN(
          "[EditorSceneEdit] reloading '{}' — scene file has mesh descriptors "
          "but runtime instance has no mesh renderers",
          virtual_path.c_str());
      m_scene_system->unloadSceneInstance(active);
      active = nullptr;
    }
    if (active != nullptr) {
      setActiveScenePath(virtual_path);
      if (g_runtime_global_context.m_document_history) {
        g_runtime_global_context.m_document_history->clear();
      }
      g_runtime_global_context.closeAttachmentPreviewCards();
      rememberEditorSessionLiveScenePath(virtual_path);
      // Same instance pointer: idle skip can still present a stale offscreen
      // while Inspector already shows this document (e.g. re-open Sponza).
      if (g_runtime_global_context.m_render_system) {
        g_runtime_global_context.m_render_system->notifyActiveSceneChanged();
      }
      return true;
    }
  }

  // Drop the previous document's Mesh Jobs before enqueue. loadScene then
  // setActiveInstance used to bump generation and discard the new GUIDs.
  SceneInstance* previous = m_scene_system->getActiveInstance();
  if (previous != nullptr) {
    m_scene_system->setActiveInstance(nullptr);
  }

  const eastl::shared_ptr<SceneInstance> instance =
      m_scene_system->loadScene(virtual_path);
  if (!instance) {
    LOG_ERROR("[EditorSceneEdit] failed to open scene '{}'", virtual_path.c_str());
    if (previous != nullptr) {
      m_scene_system->setActiveInstance(previous);
    }
    return false;
  }

  m_scene_system->setActiveInstance(instance.get());
  setActiveScenePath(virtual_path);

  if (g_runtime_global_context.m_document_history) {
    g_runtime_global_context.m_document_history->clear();
  }
  g_runtime_global_context.closeAttachmentPreviewCards();

  if (g_runtime_global_context.m_editor_selection) {
    g_runtime_global_context.m_editor_selection->clearSelection();
  }
  if (g_runtime_global_context.m_hierarchy) {
    g_runtime_global_context.m_hierarchy->clearExpanded();
    g_runtime_global_context.m_hierarchy->rebuildVisibleTree(instance.get());
    g_runtime_global_context.m_hierarchy->markDirty();
  }

  LOG_INFO("[EditorSceneEdit] opened scene '{}'", virtual_path.c_str());
  rememberEditorSessionLiveScenePath(virtual_path);
  return true;
}

bool EditorSceneEditSystem::saveActiveScene() {
  if (!m_file_system || !m_scene_system || m_active_scene_virtual_path.empty()) {
    LOG_ERROR("[EditorSceneEdit] save failed: system or path not ready");
    return false;
  }

  SceneInstance* instance = m_scene_system->getActiveInstance();
  if (instance == nullptr) {
    LOG_ERROR("[EditorSceneEdit] save failed: no active scene instance");
    return false;
  }

  eastl::string guid;
  if (m_asset_manager) {
    const eastl::shared_ptr<SceneAsset> asset =
        m_asset_manager->loadScene(m_active_scene_virtual_path);
    if (asset) {
      guid = asset->getScene().getGuid();
    }
  }

  AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
  if (registry != nullptr) {
    (void)registry->ensureSceneAssetRegistered(m_active_scene_virtual_path);
    if (guid.empty()) {
      guid = registry->findGuidForPath(m_active_scene_virtual_path);
    }
  }

  eastl::string json_text;
  if (!SceneSerializer::writeInstance(*instance, guid, json_text, registry)) {
    LOG_ERROR("[EditorSceneEdit] serialize failed");
    return false;
  }

  const std::filesystem::path absolute =
      resolveSceneAssetAbsolute(m_file_system, m_active_scene_virtual_path);
  if (absolute.empty() || !m_file_system->writeText(absolute, json_text)) {
    LOG_ERROR("[EditorSceneEdit] write failed: {}",
              absolute.generic_string().c_str());
    return false;
  }

  m_dirty = false;
  if (m_asset_manager) {
    m_asset_manager->invalidateSceneCache(m_active_scene_virtual_path);
  }
  if (g_runtime_global_context.m_document_history) {
    g_runtime_global_context.m_document_history->markSaveBaseline();
  }
  LOG_INFO("[EditorSceneEdit] saved '{}'", m_active_scene_virtual_path.c_str());
  return true;
}

SpawnAssetResult EditorSceneEditSystem::spawnMeshAsset(
    const eastl::string& asset_virtual_path, float window_x, float window_y) {
  SpawnAssetResult result{};
  if (!m_asset_manager || !m_scene_system) {
    return result;
  }

  if (m_scene_system->getActiveInstance() == nullptr) {
    if (!openScene(eastl::string(k_default_scene_path))) {
      LOG_ERROR("[EditorSceneEdit] spawn failed: no active scene");
      return result;
    }
  }

  SceneInstance* instance = m_scene_system->getActiveInstance();
  if (instance == nullptr) {
    return result;
  }

  const Vec3 position = groundPlacementFromWindow(window_x, window_y);
  const eastl::string entity_name =
      makeUniqueEntityName(*instance, entityStemFromAssetPath(asset_virtual_path));
  const EntityId entity_id = instance->createEntity(
      entity_name, position, glm::identity<Quat>(), Vec3(1.0f));
  if (Entity* spawned = instance->getEntity(entity_id)) {
    spawned->setMeshVirtualPath(asset_virtual_path);
  }

  const GltfSceneImporter::ImportResult import_result =
      GltfSceneImporter::importUnderEntity(m_asset_manager, asset_virtual_path,
                                           *instance, entity_id);
  if (!import_result.success) {
    const eastl::shared_ptr<MeshAsset> mesh =
        m_asset_manager->loadMesh(asset_virtual_path);
    if (!mesh) {
      LOG_ERROR("[EditorSceneEdit] spawn failed: cannot load mesh '{}': {}",
                asset_virtual_path.c_str(), import_result.error_message.c_str());
      instance->softDeleteEntity(entity_id);
      return result;
    }

    MeshRendererComponent renderer{};
    renderer.mesh = mesh;
    renderer.material = mesh->getMaterialAsset();
    if (renderer.material) {
      renderer.alpha_mode = renderer.material->getAlphaMode();
      renderer.alpha_cutoff = renderer.material->getAlphaCutoff();
      renderer.double_sided = renderer.material->isDoubleSided();
    }
    instance->setMeshRenderer(entity_id, eastl::move(renderer));
  }

  const SelectionSnapshot selection_before = currentSelectionSnapshot();
  if (g_runtime_global_context.m_editor_selection) {
    g_runtime_global_context.m_editor_selection->setSelection(entity_id);
  }
  pushDocumentCommand(makeSpawnEntityCommand(
      instance, entity_id, selection_before, SelectionSnapshot{entity_id}));

  if (g_runtime_global_context.m_hierarchy) {
    g_runtime_global_context.m_hierarchy->rebuildVisibleTree(instance);
    g_runtime_global_context.m_hierarchy->markDirty();
  }

  result.success = true;
  result.spawned_entity = entity_id;
  LOG_INFO("[EditorSceneEdit] spawned '{}' at ({}, {}, {})",
           entity_name.c_str(), position.x, position.y, position.z);
  return result;
}

SpawnAssetResult EditorSceneEditSystem::spawnAssetAtWindowPosition(
    const eastl::string& asset_virtual_path, float window_x, float window_y) {
  SpawnAssetResult result{};
  if (asset_virtual_path.empty()) {
    return result;
  }

  switch (classifyContentBrowserDrop(asset_virtual_path)) {
    case ContentBrowserDropKind::scene:
      result.success = openScene(asset_virtual_path);
      return result;
    case ContentBrowserDropKind::mesh:
      return spawnMeshAsset(asset_virtual_path, window_x, window_y);
    case ContentBrowserDropKind::animation_clip:
    case ContentBrowserDropKind::other:
      break;
  }

  LOG_WARN("[EditorSceneEdit] spawn unsupported asset type: {}",
           asset_virtual_path.c_str());
  return result;
}

bool EditorSceneEditSystem::softDeleteSelection() {
  if (!m_scene_system || !g_runtime_global_context.m_editor_selection ||
      !g_runtime_global_context.m_editor_selection->hasSelection()) {
    return false;
  }

  SceneInstance* instance = m_scene_system->getActiveInstance();
  if (instance == nullptr) {
    return false;
  }

  const EntityId entity_id =
      g_runtime_global_context.m_editor_selection->getSelection();
  if (!isValid(entity_id) || instance->isTombstoned(entity_id)) {
    return false;
  }

  eastl::string entity_name;
  if (const Entity* entity = instance->getEntity(entity_id)) {
    entity_name = entity->getName();
  }

  const SelectionSnapshot selection_before = currentSelectionSnapshot();
  if (!instance->softDeleteEntity(entity_id)) {
    return false;
  }

  g_runtime_global_context.m_editor_selection->clearSelection();
  pushDocumentCommand(makeSoftDeleteEntityCommand(
      instance, entity_id, selection_before, currentSelectionSnapshot(),
      deleteEntityCommandLabel(entity_name)));

  if (g_runtime_global_context.m_hierarchy) {
    g_runtime_global_context.m_hierarchy->rebuildVisibleTree(instance);
    g_runtime_global_context.m_hierarchy->markDirty();
  }

  return true;
}

namespace {

eastl::string normalizeFolderVirtualPath(eastl::string folder) {
  if (folder.empty()) {
    return "assets";
  }
  while (!folder.empty() && folder.back() == '/') {
    folder.pop_back();
  }
  if (folder.compare(0, 7, "assets/") != 0 && folder != "assets") {
    if (folder.compare(0, 6, "assets") == 0) {
      return folder;
    }
    return eastl::string("assets/") + folder;
  }
  return folder;
}

eastl::string makeUniqueSceneVirtualPath(FileSystem* file_system,
                                         const eastl::string& folder_virtual,
                                         const eastl::string& stem_base) {
  const eastl::string folder = normalizeFolderVirtualPath(folder_virtual);
  for (uint32_t index = 0; index < 10000; ++index) {
    eastl::string stem = stem_base;
    if (index > 0) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "_%u", index);
      stem.append(buf);
    }
    eastl::string virtual_path = folder;
    virtual_path.append("/");
    virtual_path.append(stem);
    virtual_path.append(".scene.asset");
    const std::filesystem::path absolute =
        resolveSceneAssetAbsolute(file_system, virtual_path);
    if (absolute.empty() || !file_system->exists(absolute)) {
      return virtual_path;
    }
  }
  return {};
}

eastl::string folderOfVirtualPath(const eastl::string& virtual_path) {
  const size_t slash = virtual_path.find_last_of('/');
  if (slash == eastl::string::npos) {
    return "assets";
  }
  return virtual_path.substr(0, slash);
}

}  // namespace

bool EditorSceneEditSystem::writeSceneDocument(const eastl::string& virtual_path,
                                               const Scene& scene) {
  if (!m_file_system || virtual_path.empty()) {
    return false;
  }

  AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
  eastl::string json_text;
  if (!SceneSerializer::serialize(scene, json_text, registry)) {
    LOG_ERROR("[EditorSceneEdit] serialize failed for {}", virtual_path.c_str());
    return false;
  }

  const std::filesystem::path absolute =
      resolveSceneAssetAbsolute(m_file_system, virtual_path);
  if (absolute.empty()) {
    return false;
  }
  m_file_system->ensureParentDirectory(absolute);
  if (!m_file_system->writeText(absolute, json_text)) {
    LOG_ERROR("[EditorSceneEdit] write failed: {}",
              absolute.generic_string().c_str());
    return false;
  }

  if (registry != nullptr) {
    (void)registry->ensureSceneAssetRegistered(virtual_path);
  }
  if (m_asset_manager) {
    m_asset_manager->invalidateSceneCache(virtual_path);
  }
  return true;
}

SceneAssetOpResult EditorSceneEditSystem::createNewSceneAsset(
    const eastl::string& folder_virtual_path) {
  SceneAssetOpResult result{};
  if (!m_file_system) {
    return result;
  }

  AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
  if (registry == nullptr) {
    LOG_ERROR("[EditorSceneEdit] createNewSceneAsset: no AssetRegistry");
    return result;
  }

  const eastl::string virtual_path =
      makeUniqueSceneVirtualPath(m_file_system, folder_virtual_path, "NewScene");
  if (virtual_path.empty()) {
    LOG_ERROR("[EditorSceneEdit] createNewSceneAsset: could not allocate path");
    return result;
  }

  Scene scene;
  scene.setGuid(registry->allocateGuid());
  scene.setName(entityStemFromAssetPath(virtual_path));

  appendNewSceneStarterEntities(scene.getEntities());

  if (!writeSceneDocument(virtual_path, scene)) {
    return result;
  }

  result.success = true;
  result.path = virtual_path;
  LOG_INFO("[EditorSceneEdit] created new scene '{}'", virtual_path.c_str());
  return result;
}

SceneAssetOpResult EditorSceneEditSystem::duplicateSceneAsset(
    const eastl::string& source_virtual_path) {
  SceneAssetOpResult result{};
  if (!m_file_system || !endsWithSuffix(source_virtual_path, ".scene.asset")) {
    return result;
  }

  AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
  if (registry == nullptr) {
    return result;
  }

  const std::filesystem::path source_absolute =
      resolveSceneAssetAbsolute(m_file_system, source_virtual_path);
  eastl::string json_text;
  if (source_absolute.empty() ||
      !m_file_system->readText(source_absolute, json_text)) {
    LOG_ERROR("[EditorSceneEdit] duplicate: cannot read {}",
              source_virtual_path.c_str());
    return result;
  }

  Scene scene;
  if (!SceneSerializer::deserialize(json_text, scene, registry)) {
    LOG_ERROR("[EditorSceneEdit] duplicate: deserialize failed for {}",
              source_virtual_path.c_str());
    return result;
  }

  const eastl::string stem =
      entityStemFromAssetPath(source_virtual_path) + "_Copy";
  const eastl::string virtual_path = makeUniqueSceneVirtualPath(
      m_file_system, folderOfVirtualPath(source_virtual_path), stem);
  if (virtual_path.empty()) {
    return result;
  }

  scene.setGuid(registry->allocateGuid());
  scene.setName(entityStemFromAssetPath(virtual_path));
  if (!writeSceneDocument(virtual_path, scene)) {
    return result;
  }

  result.success = true;
  result.path = virtual_path;
  LOG_INFO("[EditorSceneEdit] duplicated '{}' -> '{}'",
           source_virtual_path.c_str(), virtual_path.c_str());
  return result;
}

SceneAssetOpResult EditorSceneEditSystem::exportLiveSceneToNewPath(
    const eastl::string& virtual_path) {
  SceneAssetOpResult result{};
  if (!m_file_system || !m_scene_system || virtual_path.empty()) {
    return result;
  }

  SceneInstance* instance = m_scene_system->getActiveInstance();
  if (instance == nullptr) {
    LOG_ERROR("[EditorSceneEdit] Save As failed: no active scene instance");
    return result;
  }

  AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
  if (registry == nullptr) {
    return result;
  }

  const eastl::string guid = registry->allocateGuid();
  eastl::string json_text;
  if (!SceneSerializer::writeInstance(*instance, guid, json_text, registry)) {
    LOG_ERROR("[EditorSceneEdit] Save As serialize failed");
    return result;
  }
  const std::filesystem::path absolute =
      resolveSceneAssetAbsolute(m_file_system, virtual_path);
  if (absolute.empty()) {
    return result;
  }
  m_file_system->ensureParentDirectory(absolute);
  if (!m_file_system->writeText(absolute, json_text)) {
    LOG_ERROR("[EditorSceneEdit] Save As write failed: {}",
              absolute.generic_string().c_str());
    return result;
  }
  (void)registry->ensureSceneAssetRegistered(virtual_path);
  if (m_asset_manager) {
    m_asset_manager->invalidateSceneCache(virtual_path);
  }

  instance->setSourcePath(virtual_path);
  m_active_scene_virtual_path = virtual_path;
  m_dirty = false;
  if (g_runtime_global_context.m_document_history) {
    g_runtime_global_context.m_document_history->markSaveBaseline();
  }

  result.success = true;
  result.path = virtual_path;
  LOG_INFO("[EditorSceneEdit] Save As -> '{}'", virtual_path.c_str());
  return result;
}

SceneAssetOpResult EditorSceneEditSystem::saveActiveSceneAs() {
  SceneAssetOpResult result{};
  if (!m_file_system || m_active_scene_virtual_path.empty()) {
    LOG_ERROR("[EditorSceneEdit] Save As failed: no active scene path");
    return result;
  }

  const eastl::string stem =
      entityStemFromAssetPath(m_active_scene_virtual_path) + "_Copy";
  const eastl::string virtual_path = makeUniqueSceneVirtualPath(
      m_file_system, folderOfVirtualPath(m_active_scene_virtual_path),
      stem.empty() ? eastl::string("NewScene_Copy") : stem);
  if (virtual_path.empty()) {
    return result;
  }
  return exportLiveSceneToNewPath(virtual_path);
}

}  // namespace Blunder
