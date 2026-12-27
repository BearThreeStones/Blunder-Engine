#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>

namespace Blunder {

/// First-party SHA-256. out must have 32 bytes.
BLUNDER_CORE_API void sha256(const void* data, size_t size, uint8_t out[32]);

}  // namespace Blunder
