namespace Blunder;

public enum CameraFollowMode
{
    Follow = 0,
    Action = 1,
    Pan = 2,
}

/// <summary>
/// Play follow rig. Writes the generic camera pose. Not an engine component.
/// </summary>
public static class CameraRig
{
    public static bool Enabled { get; set; } = true;
    public static float HybridBlend { get; set; } = 1f;
    public static float Smoothing { get; set; } = 3f;
    public static float NearArm { get; set; } = 8.625f;
    public static float FarArm { get; set; } = 12.9375f;
    public static float NearPitch { get; set; } = 40f;
    public static float FarPitch { get; set; } = 52f;
    public static float NearFov { get; set; } = 42f;
    public static float FarFov { get; set; } = 38f;
    public static float LookHeight { get; set; } = 0.55f;
    public static float ZoomOutThreshold { get; set; } = 2f;
    public static float MaxTetherLength { get; set; } = 6f;
    public static float MaxLeashLength
    {
        get => MaxTetherLength;
        set => MaxTetherLength = value;
    }
    public static float CloseShare { get; set; } = 0.4f;
    public static float FarShare { get; set; } = 1.2f;
    public static float PanLimit { get; set; } = 0.5f;
    public static bool DofEnabled { get; set; } = true;
    public static float DofTransition { get; set; } = 2f;
    public static float DofAmount { get; set; } = 0.55f;
    public static CameraFollowMode Mode { get; set; } = CameraFollowMode.Follow;
    public static string PrimaryGroup { get; set; } = "Player";
    public static string SecondaryGroup { get; set; } = "Companion";
    public static ulong CameraId { get; private set; }
    public static ulong PrimaryId { get; set; }
    public static ulong SecondaryId { get; set; }
    public static bool TetherOverride { get; set; }
    public static float TetherLength { get; set; }
    public static bool LeashOverride
    {
        get => TetherOverride;
        set => TetherOverride = value;
    }
    public static float LeashLength
    {
        get => TetherLength;
        set => TetherLength = value;
    }
    public static float PanX { get; set; }
    public static float PanY { get; set; }
    public static bool Magnet { get; set; }
    public static Vec3 MagnetCenter { get; set; }
    public static float MagnetRadius { get; set; } = 4f;
    public static Vec3 MagnetInterest { get; set; }
    public static float MagnetPosition { get; set; } = 0.8f;
    public static float MagnetZoom { get; set; } = 0.5f;

    static Vec3 s_lagLook;
    static float s_lagZoom;
    static bool s_lagReady;
    static ulong s_syncedFollowCameraId;

    public static bool SetView(
        ulong cameraId,
        float fov,
        float nearPlane,
        float farPlane,
        bool dofEnabled,
        float dofFocus,
        float dofTransition,
        float dofAmount)
    {
        if (cameraId == 0 || !Native.IsRegistered)
        {
            return false;
        }

        return Native.blunder_camera_set_view(
            cameraId,
            fov,
            nearPlane,
            farPlane,
            dofEnabled ? 1 : 0,
            dofFocus,
            dofTransition,
            dofAmount) == Native.Ok;
    }

    public static void BindCamera(ulong id)
    {
        if (CameraId != id)
        {
            CameraId = id;
            s_syncedFollowCameraId = 0;
        }
    }

