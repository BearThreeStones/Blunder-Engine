#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

#include "runtime/resource/asset/asset_descriptor.h"

namespace Blunder {

class AnimationPlayer;

/// Resolve AnimationClip Intermediate YAML by GUID via AssetManager + registry.
BLUNDER_CORE_API bool resolveAnimationClipFromAssets(void* /*userdata*/, const eastl::string& guid,
                                    AnimationClipData& out_clip);

/// Installs the asset-backed clip resolver on a player (idempotent).
BLUNDER_CORE_API void wireAnimationPlayerAssetResolver(AnimationPlayer& player);

}  // namespace Blunder
