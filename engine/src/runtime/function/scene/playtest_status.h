#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

namespace Blunder {

class SceneInstance;

/// Managed half (`fsm` / `loco` / `msg` / `game` / `save`). `PT ` logs land here
/// and do not enter the console ring.
BLUNDER_CORE_API void setPlaytestNote(const char* text);
BLUNDER_CORE_API const char* playtestNote();

/// Managed dog-walk readings (`Ice d5.4 ... | pan dof1 mag0`). `PN ` logs land
/// here and do not enter the console ring.
BLUNDER_CORE_API void setPlaytestReadings(const char* text);
BLUNDER_CORE_API const char* playtestReadings();

/// Returns the latest managed playtest readings, or empty when none are set.
BLUNDER_CORE_API eastl::string collectPlaytestStatus(SceneInstance& scene, float dt);

/// Player window focused. F8 toggles the in-game debug lines.
/// The first player frame turns those lines on.
BLUNDER_CORE_API void pollPlaytestHotkeys(SceneInstance& scene, bool focused);

}  // namespace Blunder
