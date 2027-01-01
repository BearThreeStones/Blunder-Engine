namespace Blunder;

/// <summary>
/// Managed façade. Follow math lives in <see cref="CameraRig"/>, not a native Unique.
/// </summary>
public sealed class CameraFollow
{
    internal CameraFollow(ObjectHandle owner) => CameraRig.BindCamera(owner.Id);

    public void SetEnabled(bool enabled) => CameraRig.Enabled = enabled;

    public void SetTargets(ObjectHandle? primary, ObjectHandle? secondary)
    {
        CameraRig.PrimaryId = primary?.Id ?? 0;
        CameraRig.SecondaryId = secondary?.Id ?? 0;
    }

    public void SetTetherLength(float length)
    {
        CameraRig.TetherOverride = true;
        CameraRig.TetherLength = length;
    }

    public void SetLeashLength(float length) => SetTetherLength(length);

    public void SetHybridBlend(float blend) => CameraRig.HybridBlend = blend;

    public void SetMode(CameraFollowMode mode) => CameraRig.Mode = mode;

    public void SetPan(float x, float y)
    {
        CameraRig.PanX = x;
        CameraRig.PanY = y;
    }

    public void SetMagnet(
        bool enabled, Vec3 center, float radius, Vec3 interest,
        float positionOverride = 0.8f, float zoomOverride = 0.5f)
    {
        CameraRig.Magnet = enabled;
        CameraRig.MagnetCenter = center;
        CameraRig.MagnetRadius = radius;
        CameraRig.MagnetInterest = interest;
        CameraRig.MagnetPosition = positionOverride;
        CameraRig.MagnetZoom = zoomOverride;
    }

    public void ClearMagnet() => SetMagnet(false, default, 1f, default);

    /// <summary>
    /// Close share, far share, the distance where zoom starts, and the
    /// distance where the far share is reached. The game chooses the numbers.
    /// </summary>
    public void SetFraming(float closeShare, float farShare, float zoomOut, float maxTether)
    {
        CameraRig.CloseShare = closeShare;
        CameraRig.FarShare = farShare;
        CameraRig.ZoomOutThreshold = zoomOut;
        CameraRig.MaxTetherLength = maxTether;
    }

    public void SetDofEnabled(bool enabled) => CameraRig.DofEnabled = enabled;
}
