#include "runtime/resource/content/content_index.h"

#include <cstring>

#include "runtime/core/boot_work_heartbeat.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/content/content_entry.h"
#include "runtime/resource/thumbnail/thumbnail_generator.h"

namespace Blunder {

namespace {

bool endsWith(const eastl::string& value, const char* suffix) {
  const size_t suffix_length = std::strlen(suffix);
  if (value.size() < suffix_length) {
    return false;
  }
  return value.compare(value.size() - suffix_length, suffix_length, suffix) == 0;
}

bool isSkippedScriptSegment(const eastl::string& relative_path) {
  const char* p = relative_path.c_str();
  const size_t len = relative_path.size();
  size_t start = 0;
  while (start < len) {
    size_t slash = start;
    while (slash < len && p[slash] != '/' && p[slash] != '\\') {
      ++slash;
    }
    const size_t seg_len = slash - start;
    if (seg_len == 3) {
      const char c0 = static_cast<char>(p[start] | 0x20);
      const char c1 = static_cast<char>(p[start + 1] | 0x20);
      const char c2 = static_cast<char>(p[start + 2] | 0x20);
      if ((c0 == 'b' && c1 == 'i' && c2 == 'n') ||
          (c0 == 'o' && c1 == 'b' && c2 == 'j')) {
        return true;
      }
    }
    start = slash + 1;
  }
  return false;
}

bool shouldSkipEntry(ContentRoot root, const DirectoryEntry& entry) {
  if (!entry.is_directory && endsWith(entry.relative_path, ".gitkeep")) {
    return true;
  }
  if (root == ContentRoot::Scripts &&
      isSkippedScriptSegment(entry.relative_path)) {
    return true;
  }
  return false;
}

eastl::string buildVirtualPath(ContentRoot root, const eastl::string& relative) {
  const char* prefix = "assets/";
  if (root == ContentRoot::Resources) {
    prefix = "resources/";
  } else if (root == ContentRoot::Scripts) {
    prefix = "scripts/";
  }
  eastl::string virtual_path(prefix);
  virtual_path.append(relative);
  return virtual_path;
}

}  // namespace

eastl::vector<ContentEntry> ContentIndex::scan(const FileSystem& file_system,
                                               int32_t max_depth) {
  eastl::vector<ContentEntry> entries;

  const auto scan_root = [&](ContentRoot root,
                             const std::filesystem::path& absolute_root) {
    if (!file_system.isDirectory(absolute_root)) {
      return;
    }

    // Synthetic root so the browser tree can always anchor on "assets/".
    ContentEntry root_entry{};
    root_entry.root = root;
    root_entry.is_directory = true;
    root_entry.virtual_path = buildVirtualPath(root, eastl::string());
    entries.push_back(root_entry);

    const eastl::vector<DirectoryEntry> discovered =
        file_system.listDirectoryRecursive(absolute_root, absolute_root,
                                           max_depth);
    for (const DirectoryEntry& dir_entry : discovered) {
      if ((entries.size() & 0xFFu) == 0u && !bootWorkHeartbeatContinue()) {
        return;
      }
      if (shouldSkipEntry(root, dir_entry)) {
        continue;
      }

      ContentEntry content_entry{};
      content_entry.root = root;
      content_entry.is_directory = dir_entry.is_directory;
      content_entry.virtual_path =
          buildVirtualPath(root, dir_entry.relative_path);
      // Directory virtual paths always end with '/' so parent/child matching
      // lines up with selected-folder paths from the UI.
      if (content_entry.is_directory &&
          !endsWith(content_entry.virtual_path, "/")) {
        content_entry.virtual_path.push_back('/');
      }
      if (!dir_entry.is_directory) {
        content_entry.size_bytes =
            file_system.fileSize(dir_entry.absolute_path);
        content_entry.modified_time =
            file_system.lastWriteTime(dir_entry.absolute_path);
      }
      entries.push_back(content_entry);
    }
  };

  scan_root(ContentRoot::Assets, file_system.getAssetRoot());
  if (!file_system.getScriptsRoot().empty()) {
    scan_root(ContentRoot::Scripts, file_system.getScriptsRoot());
  }
  return entries;
}

eastl::vector<ContentEntry> buildContentIndexWithThumbnails(
    FileSystem& file_system, AssetManager& asset_manager,
    ThumbnailGenerator& thumbnail_generator, int32_t max_depth) {
  (void)asset_manager;
  eastl::vector<ContentEntry> entries = ContentIndex::scan(file_system, max_depth);
  for (ContentEntry& entry : entries) {
    const ThumbnailResult thumb = thumbnail_generator.probeThumbnailStatus(entry);
    entry.thumbnail_status = thumb.status;
    entry.thumbnail_cache_path = thumb.cache_path;
  }
  return entries;
}

}  // namespace Blunder
