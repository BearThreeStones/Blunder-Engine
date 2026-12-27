#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/functional.h"

namespace Blunder {

using BootWorkHeartbeat = eastl::function<bool()>;

BLUNDER_CORE_API void setBootWorkHeartbeat(BootWorkHeartbeat heartbeat);

/// True means keep working. An unset heartbeat always continues. After overlay
/// close the callback stays installed and returns false until boot unwinds.
BLUNDER_CORE_API bool bootWorkHeartbeatContinue();

}  // namespace Blunder
