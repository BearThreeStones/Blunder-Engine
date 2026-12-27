#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

#include <filesystem>

namespace Blunder {

inline constexpr char k_editor_product_name[] = "Blunder Editor";
inline constexpr char k_editor_title_separator[] = " - ";

BLUNDER_CORE_API eastl::string sceneShortNameFromVirtualPath(const eastl::string& virtual_path);
BLUNDER_CORE_API eastl::string formatHierarchySceneLabel(const eastl::string& virtual_path,
                                        bool dirty);
BLUNDER_CORE_API eastl::string formatApplicationBarWordmark(
    const eastl::string& project_display_name);
BLUNDER_CORE_API eastl::string formatEditorWindowTitle(
    const eastl::string& project_display_name,
    const eastl::string& virtual_path, bool dirty);
BLUNDER_CORE_API eastl::string projectDisplayNameFromRoot(const std::filesystem::path& root);

}  // namespace Blunder
