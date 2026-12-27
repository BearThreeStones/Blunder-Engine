#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

namespace Blunder {

enum class ContentBrowserDropKind { other, mesh, scene, animation_clip };

enum class ContentBrowserDragCursorKind {
  default_arrow,
  pointer,
  move,
  not_allowed
};

BLUNDER_CORE_API ContentBrowserDropKind classifyContentBrowserDrop(
    const eastl::string& virtual_path);

/// Three-state cursor: pointer (viewport mesh/scene), move (folder), not-allowed.
BLUNDER_CORE_API ContentBrowserDragCursorKind resolveContentBrowserDragCursor(
    bool is_dragging, bool over_viewport, bool over_folder,
    ContentBrowserDropKind kind);

}  // namespace Blunder
