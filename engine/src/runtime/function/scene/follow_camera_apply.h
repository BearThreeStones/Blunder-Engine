#pragma once

namespace Blunder {

class SceneInstance;

/// Advance every enabled CameraFollow Unique and write the camera entity pose.
/// Call once per Play frame after Behaviour TRS. Does not lock EditorCamera.
void tickFollowCameras(SceneInstance& scene, float delta_time);

}  // namespace Blunder