    public static void SyncFromCameraFollow(ulong cameraId)
    {
        if (!Native.IsRegistered || cameraId == 0 || s_syncedFollowCameraId == cameraId)
        {
            return;
        }

        s_syncedFollowCameraId = cameraId;
        Span<float> f = stackalloc float[16];
        Span<int> flags = stackalloc int[2];
        if (Native.blunder_camera_get_follow(
                cameraId, f, flags, out string mode, out string primaryGroup, out string secondaryGroup) != Native.Ok)
        {
            return;
        }

        Enabled = flags[0] != 0;
        HybridBlend = f[0];
        Smoothing = f[1];
        NearArm = f[2];
        FarArm = f[3];
        NearPitch = f[4];
        FarPitch = f[5];
        NearFov = f[6];
        FarFov = f[7];
        LookHeight = f[8];
        ZoomOutThreshold = f[9];
        MaxTetherLength = f[10];
        CloseShare = f[11];
        FarShare = f[12];
        PanLimit = f[13];
        DofEnabled = flags[1] != 0;
        DofTransition = f[14];
        DofAmount = f[15];
        GameSettings.Dof = DofEnabled;
        if (!string.IsNullOrEmpty(primaryGroup))
        {
            PrimaryGroup = primaryGroup;
        }

        if (!string.IsNullOrEmpty(secondaryGroup))
        {
            SecondaryGroup = secondaryGroup;
        }

        Mode = mode switch
        {
            "action" => CameraFollowMode.Action,
            "pan" => CameraFollowMode.Pan,
            _ => CameraFollowMode.Follow,
        };
    }

    /// <summary>
    /// Copies transform and lens/DoF settings from a scene shot camera onto the
    /// active camera (e.g. menu or ending shot).
    /// </summary>
    public static bool ApplyShotFrom(ObjectHandle camera, ObjectHandle shot)
    {
        if (camera == null || shot == null)
        {
            return false;
        }

        camera.Position = shot.WorldPosition;
        camera.Rotation = shot.Rotation;
        if (Native.IsRegistered &&
            Native.blunder_camera_get_view(
                shot.Id,
                out float fov,
                out float nearClip,
                out float farClip,
                out int dofEnabled,
                out float dofNear,
                out float dofTransition,
                out float dofAmount) == Native.Ok)
        {
            Native.blunder_camera_set_view(
                camera.Id, fov, nearClip, farClip, dofEnabled, dofNear, dofTransition, dofAmount);
        }

        return true;
    }

    public static bool IsDebugOverrideActive
    {
        get
        {
            if (!Native.IsRegistered)
            {
                return false;
            }

            return Native.blunder_camera_get_debug_override(out int active, out _, out _) ==
                       Native.Ok &&
                   active != 0;
        }
    }

    public static bool TryGetDebugOverrideInfo(out string name, out float fovDegrees)
    {
        name = "";
        fovDegrees = 0f;
        if (!Native.IsRegistered)
        {
            return false;
        }

        return Native.blunder_camera_get_debug_override(out int active, out name, out fovDegrees) ==
                   Native.Ok &&
               active != 0;
    }

    public static void CycleDebugCamera()
    {
        if (!Native.IsRegistered)
        {
            return;
        }

        if (Native.blunder_camera_cycle_debug_override(out string name, out _) == Native.Ok)
        {
            ObjectHandle? camera = ResolveCamera();
            if (camera != null && string.Equals(camera.Name, name, StringComparison.Ordinal))
            {
                // Ensure the follow rig immediately evaluates a live pose on Main Camera.
                ForceEvaluateFollowPose(camera);
            }
        }
    }

    public static void SeedFromCurrentCameraPose(ObjectHandle? camera)
    {
        if (camera == null)
        {
            s_lagReady = false;
            return;
        }

        ObjectHandle? primary = Resolve(PrimaryId, PrimaryGroup);
        if (primary == null)
        {
            s_lagReady = false;
            return;
        }

        s_lagLook = primary.WorldPosition;
        s_lagZoom = 0.25f;
        s_lagReady = true;
    }

    static void ForceEvaluateFollowPose(ObjectHandle camera)
    {
        ObjectHandle? primary = Resolve(PrimaryId, PrimaryGroup);
        if (primary == null)
        {
            return;
        }

        ObjectHandle? secondary = string.IsNullOrEmpty(SecondaryGroup) && SecondaryId == 0
            ? null
            : Resolve(SecondaryId, SecondaryGroup);
        Vec3 primaryPos = primary.WorldPosition;
        Vec3 secondaryPos = secondary?.WorldPosition ?? default;
        float separation = secondary == null ? 0f : SimMath.Len3(SimMath.Sub(primaryPos, secondaryPos));
        float zoom = SimMath.Remap(separation, ZoomOutThreshold, MaxTetherLength, 0f, 1f);
        Vec3 look = secondary == null
            ? primaryPos
            : SimMath.Lerp(secondaryPos, primaryPos, CloseShare + ((FarShare - CloseShare) * zoom));
        EvaluatePose(look, zoom, Mode, PanX, PanY, out Vec3 eye, out Vec3 aim, out float fov, out float dofNear);
        camera.Position = eye;
        camera.Rotation = SimMath.LookNegZ(eye, aim);
        Native.blunder_camera_set_view(
            camera.Id, fov, 0.1f, 100f, DofEnabled ? 1 : 0, dofNear, DofTransition, DofAmount);
    }

