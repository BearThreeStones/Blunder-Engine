#pragma once

#include "EASTL/string.h"

namespace Blunder {

class SceneInstance;

/// Managed half (`fsm` / `loco` / `msg` / `game` / `save`). `PT ` logs land here
/// and do not enter the console ring.
void setPlaytestNote(const char* text);
const char* playtestNote();

/// Native title fragment. Dog-walk numbers are published by C# through the note.
eastl::string collectPlaytestStatus(SceneInstance& scene, float dt);

/// Player window focused. F8 toggles the in-game debug lines.
/// The first player frame turns those lines on.
void pollPlaytestHotkeys(SceneInstance& scene, bool focused);

}  // namespace Blunder
