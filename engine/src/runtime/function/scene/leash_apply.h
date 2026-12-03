#pragma once

namespace Blunder {

class SceneInstance;

/// If the scene has Chocomel + Pinda and no leash Unique, hang the Godot Player
/// Leash node as a saved-style Unique named "Leash". se-world authors this;
/// this path covers a load that omitted it.
void ensureSceneLeash(SceneInstance& scene);

/// Wrap the rope around LeashPivots, measure length, optionally pull/drag.
/// `apply_forces` is Player-host only so Editor fly and layout stay put.
void tickLeashes(SceneInstance& scene, float delta_time, bool apply_forces);

/// Queue the visible Line3D/ribbon. Not authorship gizmos. Always called so
/// Play sees the rope without the InGame debug switch.
void drawLeashRibbons(SceneInstance& scene);

}  // namespace Blunder
