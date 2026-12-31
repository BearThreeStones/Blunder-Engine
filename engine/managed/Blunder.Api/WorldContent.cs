namespace Blunder;

/// <summary>
/// Generic managed bridge to native world-content ABI slots (Label3D, subtitles,
/// and C-ABI v24 item/gate state stubs).
/// </summary>
public static class WorldContent
{
    static Action<string, float>? s_subtitleSink;
    static Action<string, string, float>? s_labelSink;

    public static void SetTestSinks(
        Action<string, float>? subtitleSink,
        Action<string, string, float>? labelSink)
    {
        s_subtitleSink = subtitleSink;
        s_labelSink = labelSink;
    }

    public static bool TryGetNativeItemState(int itemId, out int state)
    {
        if (!Native.IsRegistered)
        {
            state = -1;
            return false;
        }

        return Native.blunder_world_content_get_item_state(itemId, out state) == Native.Ok;
    }

    public static bool SetNativeItemState(int itemId, int state)
    {
        if (!Native.IsRegistered)
        {
            return true;
        }

        return Native.blunder_world_content_set_item_state(itemId, state) == Native.Ok;
    }

    public static bool TryGetNativeGateOpened(out bool opened)
    {
        if (!Native.IsRegistered)
        {
            opened = false;
            return false;
        }

        return Native.blunder_world_content_get_gate_opened(out opened) == Native.Ok;
    }

    public static bool SetNativeGateOpened(bool opened)
    {
        if (!Native.IsRegistered)
        {
            return true;
        }

        return Native.blunder_world_content_set_gate_opened(opened) == Native.Ok;
    }

    public static bool ShowLabel(string entityName, string text, float durationSeconds = 2.0f)
    {
        if (string.IsNullOrWhiteSpace(entityName))
        {
            return false;
        }

        s_labelSink?.Invoke(entityName, text ?? string.Empty, durationSeconds);
        if (!Native.IsRegistered)
        {
            return true;
        }

        return Native.blunder_world_content_show_label(entityName, text ?? string.Empty, durationSeconds) ==
               Native.Ok;
    }

    public static bool ShowLabel(
        ulong entityId, string text, float heightOffset = 1.45f, float durationSeconds = 2.0f)
    {
        if (entityId == 0 || !Native.IsRegistered)
        {
            return false;
        }

        return Native.blunder_label3d_show(
            entityId, text ?? string.Empty, heightOffset, durationSeconds) == Native.Ok;
    }

    public static bool ShowSubtitle(string textOrKey, float durationSeconds = 2.5f)
    {
        if (string.IsNullOrEmpty(textOrKey))
        {
            return false;
        }

        string resolved = Localization.Tr(textOrKey);
        s_subtitleSink?.Invoke(resolved, durationSeconds);
        if (!Native.IsRegistered)
        {
            return true;
        }

        return Native.blunder_game_shell_show_subtitle(textOrKey, durationSeconds) == Native.Ok;
    }
}
