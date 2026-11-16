#pragma once

namespace Blunder {

class SceneInstance;

/// Age Label3D, advance PathFollow along Path3D, and draw visible Line3D.
/// No character names and no gameplay rules.
void tickWorldContent(SceneInstance& scene, float delta_time, bool paused);
void drawLine3Ds(SceneInstance& scene);

}  // namespace Blunder
