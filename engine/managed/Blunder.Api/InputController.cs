namespace Blunder;

/// <summary>
/// Godot InputController autoload: move stick, Action, bypass, mouse deadzone,
/// mouse vs controller mode. Move still comes from <see cref="Input.GetMove"/>.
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

    public static InputMode CurrentMode { get; set; } = InputMode.Mouse;
    public static bool BypassControls { get; set; }
    public static float MouseSensitivity { get; set; } = 1f;

    /// <summary>
    /// Relative mouse motion scaled by <see cref="MouseSensitivity"/>.
    /// Keyboard <see cref="GetMove"/> is not scaled.
    /// </summary>
    public static Vec2 GetMouseDelta()
    {
        float sens = MouseSensitivity < 0f ? 0f : MouseSensitivity;
        Vec2 delta = Input.GetMouseDelta();
        return new Vec2(delta.X * sens, delta.Y * sens);
    }
    public static float InnerDeadzone { get; set; } = DefaultInnerDeadzone;
    public static float OuterDeadzone { get; set; } = DefaultOuterDeadzone;
    public static Vec2 MovementVector { get; private set; }

    /// <summary>Godot Action. Maps to the engine jump/Action edge for now.</summary>
    public static bool ActionPressed { get; private set; }

    public static Vec2 GetMove()
    {
        if (BypassControls)
        {
            MovementVector = default;
            return default;
        }

        if (!GameStatus.AllowsGameplayInput)
        {
            MovementVector = default;
            return default;
        }

        Vec2 stick = Input.GetMove();
        float mag = MathF.Sqrt(stick.X * stick.X + stick.Y * stick.Y);
        if (mag <= InnerDeadzone)
        {
            MovementVector = default;
            return default;
        }

        float remap = (mag - InnerDeadzone) / MathF.Max(1e-5f, OuterDeadzone - InnerDeadzone);
        remap = Math.Clamp(remap, 0f, 1f);
        MovementVector = new Vec2(stick.X / mag * remap, stick.Y / mag * remap);
        return MovementVector;
    }

    public static void SampleFrame()
    {
        ActionPressed = !BypassControls && GameStatus.AllowsGameplayInput && Input.WasJumpPressed();
        _ = GetMove();
    }

    public static void ResetMovementInput()
    {
        MovementVector = default;
        ActionPressed = false;
    }

    /// <summary>No engine rumble C-ABI yet. Kept so callers match Godot.</summary>
    public static void TriggerRumble(float duration = 0.1f, bool weak = false)
    {
        _ = duration;
        _ = weak;
    }
}
