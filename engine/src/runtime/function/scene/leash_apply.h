#pragma once

namespace Blunder {

class SceneInstance;

/// Wrap the rope around LeashPivots, measure length, optionally pull/drag.
/// `apply_forces` is Player-host only so Editor fly and layout stay put.
void tickLeashes(SceneInstance& scene, float delta_time, bool apply_forces);

/// Queue the visible Line3D/ribbon. Not authorship gizmos. Always called so
/// Play sees the rope without the InGame debug switch.
void drawLeashRibbons(SceneInstance& scene);

}  // namespace Blunder
