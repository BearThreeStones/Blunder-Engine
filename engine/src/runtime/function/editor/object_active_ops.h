#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/vector.h"

#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class SceneInstance;

/// Align rule: all currently Active → off; otherwise on.
BLUNDER_CORE_API bool alignedObjectActiveAfter(const SceneInstance& scene,
                              const eastl::vector<EntityId>& ids);

/// Apply aligned Object Active to `ids` and seal one Document History Command.
/// No-op when `ids` is empty. Applies immediately then push.
BLUNDER_CORE_API void commitObjectActiveSelection(SceneInstance* scene,
                                 const eastl::vector<EntityId>& ids);

/// Hierarchy checkbox: selected row uses align on the whole selection;
/// unselected row becomes the single selection and toggles that Object.
BLUNDER_CORE_API void commitHierarchyActiveCheckbox(SceneInstance* scene, EntityId clicked_id);

/// Inspector checkbox uses the same align as A on the current selection.
BLUNDER_CORE_API void commitInspectorActiveCheckbox(SceneInstance* scene);

/// Hierarchy A: align current selection. No-op if empty.
BLUNDER_CORE_API void commitHierarchyActiveToggle(SceneInstance* scene);

/// Rebuild Hierarchy row Object Active flags and mark Inspector/viewport dirty.
BLUNDER_CORE_API void refreshObjectActiveEditorUi(SceneInstance* scene);

}  // namespace Blunder
