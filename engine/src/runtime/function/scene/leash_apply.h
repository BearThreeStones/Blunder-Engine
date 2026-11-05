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

/// Tag Godot-style tree/boulder instance roots as LeashPivots. Flatten dropped
/// the Marker3D children, so wrap would stay at 0 without this.
void ensureLeashPivots(SceneInstance& scene);

/// Native Chocomel walk when CoreCLR is not running. C# owns movement otherwise.
void tickChocomelWalk(SceneInstance& scene, float delta_time, bool apply);

/// Wrap the rope around LeashPivots, measure length, optionally pull/drag.
/// `apply_forces` is Player-host only so Editor fly and layout stay put.
void tickLeashes(SceneInstance& scene, float delta_time, bool apply_forces);

/// Queue the visible Line3D/ribbon. Not authorship gizmos. Always called so
/// Play sees the rope without the InGame debug switch.
void drawLeashRibbons(SceneInstance& scene);

}  // namespace Blunder
