using System.Runtime.InteropServices;

namespace Blunder;

/// <summary>
/// Inputs for one engine walk step. The game script fills this. The engine does not
/// keep the meters-per-second sheet.
/// </summary>
[StructLayout(LayoutKind.Sequential)]
public struct WalkDriveValues
{
    public float DogCap;
    public float Accel;
    public float TurnAngle;
    public float TurnFull;
    public float WalkMatch;
    public float RunFactor;
    public float MoveGate;
    public float LeashMax;
    public float SagGone;
    public float SpringPower;
    public float KidWalk;
    public float PullStart;
    public float PullFull;
    public float KidPullCap;
    public float SlideCap;
    public float PullBackPast;
    public float YankFall;
    public float CatchUpDistance;
    public float CatchUpRamp;
    public float CameraClose;
    public float CameraFar;
    public float CameraZoomNear;
    public float CameraLeashMax;
    public int Pose;
    public int Ice;
    public float StickX;
    public float StickY;
    public int UseStick;
    public float Stamina;
    public int Fallen;
    public int UseStamina;
}

public static class WalkDrive
{
    public static bool HasSubmission { get; private set; }
    public static WalkDriveValues Current { get; private set; }

    public static bool Submit(in WalkDriveValues values)
    {
        Current = values;
        HasSubmission = true;
        CameraRig.CloseShare = values.CameraClose;
        CameraRig.FarShare = values.CameraFar;
        CameraRig.ZoomOutThreshold = values.CameraZoomNear;
        CameraRig.MaxLeashLength = values.CameraLeashMax;

        if (!Native.IsRegistered)
        {
            return true;
        }

        return Native.blunder_walk_submit(values) == Native.Ok;
    }
}
