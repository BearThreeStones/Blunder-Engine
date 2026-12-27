#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

#include "runtime/resource/asset/asset_descriptor.h"

namespace Blunder {

class AnimationTree;

/// Clear authored graph fields (keeps player/skeleton/modifier bindings).
BLUNDER_CORE_API void clearAnimationTreeTopology(AnimationTree& tree);

/// Apply Asset/embed topology (points, states, base nodes, Blend2, Add2/OneShot slots).
/// Does not set active or travel unless `topology` carries those via overrides.
BLUNDER_CORE_API bool applyAnimationTreeTopologyData(AnimationTree& tree,
                                    const AnimationTreeTopologyData& topology);

BLUNDER_CORE_API void captureAnimationTreeTopologyData(const AnimationTree& tree,
                                      AnimationTreeTopologyData& out_topology);

/// Allowlisted instance overrides on top of Asset base.
BLUNDER_CORE_API void applyAnimationTreeInstanceOverrides(
    AnimationTree& tree, const AnimationTreeInstanceOverrides& overrides);

}  // namespace Blunder
