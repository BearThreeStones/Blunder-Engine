namespace Blunder;

/// <summary>
/// Godot InputController autoload. Mouse mode steers from a virtual stick built
/// out of relative mouse deltas (deadzone 0.3–0.75). Controller mode uses the
/// joypad only. WASD and arrows are camera pan, never this stick.
/// </summary>
public static class InputController
{
    public enum InputMode
    {
        Mouse = 0,
        Controller = 1,
    }

    public const float DefaultInnerDeadzone = 0.3f;
    public const float DefaultOuterDeadzone = 0.75f;
    const float ReferenceWidth = 1920f;
    const float ReferenceHeight = 1080f;

    public static InputMode CurrentMode { get; set; } = InputMode.Mouse;
    public static bool BypassControls { get; set; }
    public static float MouseSensitivity { get; set; } = 1f;
    public static Func<bool>? GameplayInputPredicate { get; set; }

    /// <summary>
    /// Relative mouse motion scaled by <see cref="MouseSensitivity"/>.
    /// This is the raw pixel delta, not the virtual stick.
    /// </summary>
    public static Vec2 GetMouseDelta()
    {
        float sens = MouseSensitivity < 0f ? 0f : MouseSensitivity;
        Vec2 delta = Input.GetMouseDelta();
        return new Vec2(delta.X * sens, delta.Y * sens);
    }

    public static float InnerDeadzone { get; set; } = DefaultInnerDeadzone;
    public static float OuterDeadzone { get; set; } = DefaultOuterDeadzone;
    public static float PanSmoothing { get; set; } = 5f;
    public static Vec2 MovementVector { get; private set; }

    /// <summary>Pre-deadzone mouse stick, limited to the outer deadzone. Places the move cursor.</summary>
    public static Vec2 MouseVector { get; private set; }

    /// <summary>Godot Action. Left mouse edge.</summary>
    public static bool ActionPressed { get; private set; }

    static Vec2 s_pan;
    static Vec2 s_prevPan;

    public static Vec2 GetMove()
    {
        return MovementVector;
    }

    public static void SyncSettingsFromNative()
    {
        if (!Native.IsRegistered)
        {
            return;
        }

        if (Native.blunder_gameplay_input_get_settings(
                out float innerDz, out float outerDz, out float sens,
                out float panSmooth, out _) != Native.Ok)
        {
            return;
        }

        if (innerDz >= 0f && outerDz > innerDz)
        {
            InnerDeadzone = innerDz;
            OuterDeadzone = outerDz;
        }

        if (sens >= 0f)
        {
            MouseSensitivity = sens;
        }

        if (panSmooth > 0f)
        {
            PanSmoothing = panSmooth;
        }
    }

    public static void SampleFrame()
    {
        bool gameplay = GameplayInputPredicate == null || GameplayInputPredicate();
        bool allow = !BypassControls && gameplay;
        bool actionEdge = Input.WasJumpPressed();
        ActionPressed = allow && actionEdge;

        if (!gameplay)
        {
            MouseVector = default;
            MovementVector = default;
            Input.SetLocomotion(default, default, false);
            return;
        }

        Vec2 delta = Input.GetMouseDelta();
        Vec2 keys = Input.GetPan();
        Vec2 pad = Input.GetPad(out bool padActive);
        bool mouseEvent = delta.X != 0f || delta.Y != 0f || actionEdge;
        // Godot switches device on the key/mouse event, not for every frame a
        // pan key stays down. A held pan key must not steal the joypad.
        bool keyEdge = keys.X != s_prevPan.X || keys.Y != s_prevPan.Y;
        s_prevPan = keys;
        if (mouseEvent || keyEdge)
        {
            CurrentMode = InputMode.Mouse;
        }
        else if (padActive)
        {
            CurrentMode = InputMode.Controller;
        }

        if (allow && CurrentMode == InputMode.Mouse)
        {
            float sens = MouseSensitivity < 0f ? 0f : MouseSensitivity;
            float scale = sens * 2f;
            Vec2 next = new(
                MouseVector.X + delta.X / ReferenceWidth * scale,
                MouseVector.Y + delta.Y / ReferenceHeight * scale);
            MouseVector = LimitLength(next, OuterDeadzone);
        }

        if (!allow)
        {
            MovementVector = default;
            Input.SetLocomotion(default, MouseVector, false);
            return;
        }

        if (CurrentMode == InputMode.Controller)
        {
            // SDL stick +Y is down. Godot Move Down is +Z, toward the camera.
            // This camera sits on -Y looking +Y, so toward the camera is -Y.
            MovementVector = RemapDeadzone(new Vec2(pad.X, -pad.Y));
            Input.SetLocomotion(MovementVector, default, false);
            return;
        }

        // MouseVector stays Godot screen space (+Y down) for the cursor.
        // Locomotion flips Y so mouse-up walks away from this camera, matching Godot -Z.
        MovementVector = RemapDeadzone(new Vec2(MouseVector.X, -MouseVector.Y));
        Input.SetLocomotion(MovementVector, MouseVector, true);
    }

    /// <summary>
    /// Godot camera.gd pans with WASD/arrows. W/Up is +Y (camera up) and D/Right
    /// is +X (camera right), matching <see cref="CameraRig"/> PanOffset basis.
    /// </summary>
    public static void TickPan(float deltaTime)
    {
        Vec2 keys = Input.GetPan();
        float weight = Math.Clamp(deltaTime * MathF.Max(PanSmoothing, 0.1f), 0f, 1f);
        s_pan = new Vec2(
            s_pan.X + (keys.X - s_pan.X) * weight,
            s_pan.Y + (keys.Y - s_pan.Y) * weight);
        CameraRig.PanX = s_pan.X;
        CameraRig.PanY = s_pan.Y;
    }

    public static void ResetMovementInput()
    {
        MouseVector = default;
        MovementVector = default;
        ActionPressed = false;
        s_pan = default;
        s_prevPan = default;
        CameraRig.PanX = 0f;
        CameraRig.PanY = 0f;
    }

    /// <summary>No engine rumble C-ABI yet. Kept so callers match Godot.</summary>
    public static void TriggerRumble(float duration = 0.1f, bool weak = false)
    {
        _ = duration;
        _ = weak;
    }

    static Vec2 LimitLength(Vec2 v, float maxLength)
    {
        float mag = MathF.Sqrt(v.X * v.X + v.Y * v.Y);
        if (mag <= maxLength || mag <= 1e-6f)
        {
            return v;
        }

        float scale = maxLength / mag;
        return new Vec2(v.X * scale, v.Y * scale);
    }

    static Vec2 RemapDeadzone(Vec2 v)
    {
        float mag = MathF.Sqrt(v.X * v.X + v.Y * v.Y);
        if (mag <= InnerDeadzone || mag <= 1e-6f)
        {
            return default;
        }

        float remap = (mag - InnerDeadzone) / MathF.Max(1e-5f, OuterDeadzone - InnerDeadzone);
        remap = Math.Clamp(remap, 0f, 1f);
        return new Vec2(v.X / mag * remap, v.Y / mag * remap);
    }
}
