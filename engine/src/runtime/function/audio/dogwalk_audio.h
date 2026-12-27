#pragma once

#include "runtime/core/base/core_export.h"

namespace Blunder {

class SceneInstance;

BLUNDER_CORE_API
void ensureDogWalkAudio(SceneInstance* scene, bool player_host);
BLUNDER_CORE_API
void tickDogWalkAudio(SceneInstance* scene, float delta_time, bool paused,
                      bool player_host);
BLUNDER_CORE_API
void resetDogWalkAudio();
BLUNDER_CORE_API
int dogWalkPlacedSourceCount();
BLUNDER_CORE_API
int dogWalkMusicLayerCount();
BLUNDER_CORE_API
int dogWalkMusicZoneCount();
BLUNDER_CORE_API
int dogWalkActiveMusicZone();
BLUNDER_CORE_API
int dogWalkFootstepPlayingCount();

}  // namespace Blunder
