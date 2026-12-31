namespace Blunder;

/// <summary>Generic camera lens and depth-of-field parameters.</summary>
public readonly record struct CameraView(
    float FovDegrees,
    float NearClip,
    float FarClip,
    bool DofEnabled,
    float DofNearDistance,
    float DofTransition,
    float DofAmount);

/// <summary>Generic scene camera follow component configuration.</summary>
public readonly record struct CameraFollowConfig(
    bool Enabled,
    float HybridBlend,
    float Smoothing,
    float NearArm,
    float FarArm,
    float NearPitch,
    float FarPitch,
    float NearFov,
    float FarFov,
    float LookHeight,
    float ZoomOutThreshold,
    float MaxDistance,
    float CloseShare,
    float FarShare,
    float PanLimit,
    bool DofEnabled,
    float DofTransition,
    float DofAmount,
    string Mode,
    string PrimaryGroup,
    string SecondaryGroup);

/// <summary>Scene-wide debug camera override helpers.</summary>
public static class SceneCamera
{
    public static bool IsDebugOverrideActive =>
        Native.IsRegistered &&
        Native.blunder_camera_get_debug_override(out int active, out _, out _) == Native.Ok &&
        active != 0;

    public static bool TryGetDebugOverride(out string cameraName, out float fovDegrees)
    {
        if (!Native.IsRegistered ||
            Native.blunder_camera_get_debug_override(
                out int active, out cameraName, out fovDegrees) != Native.Ok ||
            active == 0)
        {
            cameraName = "";
            fovDegrees = 0f;
            return false;
        }

        return true;
    }

    public static bool TryCycleDebugOverride(out string cameraName, out float fovDegrees)
    {
        if (!Native.IsRegistered ||
            Native.blunder_camera_cycle_debug_override(
                out cameraName, out fovDegrees) != Native.Ok)
        {
            cameraName = "";
            fovDegrees = 0f;
            return false;
        }

        return true;
    }
}
