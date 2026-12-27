#pragma once

#include "runtime/core/base/core_export.h"

namespace Blunder {

class RenderSystem;
class SlintSystem;

BLUNDER_CORE_API void notifyViewportAfterGizmoTransformEdit(RenderSystem* render_system);
BLUNDER_CORE_API void notifyViewportAfterInspectorTransformEdit(RenderSystem* render_system,
                                               SlintSystem* slint_system);
BLUNDER_CORE_API void notifyViewportAfterInspectorLightEdit(RenderSystem* render_system,
                                           SlintSystem* slint_system);

/// Animation preview / cine pose advanced with a static camera: same skip-gate
/// contract as Inspector transform apply.
BLUNDER_CORE_API void notifyViewportAfterAnimationPreviewFrame(RenderSystem* render_system,
                                              SlintSystem* slint_system);

}  // namespace Blunder