    public static void Tick(float deltaTime, bool paused)
    {
        if (!Native.IsRegistered || paused)
        {
            return;
        }

        ObjectHandle? camera = ResolveCamera();
        if (camera != null)
        {
            SyncFromCameraFollow(camera.Id);
        }

        if (!Enabled)
        {
            return;
        }

        DofEnabled = GameSettings.Dof;

        bool followOverride =
            camera != null &&
            TryGetDebugOverrideInfo(out string overrideName, out _) &&
            string.Equals(camera.Name, overrideName, StringComparison.Ordinal);

        if (ShellScreen() == 0 && !followOverride)
        {
            return;
        }

        ObjectHandle? primary = Resolve(PrimaryId, PrimaryGroup);
        if (camera == null || primary == null)
        {
            return;
        }

        ObjectHandle? secondary = string.IsNullOrEmpty(SecondaryGroup) && SecondaryId == 0
            ? null
            : Resolve(SecondaryId, SecondaryGroup);
        Vec3 primaryPos = primary.WorldPosition;
        Vec3 secondaryPos = secondary?.WorldPosition ?? default;
        float separation = TetherOverride
            ? TetherLength
            : secondary == null
                ? 0f
                : SimMath.Len3(SimMath.Sub(primaryPos, secondaryPos));
        float zoom = SimMath.Remap(separation, ZoomOutThreshold, MaxTetherLength, 0f, 1f);
        Vec3 look = secondary == null
            ? primaryPos
            : SimMath.Lerp(secondaryPos, primaryPos, CloseShare + ((FarShare - CloseShare) * zoom));
        if (Magnet)
        {
            Vec3 center = new(MagnetCenter.X, MagnetCenter.Y, 0f);
            Vec3 flat = new(primaryPos.X, primaryPos.Y, 0f);
            float factor = MagnetPull(SimMath.Len3(SimMath.Sub(center, flat)), MagnetRadius);
            look = SimMath.Lerp(look, MagnetInterest, factor * MagnetPosition);
            zoom += (factor - zoom) * SimMath.Clamp(MagnetZoom, 0f, 1f);
        }

        bool action = Mode == CameraFollowMode.Action;
        bool panMode = Mode == CameraFollowMode.Pan;
        float hybrid = action ? 0f : SimMath.Clamp(HybridBlend, 0f, 1f);
        if (!s_lagReady || action)
        {
            s_lagLook = look;
            s_lagZoom = zoom;
            s_lagReady = true;
        }
        else
        {
            float alpha = SimMath.Clamp(Smoothing * MathF.Max(deltaTime, 0f), 0f, 1f);
            s_lagLook = SimMath.Lerp(s_lagLook, look, alpha);
            s_lagZoom += (zoom - s_lagZoom) * alpha;
        }

        Vec3 framed = SimMath.Lerp(look, s_lagLook, hybrid);
        float framedZoom = s_lagZoom + ((zoom - s_lagZoom) * (1f - hybrid));
        EvaluatePose(
            framed, framedZoom, Mode, PanX, PanY,
            out Vec3 eye, out Vec3 aim, out float fov, out float dofNear);

        camera.Position = eye;
        camera.Rotation = SimMath.LookNegZ(eye, aim);
        Native.blunder_camera_set_view(
            camera.Id, fov, 0.1f, 100f, DofEnabled ? 1 : 0, dofNear, DofTransition, DofAmount);
    }

