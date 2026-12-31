using System.Globalization;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace Blunder;

/// <summary>
/// Drives the existing player shell, fade, pause, and audio player.
/// Pause does not lock the editor fly camera.
/// </summary>
public static class PlayShell
{
    public const int ScreenStart = 0;
    public const int ScreenGameplay = 1;
    public const int ScreenPause = 2;
    public const int ScreenSettings = 3;

    public const int CmdNone = 0;
    public const int CmdNewGame = 1;
    public const int CmdContinue = 2;
    public const int CmdOpenSettings = 3;
    public const int CmdQuit = 4;
    public const int CmdResume = 5;
    public const int CmdSaveAndQuit = 6;
    public const int CmdQuitToMenu = 7;
    public const int CmdApplySettings = 8;
    public const int CmdCloseSettings = 9;
    public const int CmdCredits = 10;
    public const int CmdEscape = 11;
    public const int CmdSaveGame = 12;
    public const int CmdLoadGame = 13;

    public const uint ReqNone = 0u;
    public const uint ReqContinueLoad = 1u << 0;
    public const uint ReqManualSave = 1u << 1;
    public const uint ReqSettingsReload = 1u << 2;

    static uint s_managedPendingRequests;

    public const int BubbleNone = 0;
    public const int BubbleBranch = 1;
    public const int BubbleSnowman = 2;
    public const int BubbleTreat = 3;

    public const int BusSfx = 3;
    public const int BusUi = 4;

    static Action<float>? s_hook;

    public static bool Active
    {
        get
        {
            if (!Native.IsRegistered)
            {
                return false;
            }

            return Native.blunder_shell_active(out int active) == Native.Ok && active != 0;
        }
    }

    public static unsafe void SetHook(Action<float>? hook)
    {
        s_hook = hook;
        if (Native.IsRegistered)
        {
            Native.blunder_flow_set_hook(hook != null ? &OnFlow : null);
        }
    }

    public static int Screen
    {
        get
        {
            if (Native.blunder_shell_get_screen(out int screen) != Native.Ok)
            {
                return ScreenGameplay;
            }

            return screen;
        }
        set => Native.blunder_shell_set_screen(value);
    }

    public static void SetFade(float alpha) => Native.blunder_shell_set_fade(alpha);

    public static void SetBody(string text) => Native.blunder_shell_set_body(text);

    public static void SetHold(bool hold) => Native.blunder_shell_set_hold(hold ? 1 : 0);

    public static void SetEnding(bool active) => Native.blunder_shell_set_ending(active ? 1 : 0);

    public static void SetSubtitle(string text, float seconds) =>
        Native.blunder_shell_set_subtitle(text, seconds);

    public static bool ShowSubtitle(string textOrKey, float durationSeconds = 2.5f) =>
        !string.IsNullOrEmpty(textOrKey) &&
        Native.IsRegistered &&
        Native.blunder_game_shell_show_subtitle(textOrKey, durationSeconds) == Native.Ok;

    public static bool SendGameShellCommand(int command, float value = 0f) =>
        Native.IsRegistered && Native.blunder_game_shell_command(command, value) == Native.Ok;

    public static bool TryGetGameShellState(out int screen, out bool ending, out float blend)
    {
        if (!Native.IsRegistered ||
            Native.blunder_game_shell_get_state(out screen, out int endingFlag, out blend) != Native.Ok)
        {
            screen = ScreenGameplay;
            ending = false;
            blend = 0f;
            return false;
        }

        ending = endingFlag != 0;
        return true;
    }

    public static int TakeCommand()
    {
        if (Native.blunder_shell_take_command(out int command) != Native.Ok)
        {
            return CmdNone;
        }

        return command;
    }

    public static uint PeekRequests()
    {
        if (!Native.IsRegistered)
        {
            return s_managedPendingRequests;
        }

        return Native.blunder_shell_peek_requests(out uint mask) == Native.Ok ? mask : ReqNone;
    }

    public static void RequestAction(uint mask)
    {
        if (!Native.IsRegistered)
        {
            s_managedPendingRequests |= mask;
            return;
        }

        Native.blunder_shell_request_action(mask);
    }

