#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include "EASTL/vector.h"

namespace Blunder {

class Texture2DAsset;

/// Bilinear downscale of RGBA8 source into `out_rgba` (`out_width` x `out_height`).
BLUNDER_CORE_API void resizeRgba8(const uint8_t* src_pixels, uint32_t src_width,
                 uint32_t src_height, uint32_t out_width, uint32_t out_height,
                 eastl::vector<uint8_t>& out_rgba);

BLUNDER_CORE_API void resizeTexture2DAssetToRgba8(const Texture2DAsset& texture,
                                 uint32_t out_width, uint32_t out_height,
                                 eastl::vector<uint8_t>& out_rgba);

}  // namespace Blunder
