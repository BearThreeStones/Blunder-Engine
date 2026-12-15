#pragma once

namespace Blunder {

class SceneInstance;

void ensureDogWalkAudio(SceneInstance* scene, bool player_host);
void tickDogWalkAudio(SceneInstance* scene, float delta_time, bool paused,
                      bool player_host);
void resetDogWalkAudio();
int dogWalkPlacedSourceCount();
int dogWalkMusicLayerCount();
int dogWalkMusicZoneCount();
int dogWalkActiveMusicZone();
int dogWalkFootstepPlayingCount();

}  // namespace Blunder
