namespace Blunder;

/// <summary>
/// Managed bridge to native world content (collectibles, snowman,
/// fence gate, Label3D expressions) and Slint GameShell subtitles.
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

    public static ItemState GetItemState(InteractableId id)
    {
        ItemState stored = GameStatus.GetItem(id);
        if (stored != ItemState.None || !Native.IsRegistered)
        {
            return stored;
        }

        if (Native.blunder_world_content_get_item_state((int)id, out int raw) == Native.Ok)
        {
            return raw switch
            {
                (int)ItemState.Held => ItemState.Held,
                (int)ItemState.Placed => ItemState.Placed,
                _ => ItemState.None,
            };
        }

        return GameStatus.GetItem(id);
    }

    public static bool SetItemState(InteractableId id, ItemState state)
    {
        GameStatus.SetItemState(id, state);
        if (!Native.IsRegistered)
        {
            return true;
        }

        return Native.blunder_world_content_set_item_state((int)id, (int)state) == Native.Ok;
    }

    public static bool GetGateOpened()
    {
        if (GameStatus.GateOpened || !Native.IsRegistered)
        {
            return GameStatus.GateOpened;
        }

        if (Native.blunder_world_content_get_gate_opened(out bool opened) == Native.Ok)
        {
            return opened;
        }

        return GameStatus.GateOpened;
    }

    public static bool SetGateOpened(bool opened)
    {
        GameStatus.GateOpened = opened;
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

    /// <summary>
    /// Pulls native world-content transitions (item pickup/placement, gate open)
    /// into <see cref="GameStatus"/> and returns true if any state changed.
    /// </summary>
    public static bool SyncFromNativeToGameStatus()
    {
        if (!Native.IsRegistered)
        {
            return false;
        }

        bool changed = false;
        foreach (InteractableId id in GameStatus.SnowmanItemIds)
        {
            ItemState nativeState = GetItemState(id);
            if (nativeState != ItemState.None && GameStatus.GetItem(id) != nativeState)
            {
                GameStatus.SetItemState(id, nativeState);
                changed = true;
            }
        }

        bool nativeGate = GetGateOpened();
        if (nativeGate && !GameStatus.GateOpened)
        {
            GameStatus.GateOpened = true;
            changed = true;
        }

        return changed;
    }

    /// <summary>
    /// Pushes <see cref="GameStatus"/> (e.g. after <see cref="Persist.LoadGame"/>)
    /// into native world content so restored items and gate stay consistent.
    /// </summary>
    public static void PushGameStatusToNative()
    {
        if (!Native.IsRegistered)
        {
            return;
        }

        foreach (InteractableId id in GameStatus.SnowmanItemIds)
        {
            Native.blunder_world_content_set_item_state((int)id, (int)GameStatus.GetItem(id));
        }

        Native.blunder_world_content_set_gate_opened(GameStatus.GateOpened);
    }
}
