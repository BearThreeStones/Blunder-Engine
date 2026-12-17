#pragma once

#include "EASTL/span.h"
#include "EASTL/vector.h"

#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class IEditorViewportCamera;
class SceneInstance;

/// Match editor viewport to the resolved target camera (no document history).
bool alignViewToCamera(IEditorViewportCamera& editor_camera,
                       const SceneInstance& scene,
                       eastl::span<const EntityId> selected_ids);

/// Write target camera pose + vertical FOV from the editor viewport (with history).
bool alignCameraToView(SceneInstance* scene,
                       const IEditorViewportCamera& editor_camera,
                       eastl::span<const EntityId> selected_ids);

}  // namespace Blunder
