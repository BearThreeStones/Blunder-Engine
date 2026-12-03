#pragma once

#include "runtime/function/scene/terrain_speed.h"

namespace Blunder {

class SceneInstance;

/// Downward area ray. Ice wins over snow. None when the ray misses an area.
TerrainKind probeTerrain(SceneInstance& scene, const Vec3& position);

/// If the scene has Chocomel + Pinda and no leash Unique, hang the Godot Player
/// Leash node as a saved-style Unique named "Leash". se-world authors this;
/// this path covers a load that omitted it.
void ensureSceneLeash(SceneInstance& scene);

/// Group nodes whose names contain HLP-leash_point as LeashPivots.
void ensureLeashPivots(SceneInstance& scene);

/// Native Chocomel walk: 5.5 m/s straight, 0.75 on a full turn, pull 3, push 2.
void tickChocomelWalk(SceneInstance& scene, float delta_time, bool apply);

/// Wrap the rope around LeashPivots, measure length, optionally pull/drag.
/// `apply_forces` is Player-host only so Editor fly and layout stay put.
void tickLeashes(SceneInstance& scene, float delta_time, bool apply_forces);

/// Queue the visible Line3D/ribbon. Not authorship gizmos. Always called so
/// Play sees the rope without the InGame debug switch.
void drawLeashRibbons(SceneInstance& scene);

}  // namespace Blunder