    public static void AckRequest(uint mask, bool succeeded = true)
    {
        if (!Native.IsRegistered)
        {
            s_managedPendingRequests &= ~mask;
            return;
        }

        Native.blunder_shell_ack_request(mask, succeeded ? 1 : 0);
    }

    public static void ResetManagedRequestsForTests() => s_managedPendingRequests = ReqNone;

    public static void SetQuitLabel(string text) => Native.blunder_shell_set_quit_label(text);

    public static void SetContinueEnabled(bool enabled) =>
        Native.blunder_shell_set_flag(1, enabled ? 1 : 0);

    public static void SetCanSave(bool canSave) =>
        Native.blunder_shell_set_flag(2, canSave ? 1 : 0);

    public static void SetBubble(int kind) => Native.blunder_shell_set_flag(3, kind);

    public static void SetWordmark(bool visible, bool rising)
    {
        Native.blunder_shell_set_flag(4, visible ? 1 : 0);
        Native.blunder_shell_set_flag(5, rising ? 1 : 0);
    }

    public static void SetWalked(bool walked) => Native.blunder_shell_set_flag(6, walked ? 1 : 0);

    public static void SetReturnFocusSettings(bool enabled) =>
        Native.blunder_shell_set_flag(8, enabled ? 1 : 0);

    public static bool CoverVisible
    {
        get
        {
            if (Native.blunder_shell_query(1, out int visible, out _) != Native.Ok)
            {
                return false;
            }

            return visible != 0;
        }
    }

    public static string PrefsLine()
    {
        if (Native.blunder_shell_prefs_line(out string line) != Native.Ok)
        {
            return "";
        }

        return line;
    }

    public static void Quit() => Native.blunder_shell_quit();

    public static bool PlayVideo(string virtualPath, bool loop = false) =>
        Native.blunder_shell_play_video(virtualPath, loop ? 1 : 0) == Native.Ok;

    public static void StopVideo() => Native.blunder_shell_stop_video();

    public static void SetWorldPrompt(
        int slot, bool visible, string? texturePath, Vec3 worldPos, float sizePx = 88f)
    {
        if (!Native.IsRegistered)
        {
            return;
        }

        Native.blunder_shell_set_world_prompt(
            slot, visible ? 1 : 0, texturePath, worldPos.X, worldPos.Y, worldPos.Z, sizePx);
    }

    public static void ClearWorldPrompt(int slot) =>
        SetWorldPrompt(slot, false, null, default, 0f);

    /// <summary>
    /// Freezes behaviour tick on the player. Does not lock the editor fly camera.
    /// </summary>
    public static void SetPaused(bool paused) => Native.blunder_play_set_paused(paused ? 1 : 0);

    public static bool PlayClip(string key, int bus, Vec3 position, bool spatial, bool loop) =>
        Native.blunder_audio_play(
            key, bus, position.X, position.Y, position.Z, spatial ? 1 : 0, loop ? 1 : 0) ==
        Native.Ok;

    public static bool TryPref(string key, out string value)
    {
        value = "";
        string line = PrefsLine();
        string needle = key + "=";
        int at = line.IndexOf(needle, StringComparison.Ordinal);
        if (at < 0)
        {
            return false;
        }

        int start = at + needle.Length;
        int end = line.IndexOf(';', start);
        value = end < 0 ? line.Substring(start) : line.Substring(start, end - start);
        return true;
    }

    public static float PrefFloat(string key, float fallback)
    {
        if (!TryPref(key, out string text))
        {
            return fallback;
        }

        return float.TryParse(text, NumberStyles.Float, CultureInfo.InvariantCulture, out float value)
            ? value
            : fallback;
    }

    public static int PrefInt(string key, int fallback)
    {
        if (!TryPref(key, out string text))
        {
            return fallback;
        }

        return int.TryParse(text, NumberStyles.Integer, CultureInfo.InvariantCulture, out int value)
            ? value
            : fallback;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static void OnFlow(float deltaTime)
    {
        try
        {
            s_hook?.Invoke(deltaTime);
        }
        catch (Exception ex)
        {
            Debug.LogErrorCaptured(ex.ToString(), ex.StackTrace);
        }
    }
}
