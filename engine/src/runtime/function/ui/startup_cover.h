#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include "EASTL/string.h"

#include "runtime/function/global/engine_host_mode.h"

namespace Blunder {

class WindowSystem;

enum class StartupCoverPhase : uint8_t {
  cookingAssets = 0,
  preparingEditor,
  startingEditor,
};

BLUNDER_CORE_API bool startupCoverShouldMount(EngineHostMode mode, bool headless);
BLUNDER_CORE_API const char* startupCoverStageName(StartupCoverPhase phase);

BLUNDER_CORE_API void startupCoverBegin(WindowSystem* window, const eastl::string& wordmark);
BLUNDER_CORE_API void startupCoverSetPhase(StartupCoverPhase phase);
/// Pump close/resize/expose and repaint. False if the user closed the window.
BLUNDER_CORE_API bool startupCoverPump();
BLUNDER_CORE_API void startupCoverDismiss();
BLUNDER_CORE_API bool startupCoverIsActive();

}  // namespace Blunder
