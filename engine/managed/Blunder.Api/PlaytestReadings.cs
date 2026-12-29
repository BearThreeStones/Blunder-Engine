using System.Globalization;
using System.Runtime.InteropServices;

namespace Blunder;

/// <summary>
/// Samples and formats dog-walk playtest readings for the Player window title
/// (<c>PN </c> log prefix) and polls F6 (camera mode cycle) / F7 (DoF toggle).
/// Focus is checked via <c>GetForegroundWindow</c> / <c>GetWindowThreadProcessId</c>
/// against the current process without changing the native C-ABI; note that the
/// Editor and Player run in the same process, so this check treats any foreground
/// window of this process as focused. F8 stays in native <c>pollPlaytestHotkeys</c>.
/// </summary>
public static class PlaytestReadings
{
    const float MaxMeasuredSpeed = 20f;
    const int VkF6 = 0x75;
    const int VkF7 = 0x76;
    const int SdlScancodeF6 = 63;
    const int SdlScancodeF7 = 64;

    internal struct SpeedSample
    {
        public ulong Id;
        public Vec3 Position;
        public bool Initialized;
    }

    static SpeedSample s_dogSample;
    static SpeedSample s_kidSample;
    static bool s_wasF6;
    static bool s_wasF7;

    public static string TerrainLabel(WalkTerrain terrain) =>
        terrain switch
        {
            WalkTerrain.Ice => "Ice",
            WalkTerrain.Snow => "Snow",
            _ => "Gnd",
        };

    public static string CameraModeLabel(CameraFollowMode mode) =>
        mode switch
        {
            CameraFollowMode.Follow => "follow",
            CameraFollowMode.Action => "action",
            CameraFollowMode.Pan => "pan",
            _ => "-",
        };

    public static CameraFollowMode CycleCameraMode(CameraFollowMode mode) =>
        mode switch
        {
            CameraFollowMode.Follow => CameraFollowMode.Action,
            CameraFollowMode.Action => CameraFollowMode.Pan,
            CameraFollowMode.Pan => CameraFollowMode.Follow,
            _ => CameraFollowMode.Follow,
        };

    public static string Format(
        WalkTerrain terrain,
        float dogSpeed,
        float kidSpeed,
        float leashLength,
        float leashMax,
        float stamina,
        float pullFactor,
        bool dragging,
        int snappedPivots,
        CameraFollowMode cameraMode,
        bool dof,
        bool magnet)
    {
        string rope = dragging ? "drag" : pullFactor >= 1f ? "pull" : "slack";
        return string.Create(
            CultureInfo.InvariantCulture,
            $"{TerrainLabel(terrain)} d{dogSpeed:F1} k{kidSpeed:F1} L{leashLength:F1}/{leashMax:F0} s{stamina:F1} {rope} p{snappedPivots} | {CameraModeLabel(cameraMode)} dof{(dof ? 1 : 0)} mag{(magnet ? 1 : 0)}");
    }

    internal static float MeasureHorizontalSpeed(
        ref SpeedSample sample, ulong id, Vec3 position, float deltaTime)
    {
        float speed = 0f;
        if (sample.Initialized && sample.Id == id && deltaTime > 1e-4f)
        {
            float dx = position.X - sample.Position.X;
            float dy = position.Y - sample.Position.Y;
            speed = MathF.Sqrt((dx * dx) + (dy * dy)) / deltaTime;
            speed = MathF.Min(speed, MaxMeasuredSpeed);
        }

        sample.Id = id;
        sample.Position = position;
        sample.Initialized = true;
        return speed;
    }

    public static string Sample(float deltaTime)
    {
        WalkTerrain terrain = WalkTerrain.None;
        float dogSpeed = 0f;
        float kidSpeed = 0f;

        ObjectHandle[] dogs = ObjectHandle.FindObjectsInGroup(GameplayHost.PrimaryActorGroup);
        if (dogs.Length > 0)
        {
            ObjectHandle dog = dogs[0];
            Vec3 dogPos = dog.WorldPosition;
            dogSpeed = MeasureHorizontalSpeed(ref s_dogSample, dog.Id, dogPos, deltaTime);
            terrain = WalkMotion.Probe(dogPos);
        }

        ObjectHandle[] kids = ObjectHandle.FindObjectsInGroup(GameplayHost.SecondaryActorGroup);
        if (kids.Length > 0)
        {
            ObjectHandle kid = kids[0];
            Vec3 kidPos = kid.WorldPosition;
            kidSpeed = MeasureHorizontalSpeed(ref s_kidSample, kid.Id, kidPos, deltaTime);
        }

        string camInfo = CameraRig.TryGetDebugOverrideInfo(out string camName, out float camFov)
            ? $" cam:{camName}({camFov:F0})"
            : "";
        return Format(
            terrain,
            dogSpeed,
            kidSpeed,
            LeashSim.PathLength,
            LeashSim.ActiveMaxLength,
            LeashSim.Stamina,
            LeashSim.PullFactor,
            LeashSim.Dragging,
            LeashSim.SnappedPivots,
            CameraRig.Mode,
            GameSettings.Dof,
            CameraRig.Magnet) + camInfo;
    }

    public static void PollHotkeys()
    {
        bool focused;
        bool f6;
        bool f7;
        if (Input.TryGetVirtualKeyDown(SdlScancodeF6, out bool vf6))
        {
            focused = true;
            f6 = vf6;
            _ = Input.TryGetVirtualKeyDown(SdlScancodeF7, out f7);
        }
        else
        {
            if (!OperatingSystem.IsWindows())
            {
                return;
            }
            focused = IsCurrentProcessWindowFocused();
            f6 = (GetAsyncKeyState(VkF6) & 0x8000) != 0;
            f7 = (GetAsyncKeyState(VkF7) & 0x8000) != 0;
        }

        if (focused && f6 && !s_wasF6)
        {
            CameraRig.Mode = CycleCameraMode(CameraRig.Mode);
        }

        if (focused && f7 && !s_wasF7)
        {
            CameraRig.CycleDebugCamera();
        }

        s_wasF6 = f6;
        s_wasF7 = f7;
    }

    public static void Reset()
    {
        s_dogSample = default;
        s_kidSample = default;
        s_wasF6 = false;
        s_wasF7 = false;
    }

    static bool IsCurrentProcessWindowFocused()
    {
        nint hwnd = GetForegroundWindow();
        if (hwnd == 0)
        {
            return false;
        }

        _ = GetWindowThreadProcessId(hwnd, out uint pid);
        return pid != 0 && pid == (uint)Environment.ProcessId;
    }

    [DllImport("user32.dll")]
    static extern short GetAsyncKeyState(int vKey);

    [DllImport("user32.dll")]
    static extern nint GetForegroundWindow();

    [DllImport("user32.dll")]
    static extern uint GetWindowThreadProcessId(nint hWnd, out uint lpdwProcessId);
}
