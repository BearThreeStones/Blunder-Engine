#pragma once

#include "EASTL/string.h"

namespace Blunder {

class SceneInstance;

/// Managed half (`fsm` / `loco` / `msg` / `game` / `save`). `PT ` logs land here
/// and do not enter the console ring.
void setPlaytestNote(const char* text);
const char* playtestNote();

/// Managed dog-walk readings (`Ice d5.4 ... | pan dof1 mag0`). `PN ` logs land
/// here and do not enter the console ring.
void setPlaytestReadings(const char* text);
const char* playtestReadings();

/// Returns the latest managed playtest readings, or empty when none are set.
eastl::string collectPlaytestStatus(SceneInstance& scene, float dt);

/// Player window focused. F8 toggles the in-game debug lines.
/// The first player frame turns those lines on.
void pollPlaytestHotkeys(SceneInstance& scene, bool focused);

}  // namespace Blunder
