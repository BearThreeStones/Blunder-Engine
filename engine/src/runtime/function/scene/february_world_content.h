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

}  // namespace Blunder
