#pragma once

#include "runtime/core/base/core_export.h"

#include <glm/mat4x4.hpp>

#include "EASTL/shared_ptr.h"

namespace Blunder {

class JobSystem;
class MeshAsset;
class RenderSystem;
class SceneInstance;

/// Rebuilds the render draw list from mesh renderers on a scene instance.
BLUNDER_CORE_API void syncSceneToRender(RenderSystem* render_system,
                       SceneInstance* scene_instance,
                       JobSystem* job_system = nullptr);

/// Bind-pose MeshRenderer draw (Placement Preview / no Entity).
BLUNDER_CORE_API void submitStandaloneMeshToRender(RenderSystem* render_system,
                                  const eastl::shared_ptr<MeshAsset>& mesh,
                                  const glm::mat4& world_matrix);

}  // namespace Blunder
