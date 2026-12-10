namespace Blunder;

public enum CameraFollowMode
{
    Follow = 0,
    Action = 1,
    Pan = 2,
}

/// <summary>
/// Managed façade for the engine CameraFollow Unique (C-ABI v17). Hybrid
/// follow, leash-length zoom, magnet framing, Action/Pan, and DOF live in
/// native code. Drive targets and leash length from gameplay; do not replace
/// <see cref="Input.GetMove"/>.
/// </summary>
public sealed class CameraFollow
{
    readonly ObjectHandle _owner;

    internal CameraFollow(ObjectHandle owner) => _owner = owner;

    public void SetEnabled(bool enabled) =>
        Native.blunder_camera_follow_set_enabled(_owner.Id, enabled ? 1 : 0);

    public void SetTargets(ObjectHandle? primary, ObjectHandle? secondary) =>
        Native.blunder_camera_follow_set_targets(
            _owner.Id, primary?.Id ?? 0, secondary?.Id ?? 0);

    /// <summary>Camera distance from a leash-length value. Not a leash game mode.</summary>
    public void SetLeashLength(float length) =>
        Native.blunder_camera_follow_set_leash_length(_owner.Id, length);

    /// <summary>0 = hard follow, 1 = lagged/spring follow.</summary>
    public void SetHybridBlend(float blend) =>
        Native.blunder_camera_follow_set_hybrid_blend(_owner.Id, blend);

    public void SetMode(CameraFollowMode mode) =>
        Native.blunder_camera_follow_set_mode(_owner.Id, (int)mode);

    public void SetPan(float x, float y) =>
        Native.blunder_camera_follow_set_pan(_owner.Id, x, y);

    public void SetMagnet(
        bool enabled, Vec3 center, float radius, Vec3 interest,
        float positionOverride = 0.8f, float zoomOverride = 0.5f) =>
        Native.blunder_camera_follow_set_magnet(
            _owner.Id, enabled ? 1 : 0, center.X, center.Y, center.Z, radius,
            interest.X, interest.Y, interest.Z, positionOverride, zoomOverride);

    public void ClearMagnet() => SetMagnet(false, default, 1f, default);

    /// <summary>
    /// Close share, far share, the distance where zoom starts, and the
    /// distance where the far share is reached. The game chooses the numbers.
    /// </summary>
    public void SetFraming(float closeShare, float farShare, float zoomOut, float maxLeash) =>
        Native.blunder_camera_follow_set_framing(
            _owner.Id, closeShare, farShare, zoomOut, maxLeash);

    public void SetDofEnabled(bool enabled) =>
        Native.blunder_camera_follow_set_dof_enabled(_owner.Id, enabled ? 1 : 0);
}
