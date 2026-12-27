#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

namespace Blunder {

/// Generates a new UUID v4 string (lowercase, hyphenated).
BLUNDER_CORE_API eastl::string generateGuidV4();

BLUNDER_CORE_API bool isValidGuidFormat(const eastl::string& guid);

}  // namespace Blunder
