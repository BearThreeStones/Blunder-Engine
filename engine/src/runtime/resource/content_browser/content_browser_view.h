#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include "EASTL/string.h"
#include "EASTL/vector.h"
#include "runtime/resource/content_browser/content_browser_types.h"

namespace Blunder {

BLUNDER_CORE_API BrowserEntryKind classifyBrowserEntry(bool is_directory,
                                      const eastl::string& virtual_path);

BLUNDER_CORE_API const char* browserEntryTypeLabel(BrowserEntryKind kind);

BLUNDER_CORE_API eastl::string formatBrowserSize(uint64_t size_bytes, bool is_directory);

BLUNDER_CORE_API eastl::string formatBrowserDate(uint64_t modified_time, bool is_directory);

BLUNDER_CORE_API void fillBrowserGridItemMeta(ContentBrowserGridItem& item);

BLUNDER_CORE_API void toggleBrowserGridSort(BrowserGridSortColumn& column, bool& ascending,
                           BrowserGridSortColumn clicked);

BLUNDER_CORE_API void sortBrowserGridItems(eastl::vector<ContentBrowserGridItem>& items,
                          BrowserGridSortColumn column, bool ascending);

}  // namespace Blunder
