namespace Blunder;

/// <summary>Generic project input settings read from native gameplay input.</summary>
public readonly record struct InputSettings(
    float InnerDeadzone,
    float OuterDeadzone,
    float MouseSensitivity,
    float PanSmoothing,
    string CursorMode);

/// <summary>
/// Polls Gameplay Actions for the current simulation frame.
/// Authoritative only in Player Play Mode; otherwise idle.
/// <see cref="GetMove"/> is the Godot locomotion stick (virtual mouse or joypad),
/// published by <see cref="InputController"/>. WASD is <see cref="GetPan"/>.
/// </summary>
public static unsafe class Input
{
    public static Vec2 GetMove()
    {
        float x = 0f, y = 0f;
        if (Native.blunder_gameplay_input_get_move(&x, &y) != Native.Ok)
        {
            throw new InvalidOperationException("gameplay_input_get_move failed");
        }
        return new Vec2(x, y);
    }

    public static Vec2 GetPan()
    {
        float x = 0f, y = 0f;
        if (Native.blunder_gameplay_input_get_pan(&x, &y) != Native.Ok)
        {
            throw new InvalidOperationException("gameplay_input_get_pan failed");
        }
        return new Vec2(x, y);
    }

    public static Vec2 GetPad(out bool active)
    {
        float x = 0f, y = 0f;
        int pad = 0;
        if (Native.blunder_gameplay_input_get_pad(&x, &y, &pad) != Native.Ok)
        {
            throw new InvalidOperationException("gameplay_input_get_pad failed");
        }
        active = pad != 0;
        return new Vec2(x, y);
    }

    public static void SetLocomotion(Vec2 move, Vec2 aim, bool active)
    {
        if (Native.blunder_gameplay_input_set_locomotion(
                move.X, move.Y, aim.X, aim.Y, active ? 1 : 0) != Native.Ok)
        {
            throw new InvalidOperationException("gameplay_input_set_locomotion failed");
        }
    }

    public static unsafe Vec2 GetMouseDelta()
    {
        float x = 0f, y = 0f;
        if (Native.blunder_gameplay_input_get_mouse_delta(&x, &y) != Native.Ok)
        {
            throw new InvalidOperationException("gameplay_input_get_mouse_delta failed");
        }

        return new Vec2(x, y);
    }

    /// <summary>Godot Action edge. Native samples left mouse, not the pan keys.</summary>
    public static bool WasJumpPressed()
    {
        int pressed = 0;
        if (Native.blunder_gameplay_input_was_jump_pressed(&pressed) != Native.Ok)
        {
            throw new InvalidOperationException("gameplay_input_was_jump_pressed failed");
        }
        return pressed != 0;
    }

    /// <summary>
    /// Queries virtual replayed key state by SDL scancode. Returns <c>true</c>
    /// when a deterministic replay stream owns keyboard input.
    /// </summary>
    public static bool TryGetVirtualKeyDown(int sdlScancode, out bool down)
    {
        int rawDown = 0;
        int virtualActive = 0;
        if (Native.blunder_gameplay_input_is_key_down(
                sdlScancode, &rawDown, &virtualActive) != Native.Ok)
        {
            down = false;
            return false;
        }
        down = rawDown != 0;
        return virtualActive != 0;
    }

    public static bool TryGetFrameId(out ulong frameId)
    {
        if (!Native.IsRegistered ||
            Native.blunder_gameplay_input_get_frame_id(out frameId) != Native.Ok)
        {
            frameId = 0;
            return false;
        }

        return true;
    }

    public static bool TryGetSettings(out InputSettings settings)
    {
        if (!Native.IsRegistered ||
            Native.blunder_gameplay_input_get_settings(
                out float innerDeadzone,
                out float outerDeadzone,
                out float mouseSensitivity,
                out float panSmoothing,
                out string cursorMode) != Native.Ok)
        {
            settings = default;
            return false;
        }

        settings = new InputSettings(
            innerDeadzone, outerDeadzone, mouseSensitivity, panSmoothing, cursorMode);
        return true;
    }
}
