#pragma once

#include "runtime/core/base/core_export.h"

#include "runtime/core/object/skeleton_modifier.h"

namespace Blunder {

class Skeleton;

/// Animation Pipeline stages 4–6 after Local Pose is already on `skeleton`:
/// SkeletonModifier chain → Global Pose recompute → Matrix Palette → done.
/// Callers fire PoseApplied after this returns.
BLUNDER_CORE_API void animationPipelineFinalize(Skeleton& skeleton,
                               SkeletonModifierChainFn modifier_chain,
                               void* modifier_userdata);

/// Stages 5–6 only (no modifiers). Used when Local Pose is final.
BLUNDER_CORE_API void animationPipelineRebuildOutputs(Skeleton& skeleton);

}  // namespace Blunder