    /// <summary>
    /// Computes the follow-rig eye, aim, FOV, and DoF near plane for the active
    /// <see cref="CameraFollowMode"/> so Follow, Action, and Pan each produce a
    /// visibly distinct frame.
    /// </summary>
    public static void EvaluatePose(
        Vec3 framed,
        float framedZoom,
        CameraFollowMode mode,
        float panX,
        float panY,
        out Vec3 eye,
        out Vec3 aim,
        out float fov,
        out float dofNear)
    {
        bool action = mode == CameraFollowMode.Action;
        bool panMode = mode == CameraFollowMode.Pan;
        float arm = NearArm + ((FarArm - NearArm) * framedZoom);
        float pitchDeg = NearPitch + ((FarPitch - NearPitch) * framedZoom);
        fov = NearFov + ((FarFov - NearFov) * framedZoom);
        if (action)
        {
            arm *= 0.72f;
            pitchDeg = MathF.Max(20f, pitchDeg - 7f);
            fov = NearFov + 4f;
        }
        else if (panMode)
        {
            arm *= 1.35f;
            pitchDeg = MathF.Min(75f, pitchDeg + 8f);
            fov = FarFov + 4f;
        }

        float pitch = pitchDeg * (MathF.PI / 180f);
        aim = new Vec3(framed.X, framed.Y, framed.Z + LookHeight);
        float horizontal = arm * MathF.Cos(pitch);
        float height = arm * MathF.Sin(pitch);
        eye = new Vec3(aim.X, aim.Y - horizontal, aim.Z + height);
        if (!action)
        {
            float panReach = panMode ? MathF.Max(PanLimit * 4f, 2f) : PanLimit;
            Quat basis = SimMath.LookNegZ(eye, aim);
            Vec3 pan = PanOffset(basis, panX, panY, panReach);
            eye = SimMath.Add(eye, pan);
            aim = SimMath.Add(aim, pan);
        }

        float camDist = SimMath.Len3(SimMath.Sub(eye, aim));
        dofNear = MathF.Max(5.25f, camDist - 1.1f);
    }

    static float MagnetPull(float distance, float radius)
    {
        if (radius <= 1e-6f)
        {
            return 0f;
        }

        return SimMath.Remap(distance / radius, 1f, 0.75f, 0f, 0.8f);
    }

    static Vec3 PanOffset(Quat basis, float x, float y, float limit)
    {
        Vec3 right = Rotate(basis, new Vec3(1f, 0f, 0f));
        Vec3 up = Rotate(basis, new Vec3(0f, 1f, 0f));
        return SimMath.Scale(SimMath.Add(SimMath.Scale(right, x), SimMath.Scale(up, y)), limit);
    }

    static Vec3 Rotate(Quat q, Vec3 v)
    {
        Vec3 u = new(q.X, q.Y, q.Z);
        float s = q.W;
        return SimMath.Add(
            SimMath.Add(SimMath.Scale(u, 2f * SimMath.Dot3(u, v)), SimMath.Scale(v, (s * s) - SimMath.Dot3(u, u))),
            SimMath.Scale(SimMath.Cross(u, v), 2f * s));
    }

    static int ShellScreen()
    {
        if (Native.blunder_game_shell_get_state(out int screen, out _, out _) != Native.Ok)
        {
            return 1;
        }

        return screen;
    }

    static ObjectHandle? ResolveCamera()
    {
        if (CameraId != 0 && Native.blunder_object_is_valid(CameraId) != 0)
        {
            return ObjectHandle.GetOrCreate(CameraId);
        }

        ObjectHandle? named = ObjectHandle.Find("Main Camera");
        if (named != null)
        {
            CameraId = named.Id;
            return named;
        }

        return null;
    }

    static ObjectHandle? Resolve(ulong id, string group)
    {
        if (id != 0 && Native.blunder_object_is_valid(id) != 0)
        {
            return ObjectHandle.GetOrCreate(id);
        }

        return ObjectHandle.FindFirstInGroup(group);
    }
}
