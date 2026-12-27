#pragma once

#include "runtime/core/base/core_export.h"

struct BlunderNativeAbi;

namespace Blunder {

using BlunderNativeAbiFillFn = void (*)(BlunderNativeAbi*);

/// Registers the process C-ABI table filler (called when blunder_engine_c loads).
BLUNDER_CORE_API void setProcessNativeAbiFiller(BlunderNativeAbiFillFn fn);

/// Clears the process C-ABI table filler if it still equals `expected`
/// (called when blunder_engine_c unloads).
BLUNDER_CORE_API void clearProcessNativeAbiFiller(
    BlunderNativeAbiFillFn expected);

/// Fills `out` from the registered process filler, or lazily loads the sibling
/// blunder_engine_c shared library from blunder_engine_core's directory.
BLUNDER_CORE_API bool fillProcessNativeAbi(BlunderNativeAbi* out);

}  // namespace Blunder
