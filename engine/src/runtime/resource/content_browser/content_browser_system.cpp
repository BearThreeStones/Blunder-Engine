#include "runtime/resource/content_browser/content_browser_system.h"

#include <cstdio>
#include <cstring>

#include <filesystem>

#include "runtime/core/base/macro.h"
#include "runtime/core/boot_work_heartbeat.h"
#include "runtime/project/editor_detection_settings.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/asset_registry/asset_registry.h"
#include "runtime/resource/content/content_index.h"
#include "runtime/resource/content_browser/content_browser_names.h"
#include "runtime/resource/content_browser/content_browser_view.h"
#include "runtime/resource/thumbnail/thumbnail_generation_queue.h"
#include "runtime/resource/thumbnail/thumbnail_generator.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/editor/editor_scene_edit_system.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"

namespace Blunder {

namespace {

namespace fs = std::filesystem;

bool endsWith(const eastl::string& value, const char* suffix) {
  const size_t suffix_length = std::strlen(suffix);
  if (value.size() < suffix_length) {
    return false;
  }
  return value.compare(value.size() - suffix_length, suffix_length, suffix) == 0;
}

eastl::string parentVirtualPath(const eastl::string& virtual_path) {
  if (virtual_path.empty()) {
    return eastl::string();
  }
  // Strip a trailing slash so "assets/Meshes/" yields parent "assets/",
  // not the path itself.
  size_t end = virtual_path.size();
  if (virtual_path.back() == '/' && end > 1) {
    --end;
  }
  const size_t slash = virtual_path.find_last_of('/', end - 1);
  if (slash == eastl::string::npos) {
    return eastl::string();
  }
  return virtual_path.substr(0, slash + 1);
}

eastl::string normalizeFolderVirtualPath(const eastl::string& virtual_path) {
  eastl::string folder = virtual_path;
  if (!folder.empty() && folder.back() != '/') {
    folder.push_back('/');
  }
  return folder;
}

void retargetOpenSceneIfMoved(const eastl::string& from, const eastl::string& to) {
  EditorSceneEditSystem* edit = g_runtime_global_context.m_editor_scene_edit.get();
  if (edit == nullptr || from.empty() || to.empty() || from == to) {
    return;
  }
  const eastl::string& active = edit->activeScenePath();
  if (active.empty()) {
    return;
  }
  eastl::string next;
  if (active == from) {
    next = to;
  } else if (from.back() == '/' && active.size() >= from.size() &&
             active.compare(0, from.size(), from) == 0) {
    next = to;
    next.append(active.c_str() + from.size());
  }
  if (next.empty() || next == active) {
    return;
  }
  edit->retargetActiveScenePath(next);
  if (g_runtime_global_context.m_scene_system) {
    if (SceneInstance* instance =
            g_runtime_global_context.m_scene_system->getActiveInstance()) {
      instance->setSourcePath(next);
    }
  }
}

}  // namespace

void ContentBrowserSystem::initialize(const ContentBrowserInit& init) {
  m_file_system = init.file_system;
  m_asset_manager = init.asset_manager;
  m_thumbnail_generator = init.thumbnail_generator;
  m_active_root = ContentRoot::Assets;
  m_selected_folder = rootVirtualPath(m_active_root);
  m_is_initialized = m_file_system != nullptr && m_thumbnail_generator != nullptr;
  m_file_watch.initialize(m_file_system);
  m_file_watch.setInvalidateTargets(init.asset_compiler, init.asset_registry);
  m_asset_registry = init.asset_registry;
}

void ContentBrowserSystem::shutdown() {
  stopFileWatch();
  m_file_watch.setReimportTarget(nullptr);
  m_file_watch.setInvalidateTargets(nullptr, nullptr);
  m_file_watch.shutdown();
  m_entries.clear();
  m_entry_index.clear();
  m_expanded_folders.clear();
  m_tree_rows.clear();
  m_grid_items.clear();
  m_drag.reset();
  m_file_system = nullptr;
  m_asset_manager = nullptr;
  m_thumbnail_generator = nullptr;
  m_asset_registry = nullptr;
  m_pending_inline_rename_path.clear();
  m_is_initialized = false;
}

eastl::string ContentBrowserSystem::rootVirtualPath(ContentRoot root) {
  if (root == ContentRoot::Assets) {
    return eastl::string("assets/");
  }
  if (root == ContentRoot::Scripts) {
    return eastl::string("scripts/");
  }
  return eastl::string("resources/");
}

ContentRoot ContentBrowserSystem::rootFromVirtualPath(
    const eastl::string& virtual_path) {
  if (virtual_path.compare(0, 7, "assets/") == 0 ||
      virtual_path == "assets") {
    return ContentRoot::Assets;
  }
  if (virtual_path.compare(0, 8, "scripts/") == 0 ||
      virtual_path == "scripts") {
    return ContentRoot::Scripts;
  }
  return ContentRoot::Resources;
}

eastl::string ContentBrowserSystem::displayNameFromPath(
    const eastl::string& virtual_path) {
  if (virtual_path.empty()) {
    return eastl::string();
  }
  size_t end = virtual_path.size();
  if (virtual_path.back() == '/') {
    end -= 1;
  }
  const size_t slash = virtual_path.find_last_of('/', end - 1);
  if (slash == eastl::string::npos) {
    return virtual_path.substr(0, end);
  }
  return virtual_path.substr(slash + 1, end - slash - 1);
}

bool ContentBrowserSystem::isDescendantPath(const eastl::string& ancestor,
                                            const eastl::string& path) {
  if (ancestor.empty() || path.empty()) {
    return false;
  }
  const eastl::string prefix = normalizeFolderVirtualPath(ancestor);
  if (path.size() <= prefix.size()) {
    return false;
  }
  return path.compare(0, prefix.size(), prefix) == 0;
}

eastl::string ContentBrowserSystem::joinVirtualPath(
    const eastl::string& folder, const eastl::string& file_name) {
  eastl::string result = folder;
  if (!result.empty() && result.back() != '/') {
    result.push_back('/');
  }
  result.append(file_name);
  return result;
}

std::filesystem::path ContentBrowserSystem::resolveVirtualAbsolute(
    const eastl::string& virtual_path) const {
  ASSERT(m_file_system);
  const ContentRoot root = rootFromVirtualPath(virtual_path);
  eastl::string relative = virtual_path;
  if (root == ContentRoot::Assets) {
    if (relative.compare(0, 7, "assets/") == 0) {
      relative.erase(0, 7);
    }
    return m_file_system->resolveAsset(
        std::filesystem::path(relative.c_str()));
  }
  if (root == ContentRoot::Scripts) {
    if (relative.compare(0, 8, "scripts/") == 0) {
      relative.erase(0, 8);
    }
    return m_file_system->resolveScript(
        std::filesystem::path(relative.c_str()));
  }
  if (relative.compare(0, 10, "resources/") == 0) {
    relative.erase(0, 10);
  }
  return m_file_system->resolveResource(
      std::filesystem::path(relative.c_str()));
}

eastl::string ContentBrowserSystem::makeUniqueDestinationName(
    const eastl::string& folder_virtual, const eastl::string& file_name) const {
  eastl::string candidate = joinVirtualPath(folder_virtual, file_name);
  const fs::path absolute = resolveVirtualAbsolute(candidate);
  if (!findEntry(candidate) && !m_file_system->exists(absolute)) {
    return file_name;
  }

  const size_t dot = file_name.find_last_of('.');
  eastl::string stem =
      dot == eastl::string::npos ? file_name : file_name.substr(0, dot);
  eastl::string ext =
      dot == eastl::string::npos ? eastl::string() : file_name.substr(dot);

  for (uint32_t index = 1; index < 10000; ++index) {
    char suffix[16];
    std::snprintf(suffix, sizeof(suffix), "_%u", index);
    eastl::string alt_name = stem;
    alt_name.append(suffix);
    alt_name.append(ext);
    candidate = joinVirtualPath(folder_virtual, alt_name);
    if (!findEntry(candidate)) {
      const fs::path absolute = resolveVirtualAbsolute(candidate);
      if (!m_file_system->exists(absolute)) {
        return alt_name;
      }
    }
  }
  return file_name;
}

ContentBrowserMutateResult ContentBrowserSystem::failMutate(
    const char* message) const {
  ContentBrowserMutateResult result{};
  result.error = message;
  LOG_WARN("[ContentBrowser] {}", message);
  return result;
}

bool ContentBrowserSystem::isAssetsRootPath(
    const eastl::string& virtual_path) const {
  return virtual_path == "assets" || virtual_path == "assets/";
}

bool ContentBrowserSystem::siblingTaken(const eastl::string& parent_folder,
                                        const eastl::string& name,
                                        bool as_directory) const {
  eastl::string candidate = joinVirtualPath(parent_folder, name);
  if (as_directory) {
    candidate = normalizeFolderVirtualPath(candidate);
  }
  if (findEntry(candidate) != nullptr) {
    return true;
  }
  return m_file_system->exists(resolveVirtualAbsolute(candidate));
}

void ContentBrowserSystem::remapRegistryPrefix(
    const eastl::string& from_prefix, const eastl::string& to_prefix) {
  if (m_asset_registry == nullptr || from_prefix.empty() ||
      from_prefix == to_prefix) {
    return;
  }
  const auto entries = m_asset_registry->registeredEntries();
  for (const auto& pair : entries) {
    const eastl::string& path = pair.second;
    const bool exact = path == from_prefix;
    const bool nested =
        from_prefix.back() == '/' && path.size() > from_prefix.size() &&
        path.compare(0, from_prefix.size(), from_prefix) == 0;
    if (!exact && !nested) {
      continue;
    }
    eastl::string new_path = to_prefix;
    if (path.size() > from_prefix.size()) {
      new_path.append(path.c_str() + from_prefix.size());
    }
    m_asset_registry->registerAsset(pair.first, new_path);
  }
}

void ContentBrowserSystem::retargetSelectedFolder(
    const eastl::string& from_prefix, const eastl::string& to_prefix) {
  if (from_prefix.empty() || m_selected_folder.empty()) {
    return;
  }
  if (m_selected_folder == from_prefix) {
    m_selected_folder = to_prefix;
    return;
  }
  if (from_prefix.back() == '/' &&
      isDescendantPath(from_prefix, m_selected_folder)) {
    eastl::string next = to_prefix;
    next.append(m_selected_folder.c_str() + from_prefix.size());
    m_selected_folder = next;
  }
}

ContentBrowserMutateResult ContentBrowserSystem::createFolder(
    const eastl::string& parent_virtual_path) {
  ContentBrowserMutateResult result{};
  if (!m_is_initialized) {
    return failMutate("createFolder: not initialized");
  }
  if (m_entries.empty()) {
    refresh();
  }
  const eastl::string parent = normalizeFolderVirtualPath(parent_virtual_path);
  if (rootFromVirtualPath(parent) != ContentRoot::Assets) {
    return failMutate("createFolder: Assets tree only");
  }
  const ContentEntry* parent_entry = findEntry(parent);
  if (parent_entry == nullptr || !parent_entry->is_directory) {
    return failMutate("createFolder: parent is not a folder");
  }

  struct TakenCtx {
    const ContentBrowserSystem* self;
    eastl::string parent;
  } ctx{this, parent};
  const auto taken = [](const eastl::string& name, void* user) -> bool {
    const TakenCtx* taken_ctx = static_cast<const TakenCtx*>(user);
    return taken_ctx->self->siblingTaken(taken_ctx->parent, name, true);
  };
  const eastl::string name = uniqueNewFolderName(taken, &ctx);
  eastl::string dest = joinVirtualPath(parent, name);
  dest = normalizeFolderVirtualPath(dest);
  const fs::path abs = resolveVirtualAbsolute(dest);
  if (!m_file_system->createDirectory(abs)) {
    return failMutate("createFolder: createDirectory failed");
  }
  refresh();
  m_pending_inline_rename_path = dest;
  result.success = true;
  result.virtual_path = dest;
  LOG_INFO("[ContentBrowser] created folder {}", dest.c_str());
  return result;
}

void ContentBrowserSystem::beginInlineRename(const eastl::string& virtual_path) {
  if (!m_is_initialized || virtual_path.empty() ||
      isAssetsRootPath(virtual_path)) {
    m_pending_inline_rename_path.clear();
    return;
  }
  const ContentEntry* entry = findEntry(virtual_path);
  if (entry == nullptr) {
    m_pending_inline_rename_path.clear();
    return;
  }
  m_pending_inline_rename_path = entry->is_directory
                                     ? normalizeFolderVirtualPath(entry->virtual_path)
                                     : entry->virtual_path;
}

ContentBrowserMutateResult ContentBrowserSystem::renameEntry(
    const eastl::string& virtual_path, const eastl::string& new_name) {
  ContentBrowserMutateResult result{};
  if (!m_is_initialized) {
    return failMutate("renameEntry: not initialized");
  }
  if (m_entries.empty()) {
    refresh();
  }
  if (isAssetsRootPath(virtual_path)) {
    return failMutate("renameEntry: cannot rename Assets root");
  }
  const ContentEntry* source = findEntry(virtual_path);
  if (source == nullptr) {
    return failMutate("renameEntry: missing entry");
  }
  if (rootFromVirtualPath(source->virtual_path) != ContentRoot::Assets) {
    return failMutate("renameEntry: Assets tree only");
  }

  const eastl::string trimmed = trimBrowserEntryName(new_name);
  if (!isLegalBrowserEntryName(trimmed)) {
    result.error = "illegal name";
    return result;
  }

  const eastl::string parent = parentVirtualPath(source->virtual_path);
  eastl::string dest_name = trimmed;
  if (!source->is_directory) {
    eastl::string old_stem;
    eastl::string suffix;
    splitBrowserFileName(displayNameFromPath(source->virtual_path), old_stem,
                         suffix);
    dest_name = trimmed;
    dest_name.append(suffix);
  }
  eastl::string dest = joinVirtualPath(parent, dest_name);
  if (source->is_directory) {
    dest = normalizeFolderVirtualPath(dest);
  }
  eastl::string source_key = source->is_directory
                                 ? normalizeFolderVirtualPath(source->virtual_path)
                                 : source->virtual_path;
  if (dest == source_key) {
    result.success = true;
    result.virtual_path = dest;
    m_pending_inline_rename_path.clear();
    return result;
  }
  if (findEntry(dest) != nullptr ||
      m_file_system->exists(resolveVirtualAbsolute(dest))) {
    result.error = "collision";
    return result;
  }

  if (!m_file_system->movePath(resolveVirtualAbsolute(source_key),
                               resolveVirtualAbsolute(dest))) {
    return failMutate("renameEntry: movePath failed");
  }
  remapRegistryPrefix(source_key, dest);
  retargetSelectedFolder(source_key, dest);
  retargetOpenSceneIfMoved(source_key, dest);
  m_pending_inline_rename_path.clear();
  refresh();
  result.success = true;
  result.virtual_path = dest;
  LOG_INFO("[ContentBrowser] renamed {} -> {}", source_key.c_str(),
           dest.c_str());
  return result;
}

bool ContentBrowserSystem::removeEmptyFolder(
    const eastl::string& virtual_path) {
  if (!m_is_initialized || virtual_path.empty() ||
      isAssetsRootPath(virtual_path)) {
    return false;
  }
  const eastl::string dest = normalizeFolderVirtualPath(virtual_path);
  if (rootFromVirtualPath(dest) != ContentRoot::Assets) {
    return false;
  }
  const fs::path abs = resolveVirtualAbsolute(dest);
  if (!m_file_system->removeEmptyDirectory(abs)) {
    return false;
  }
  if (m_pending_inline_rename_path == dest) {
    m_pending_inline_rename_path.clear();
  }
  refresh();
  LOG_INFO("[ContentBrowser] removed empty folder {}", dest.c_str());
  return true;
}

bool ContentBrowserSystem::recreateFolder(const eastl::string& virtual_path) {
  if (!m_is_initialized || virtual_path.empty() ||
      isAssetsRootPath(virtual_path)) {
    return false;
  }
  const eastl::string dest = normalizeFolderVirtualPath(virtual_path);
  if (rootFromVirtualPath(dest) != ContentRoot::Assets) {
    return false;
  }
  const fs::path abs = resolveVirtualAbsolute(dest);
  if (m_file_system->isDirectory(abs)) {
    refresh();
    return true;
  }
  if (!m_file_system->createDirectory(abs)) {
    return false;
  }
  refresh();
  LOG_INFO("[ContentBrowser] recreated folder {}", dest.c_str());
  return true;
}

void ContentBrowserSystem::setActiveRoot(ContentRoot root) {
  m_active_root = root;
  m_selected_folder = rootVirtualPath(root);
  m_expanded_folders.clear();
  m_expanded_folders[m_selected_folder] = true;
  rebuildVisibleTree();
  rebuildGrid();
  rebuildPathSegments();
}

void ContentBrowserSystem::setSelectedFolder(const eastl::string& virtual_path) {
  if (virtual_path.empty()) {
    return;
  }
  m_selected_folder = virtual_path;
  if (!endsWith(m_selected_folder, "/")) {
    m_selected_folder.push_back('/');
  }
  m_expanded_folders[m_selected_folder] = true;
  rebuildVisibleTree();
  rebuildGrid();
  rebuildPathSegments();
}

void ContentBrowserSystem::toggleFolderExpanded(
    const eastl::string& virtual_path) {
  eastl::string folder = virtual_path;
  if (!folder.empty() && !endsWith(folder, "/")) {
    folder.push_back('/');
  }
  const bool expanded_before = isFolderExpanded(folder);
  m_expanded_folders[folder] = !expanded_before;
  rebuildVisibleTree();
}

void ContentBrowserSystem::setSearchFilter(const eastl::string& filter) {
  m_search_filter = filter;
  rebuildGrid();
}

void ContentBrowserSystem::setGridSort(BrowserGridSortColumn column) {
  toggleBrowserGridSort(m_grid_sort_column, m_grid_sort_ascending, column);
  rebuildGrid();
}

bool ContentBrowserSystem::isFolderExpanded(
    const eastl::string& virtual_path) const {
  const auto it = m_expanded_folders.find(virtual_path);
  if (it != m_expanded_folders.end()) {
    return it->second;
  }
  return virtual_path == rootVirtualPath(m_active_root);
}

void ContentBrowserSystem::indexEntries() {
  m_entry_index.clear();
  for (size_t index = 0; index < m_entries.size(); ++index) {
    m_entry_index[m_entries[index].virtual_path] = index;
  }
}

const ContentEntry* ContentBrowserSystem::findEntry(
    const eastl::string& virtual_path) const {
  const auto it = m_entry_index.find(virtual_path);
  if (it != m_entry_index.end()) {
    return &m_entries[it->second];
  }
  // Directories are indexed with a trailing slash; UI paths may omit it.
  if (!virtual_path.empty() && virtual_path.back() != '/') {
    eastl::string with_slash = virtual_path;
    with_slash.push_back('/');
    const auto slash_it = m_entry_index.find(with_slash);
    if (slash_it != m_entry_index.end()) {
      return &m_entries[slash_it->second];
    }
  } else if (!virtual_path.empty() && virtual_path.back() == '/' &&
             virtual_path.size() > 1) {
    eastl::string without_slash = virtual_path.substr(0, virtual_path.size() - 1);
    const auto bare_it = m_entry_index.find(without_slash);
    if (bare_it != m_entry_index.end()) {
      return &m_entries[bare_it->second];
    }
  }
  return nullptr;
}

void ContentBrowserSystem::startFileWatch() {
  if (!m_is_initialized) {
    return;
  }
  m_file_watch.start();
}

void ContentBrowserSystem::stopFileWatch() { m_file_watch.stop(); }

void ContentBrowserSystem::setReimportTarget(AssetImportService* asset_import) {
  m_file_watch.setReimportTarget(asset_import);
}

void ContentBrowserSystem::setDetectionAction(DetectionAction action) {
  m_file_watch.setDetectionAction(action);
  EditorDetectionSettings::save(action);
}

DetectionAction ContentBrowserSystem::detectionAction() const {
  return m_file_watch.detectionAction();
}

bool ContentBrowserSystem::hasPendingDetectionPrompt() const {
  return m_file_watch.hasPendingDetectionPrompt();
}

eastl::vector<eastl::string> ContentBrowserSystem::pendingDetectionGuids()
    const {
  return m_file_watch.pendingDetectionGuids();
}

bool ContentBrowserSystem::confirmPendingDetectionReimport() {
  return m_file_watch.confirmPendingDetectionReimport();
}

void ContentBrowserSystem::dismissPendingDetectionPrompt() {
  m_file_watch.dismissPendingDetectionPrompt();
}

bool ContentBrowserSystem::tickFileWatch() {
  m_file_watch.consumeInvalidateRequest();
  m_file_watch.consumeDetectionRequest();
  return m_file_watch.consumeRefreshRequest();
}

void ContentBrowserSystem::applyThumbnailCompletion(
    const ThumbnailQueueCompleted& completed) {
  const auto entry_it = m_entry_index.find(completed.virtual_path);
  if (entry_it != m_entry_index.end()) {
    ContentEntry& entry = m_entries[entry_it->second];
    entry.thumbnail_status = completed.result.status;
    entry.thumbnail_cache_path = completed.result.cache_path;
  }

  for (ContentBrowserGridItem& item : m_grid_items) {
    if (item.virtual_path == completed.virtual_path) {
      item.thumbnail_status = completed.result.status;
      item.thumbnail_cache_path = completed.result.cache_path;
    }
  }
}

bool ContentBrowserSystem::tickThumbnailQueue(uint32_t max_items) {
  if (!m_is_initialized || m_thumbnail_generator == nullptr) {
    return false;
  }

  const eastl::vector<ThumbnailQueueCompleted> completed =
      m_thumbnail_generator->tickThumbnailQueue(max_items);
  if (completed.empty()) {
    return false;
  }

  for (const ThumbnailQueueCompleted& item : completed) {
    applyThumbnailCompletion(item);
  }
  return true;
}

void ContentBrowserSystem::enqueueVisibleGridThumbnails() {
  if (!m_is_initialized || m_thumbnail_generator == nullptr) {
    return;
  }

  m_thumbnail_generator->demoteAllQueuedThumbnails(
      ThumbnailQueuePriority::Background);

  for (const ContentBrowserGridItem& item : m_grid_items) {
    if (item.is_directory) {
      continue;
    }
    if (item.thumbnail_status == ThumbnailStatus::CacheHit ||
        item.thumbnail_status == ThumbnailStatus::Skipped) {
      continue;
    }
    const ContentEntry* entry = findEntry(item.virtual_path);
    if (entry == nullptr) {
      continue;
    }
    m_thumbnail_generator->enqueueThumbnail(*entry,
                                            ThumbnailQueuePriority::Visible);
  }
}

ContentBrowserRefreshStats ContentBrowserSystem::refresh() {
  ContentBrowserRefreshStats stats{};
  if (!m_is_initialized || g_runtime_global_context.isQuitRequested()) {
    return stats;
  }

  m_file_watch.suppressNotificationsFor(std::chrono::milliseconds(750));

  m_thumbnail_generator->clearThumbnailQueue();

  m_entries = ContentIndex::scan(*m_file_system);
  stats.entry_count = static_cast<uint32_t>(m_entries.size());
  if (g_runtime_global_context.isQuitRequested()) {
    return stats;
  }
  for (uint32_t i = 0; i < m_entries.size(); ++i) {
    if ((i & 0xFFu) == 0u && !bootWorkHeartbeatContinue()) {
      break;
    }
    ContentEntry& entry = m_entries[i];
    const ThumbnailResult thumb =
        m_thumbnail_generator->probeThumbnailStatus(entry);
    entry.thumbnail_status = thumb.status;
    entry.thumbnail_cache_path = thumb.cache_path;
    switch (entry.thumbnail_status) {
      case ThumbnailStatus::CacheHit:
        ++stats.thumbnails_cached;
        break;
      case ThumbnailStatus::Skipped:
        ++stats.thumbnails_skipped;
        break;
      default:
        break;
    }
  }

  if (g_runtime_global_context.isQuitRequested() ||
      !bootWorkHeartbeatContinue()) {
    return stats;
  }

  indexEntries();
  if (m_selected_folder.empty()) {
    m_selected_folder = rootVirtualPath(m_active_root);
  }
  m_expanded_folders[m_selected_folder] = true;
  rebuildVisibleTree();
  rebuildGrid();
  rebuildPathSegments();
  return stats;
}

void ContentBrowserSystem::rebuildGrid() {
  m_grid_items.clear();
  if (m_selected_folder.empty() && m_search_filter.empty()) {
    return;
  }

  const bool searching = !m_search_filter.empty();

  eastl::string filter_lower;
  if (searching) {
    filter_lower = m_search_filter;
    for (char& c : filter_lower) {
      if (c >= 'A' && c <= 'Z') {
        c = static_cast<char>(c - 'A' + 'a');
      }
    }
  }

  eastl::vector<ContentBrowserGridItem> dir_items;
  eastl::vector<ContentBrowserGridItem> file_items;

  for (const ContentEntry& entry : m_entries) {
    const ContentRoot entry_root = rootFromVirtualPath(entry.virtual_path);
    const bool visible_root =
        entry_root == m_active_root ||
        (m_active_root == ContentRoot::Assets &&
         entry_root == ContentRoot::Scripts);
    if (!visible_root) {
      continue;
    }

    if (searching) {
      // Global search: case-insensitive substring on the file name or the
      // type label, so "mesh" and "scene" match those assets.
      eastl::string name_lower = displayNameFromPath(entry.virtual_path);
      for (char& c : name_lower) {
        if (c >= 'A' && c <= 'Z') {
          c = static_cast<char>(c - 'A' + 'a');
        }
      }
      eastl::string type_lower(
          browserEntryTypeLabel(classifyBrowserEntry(entry.is_directory, entry.virtual_path)));
      for (char& c : type_lower) {
        if (c >= 'A' && c <= 'Z') {
          c = static_cast<char>(c - 'A' + 'a');
        }
      }
      const bool name_match = name_lower.find(filter_lower.c_str()) != eastl::string::npos;
      const bool type_match = type_lower.find(filter_lower.c_str()) != eastl::string::npos;
      if (!name_match && !type_match) {
        continue;
      }
    } else {
      // Show direct children of the selected folder.
      const eastl::string parent =
          normalizeFolderVirtualPath(parentVirtualPath(entry.virtual_path));
      if (parent != m_selected_folder) {
        continue;
      }
    }

    ContentBrowserGridItem item{};
    item.virtual_path = entry.virtual_path;
    item.display_name = displayNameFromPath(entry.virtual_path);
    item.thumbnail_cache_path = entry.thumbnail_cache_path;
    item.thumbnail_status = entry.thumbnail_status;
    item.is_directory = entry.is_directory;
    item.size_bytes = entry.size_bytes;
    item.modified_time = entry.modified_time;
    fillBrowserGridItemMeta(item);

    if (entry.is_directory) {
      dir_items.push_back(item);
    } else {
      file_items.push_back(item);
    }
  }

  m_grid_items.reserve(dir_items.size() + file_items.size());
  m_grid_items.insert(m_grid_items.end(), dir_items.begin(), dir_items.end());
  m_grid_items.insert(m_grid_items.end(), file_items.begin(), file_items.end());
  sortBrowserGridItems(m_grid_items, m_grid_sort_column, m_grid_sort_ascending);
  enqueueVisibleGridThumbnails();
}

void ContentBrowserSystem::rebuildPathSegments() {
  m_path_segments.clear();
  if (m_selected_folder.empty()) {
    return;
  }
  size_t pos = 0;
  while (pos < m_selected_folder.size()) {
    size_t slash = m_selected_folder.find('/', pos);
    if (slash == eastl::string::npos) {
      ContentBrowserPathSegment seg;
      seg.virtual_path = m_selected_folder;
      seg.display_name = m_selected_folder.substr(pos);
      if (!seg.display_name.empty()) {
        m_path_segments.push_back(seg);
      }
      break;
    }
    ContentBrowserPathSegment seg;
    seg.virtual_path = m_selected_folder.substr(0, slash + 1);
    seg.display_name = m_selected_folder.substr(pos, slash - pos);
    if (!seg.display_name.empty()) {
      m_path_segments.push_back(seg);
    }
    pos = slash + 1;
  }
}

eastl::string ContentBrowserSystem::statusText() const {
  char buf[64];
  const size_t count = m_grid_items.size();
  if (!m_search_filter.empty()) {
    std::snprintf(buf, sizeof(buf), "%zu items (filtered)",
                  count);
  } else {
    std::snprintf(buf, sizeof(buf), "%zu items", count);
  }
  return eastl::string(buf);
}

void ContentBrowserSystem::rebuildVisibleTree() {
  m_tree_rows.clear();
  const eastl::string root_path = rootVirtualPath(m_active_root);

  eastl::vector<const ContentEntry*> directories;
  for (const ContentEntry& entry : m_entries) {
    if (!entry.is_directory) {
      continue;
    }
    if (rootFromVirtualPath(entry.virtual_path) != m_active_root) {
      continue;
    }
    directories.push_back(&entry);
  }

  std::sort(directories.begin(), directories.end(),
            [](const ContentEntry* a, const ContentEntry* b) {
              return a->virtual_path < b->virtual_path;
            });

  auto appendFolder = [&](const eastl::string& folder_path, int32_t depth) {
    const eastl::string normalized = normalizeFolderVirtualPath(folder_path);
    const ContentEntry* entry = findEntry(normalized);
    if (entry == nullptr && normalized != root_path) {
      return;
    }

    bool has_children = false;
    for (const ContentEntry* other : directories) {
      const eastl::string other_path =
          normalizeFolderVirtualPath(other->virtual_path);
      if (other_path == normalized) {
        continue;
      }
      if (isDescendantPath(normalized, other_path)) {
        const eastl::string parent =
            normalizeFolderVirtualPath(parentVirtualPath(other_path));
        if (parent == normalized) {
          has_children = true;
          break;
        }
      }
    }

    ContentBrowserTreeRow row{};
    row.virtual_path = normalized;
    row.display_name = displayNameFromPath(normalized);
    row.depth = depth;
    row.is_directory = true;
    row.has_children = has_children;
    row.is_expanded = isFolderExpanded(normalized);
    m_tree_rows.push_back(row);
  };

  auto walk = [&](auto&& self, const eastl::string& folder_path,
                  int32_t depth) -> void {
    const eastl::string normalized = normalizeFolderVirtualPath(folder_path);
    appendFolder(normalized, depth);
    if (!isFolderExpanded(normalized)) {
      return;
    }
    for (const ContentEntry* other : directories) {
      const eastl::string other_path =
          normalizeFolderVirtualPath(other->virtual_path);
      if (other_path == normalized) {
        continue;
      }
      const eastl::string parent =
          normalizeFolderVirtualPath(parentVirtualPath(other_path));
      if (parent == normalized) {
        self(self, other_path, depth + 1);
      }
    }
  };

  walk(walk, root_path, 0);
  if (m_active_root == ContentRoot::Assets && findEntry("scripts/") != nullptr) {
    walk(walk, eastl::string("scripts/"), 0);
  }
}

bool ContentBrowserSystem::canReparentEntry(
    const eastl::string& source_virtual_path,
    const eastl::string& target_folder_virtual_path) const {
  if (!m_is_initialized || source_virtual_path.empty() ||
      target_folder_virtual_path.empty()) {
    return false;
  }
  const ContentEntry* source = findEntry(source_virtual_path);
  const ContentEntry* target = findEntry(target_folder_virtual_path);
  if (source == nullptr || target == nullptr || !target->is_directory) {
    return false;
  }
  if (isAssetsRootPath(source->virtual_path)) {
    return false;
  }
  if (rootFromVirtualPath(source->virtual_path) != ContentRoot::Assets ||
      rootFromVirtualPath(target->virtual_path) != ContentRoot::Assets) {
    return false;
  }
  if (source->root != target->root) {
    return false;
  }

  eastl::string source_key = source->is_directory
                                 ? normalizeFolderVirtualPath(source->virtual_path)
                                 : source->virtual_path;
  const eastl::string target_key =
      normalizeFolderVirtualPath(target_folder_virtual_path);
  if (isDescendantPath(source_key, target_key) || source_key == target_key) {
    return false;
  }

  const eastl::string file_name = displayNameFromPath(source_key);
  eastl::string dest_virtual = joinVirtualPath(target_key, file_name);
  if (source->is_directory) {
    dest_virtual = normalizeFolderVirtualPath(dest_virtual);
  }
  if (dest_virtual == source_key) {
    return true;
  }
  if (findEntry(dest_virtual) != nullptr) {
    return false;
  }
  if (m_file_system != nullptr &&
      m_file_system->exists(resolveVirtualAbsolute(dest_virtual))) {
    return false;
  }
  return true;
}

bool ContentBrowserSystem::reparentEntry(
    const eastl::string& source_virtual_path,
    const eastl::string& target_folder_virtual_path) {
  if (!m_is_initialized || source_virtual_path.empty() ||
      target_folder_virtual_path.empty()) {
    return false;
  }
  if (m_entries.empty()) {
    refresh();
  }

  const ContentEntry* source = findEntry(source_virtual_path);
  const ContentEntry* target = findEntry(target_folder_virtual_path);
  if (source == nullptr || target == nullptr || !target->is_directory) {
    LOG_WARN("[ContentBrowser] reparent rejected: invalid source/target");
    return false;
  }
  if (isAssetsRootPath(source->virtual_path)) {
    LOG_WARN("[ContentBrowser] reparent rejected: Assets root");
    return false;
  }
  if (rootFromVirtualPath(source->virtual_path) != ContentRoot::Assets ||
      rootFromVirtualPath(target->virtual_path) != ContentRoot::Assets) {
    LOG_WARN("[ContentBrowser] reparent rejected: Assets tree only");
    return false;
  }

  if (source->root != target->root) {
    LOG_WARN("[ContentBrowser] reparent rejected: cross-root move");
    return false;
  }

  eastl::string source_key = source->is_directory
                                 ? normalizeFolderVirtualPath(source->virtual_path)
                                 : source->virtual_path;
  const eastl::string target_key =
      normalizeFolderVirtualPath(target_folder_virtual_path);
  if (isDescendantPath(source_key, target_key) || source_key == target_key) {
    LOG_WARN("[ContentBrowser] reparent rejected: target inside source");
    return false;
  }

  const eastl::string file_name = displayNameFromPath(source_key);
  eastl::string dest_virtual = joinVirtualPath(target_key, file_name);
  if (source->is_directory) {
    dest_virtual = normalizeFolderVirtualPath(dest_virtual);
  }
  if (dest_virtual == source_key) {
    return true;
  }
  if (findEntry(dest_virtual) != nullptr ||
      m_file_system->exists(resolveVirtualAbsolute(dest_virtual))) {
    LOG_WARN("[ContentBrowser] reparent rejected: collision");
    return false;
  }

  const fs::path src_abs = resolveVirtualAbsolute(source_key);
  const fs::path dst_abs = resolveVirtualAbsolute(dest_virtual);
  if (!m_file_system->movePath(src_abs, dst_abs)) {
    LOG_ERROR("[ContentBrowser] reparent move failed {} -> {}",
              source_key.c_str(), dest_virtual.c_str());
    return false;
  }

  remapRegistryPrefix(source_key, dest_virtual);
  retargetSelectedFolder(source_key, dest_virtual);
  retargetOpenSceneIfMoved(source_key, dest_virtual);
  LOG_INFO("[ContentBrowser] moved {} -> {}", source_key.c_str(),
           dest_virtual.c_str());
  refresh();
  return true;
}

uint32_t ContentBrowserSystem::importExternalFiles(
    const eastl::vector<eastl::string>& absolute_paths,
    const eastl::string& target_folder_virtual_path) {
  if (!m_is_initialized || target_folder_virtual_path.empty()) {
    return 0;
  }

  const ContentEntry* target = findEntry(target_folder_virtual_path);
  if (target == nullptr || !target->is_directory) {
    LOG_WARN("[ContentBrowser] import rejected: invalid target folder {}",
             target_folder_virtual_path.c_str());
    return 0;
  }

  uint32_t imported = 0;
  for (const eastl::string& absolute_path : absolute_paths) {
    const fs::path src(absolute_path.c_str());
    std::error_code ec;
    if (!fs::is_regular_file(src, ec)) {
      continue;
    }

    const eastl::string file_name(src.filename().generic_string().c_str());
    const eastl::string unique_name =
        makeUniqueDestinationName(target_folder_virtual_path, file_name);
    const eastl::string dest_virtual =
        joinVirtualPath(target_folder_virtual_path, unique_name);
    const fs::path dst = resolveVirtualAbsolute(dest_virtual);

    if (m_file_system->copyFile(src, dst, false)) {
      ++imported;
      LOG_INFO("[ContentBrowser] imported {} -> {}", absolute_path.c_str(),
               dest_virtual.c_str());
    }
  }

  if (imported > 0) {
    refresh();
  }
  return imported;
}

eastl::string ContentBrowserSystem::hitTestFolderAt(float logical_x,
                                                      float logical_y,
                                                      int32_t tree_origin_y,
                                                      float row_height) const {
  (void)logical_x;
  if (row_height <= 0.0f) {
    return eastl::string();
  }

  const int32_t relative_y =
      static_cast<int32_t>(logical_y) - tree_origin_y;
  if (relative_y < 0) {
    return eastl::string();
  }

  const int32_t row_index = static_cast<int32_t>(relative_y / row_height);
  if (row_index < 0 ||
      row_index >= static_cast<int32_t>(m_tree_rows.size())) {
    return eastl::string();
  }

  const ContentBrowserTreeRow& row = m_tree_rows[static_cast<size_t>(row_index)];
  if (!row.is_directory) {
    return eastl::string();
  }
  return row.virtual_path;
}

}  // namespace Blunder
