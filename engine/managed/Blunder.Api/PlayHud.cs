namespace Blunder;

/// <summary>
/// Generic project-authored Slint HUD façade backed by the dynamic HUD C-ABI.
/// When <c>project.blunder</c> leaves <c>ui_theme.hud_slint_path</c> empty,
/// <see cref="IsDynamic"/> returns <c>false</c> and Player uses the built-in HUD.
/// </summary>
public static class PlayHud
{
    public static bool IsDynamic
    {
        get
        {
            if (!Native.IsRegistered)
            {
                return false;
            }

            return Native.blunder_hud_is_dynamic(out int dynamic) == Native.Ok && dynamic != 0;
        }
    }

    public static bool SetBool(string name, bool value) =>
        Native.IsRegistered && Native.blunder_hud_set_bool(name, value ? 1 : 0) == Native.Ok;

    public static bool TryGetBool(string name, out bool value)
    {
        value = false;
        if (!Native.IsRegistered || Native.blunder_hud_get_bool(name, out int raw) != Native.Ok)
        {
            return false;
        }

        value = raw != 0;
        return true;
    }

    public static bool SetInt(string name, int value) =>
        Native.IsRegistered && Native.blunder_hud_set_int(name, value) == Native.Ok;

    public static bool TryGetInt(string name, out int value)
    {
        value = 0;
        return Native.IsRegistered && Native.blunder_hud_get_int(name, out value) == Native.Ok;
    }

    public static bool SetFloat(string name, float value) =>
        Native.IsRegistered && Native.blunder_hud_set_float(name, value) == Native.Ok;

    public static bool TryGetFloat(string name, out float value)
    {
        value = 0f;
        return Native.IsRegistered && Native.blunder_hud_get_float(name, out value) == Native.Ok;
    }

    public static bool SetString(string name, string value) =>
        Native.IsRegistered && Native.blunder_hud_set_string(name, value) == Native.Ok;

    public static bool TryGetString(string name, out string value)
    {
        value = "";
        return Native.IsRegistered && Native.blunder_hud_get_string(name, out value) == Native.Ok;
    }

    public static bool SetImage(string name, string contentRelativePath) =>
        Native.IsRegistered &&
        Native.blunder_hud_set_image(name, contentRelativePath) == Native.Ok;

    public static bool TryPollCallback(out string name, out string arg)
    {
        name = "";
        arg = "";
        if (!Native.IsRegistered)
        {
            return false;
        }

        return Native.blunder_hud_poll_callback(out name, out arg, out int hasEvent) == Native.Ok &&
               hasEvent != 0;
    }
}
