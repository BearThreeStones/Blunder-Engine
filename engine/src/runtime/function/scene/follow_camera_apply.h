#pragma once

namespace Blunder {

class SceneInstance;

/// If the scene has a main camera and no CameraFollow Unique, hang one on it
/// (Chocomel / Pinda, share 0.4 within 2 m up to 1.2 at 6 m) with the persisted
/// GameShell DoF setting applied. Returns true when a new follow Unique was
/// created. Does not write EditorCamera or fly.
bool ensureFollowCamera(SceneInstance& scene);

/// Advance every enabled CameraFollow Unique and write the camera entity pose.
/// Call once per Play frame after Behaviour TRS. Does not lock EditorCamera.
void tickFollowCameras(SceneInstance& scene, float delta_time);

/// Queue leash + magnet DebugDraw for enabled CameraFollow Uniques.
/// Does not write camera pose, DOF, or EditorCamera. Editor always draws;
/// Play draws only when the caller already enabled debug draw.
void debugDrawFollowCameras(SceneInstance& scene);

}  // namespace Blunder
