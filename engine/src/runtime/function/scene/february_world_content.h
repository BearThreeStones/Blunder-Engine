#pragma once

namespace Blunder {

class SceneInstance;

/// Runtime-bootstrap DogWalk February world content: 40+ bird AnimationTrees,
/// koi Path3D, collectibles, snowman, gate, Label3D expressions, opening and
/// ending camera shots. Not serialized into DogWalk.
void ensureFebruaryWorldContent(SceneInstance& scene);
void tickFebruaryWorldContent(SceneInstance& scene, float delta_time,
                              bool paused);
void applyFebruaryCameraShots(SceneInstance& scene, float delta_time);

/// Script / Persist bridge helpers (item_id: 11=Branch, 12=TennisBall,
/// 13=Shovel, 14=TrafficCone; state: -1=world/none, 1=held, 2=placed).
int getFebruaryCollectibleState(SceneInstance& scene, int item_id);
bool setFebruaryCollectibleState(SceneInstance& scene, int item_id, int state);
bool getFebruaryGateOpened(SceneInstance& scene);
bool setFebruaryGateOpened(SceneInstance& scene, bool opened);
bool showFebruaryLabel3D(SceneInstance& scene, const char* entity_name,
                         const char* text, float duration_s);

}  // namespace Blunder
