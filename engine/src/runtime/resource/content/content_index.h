#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/vector.h"

namespace Blunder {

class AssetManager;
class FileSystem;
class ThumbnailGenerator;
struct ContentEntry;

/// Flat index of project content for editor browsers (filesystem scan only).
class BLUNDER_CORE_API ContentIndex final {
 public:
  /// Scan the Assets tree only (Content Browser). Skips `.gitkeep` files.
  static eastl::vector<ContentEntry> scan(const FileSystem& file_system,
                                          int32_t max_depth = -1);
};

BLUNDER_CORE_API eastl::vector<ContentEntry> buildContentIndexWithThumbnails(
    FileSystem& file_system, AssetManager& asset_manager,
    ThumbnailGenerator& thumbnail_generator, int32_t max_depth = -1);

}  // namespace Blunder
