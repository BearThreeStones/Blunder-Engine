#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <functional>

#include "EASTL/vector.h"

namespace Blunder {

/// CPU-readback the Player color target and fit to Capture 16:9 aspect.
/// Not a Scene still and not HWND scrape.
BLUNDER_CORE_API bool capturePlayProcessFrame(eastl::vector<uint8_t>& out_rgba, uint32_t& out_width,
                                              uint32_t& out_height);

/// Pump until MeshLoader CPU Jobs + GpuMesh pending are empty.
BLUNDER_CORE_API void waitUntilMeshUploadsIdle(uint32_t timeout_ms,
                                               const std::function<void()>& pump);

/// Pump until TextureLoader GPU copies finish, then a few extra ticks so the
/// residency-changed skip-draw does not capture bindless slot 0.
BLUNDER_CORE_API void waitUntilTextureUploadsIdle(uint32_t timeout_ms,
                                                  const std::function<void()>& pump);

}  // namespace Blunder
