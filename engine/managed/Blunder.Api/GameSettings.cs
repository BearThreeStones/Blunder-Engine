using System.Globalization;
using System.Text;

namespace Blunder;

/// <summary>
/// Godot Settings autoload: apply, persist (<c>settings.cfg</c>), and push
/// volume fields to native <see cref="Audio"/> buses. English strings only.
/// </summary>
public static class GameSettings
{
    public const string Windowed = "WINDOWED";
    public const string Borderless = "BORDERLESS";
    public const string Fullscreen = "FULLSCREEN";
    public const string ShadowLow = "LOW";
    public const string ShadowDefault = "DEFAULT";

    static float s_masterVolume = 1f;
    static float s_musicVolume = 1f;
    static float s_ambienceVolume = 1f;
    static float s_sfxVolume = 1f;
    static float s_uiVolume = 1f;

    /// <summary>Optional directory override; defaults to <see cref="Persist.SaveDirectory"/>.</summary>
    public static string? SettingsDirectory { get; set; }

    public static string SettingsPath =>
        Path.Combine(SettingsDirectory ?? Persist.SaveDirectory, "settings.cfg");

    [Obsolete("Use PlayShell.PeekRequests/AckRequest C-ABI shell events.")]
    public static string PendingSettingsReloadPath =>
        Path.Combine(SettingsDirectory ?? Persist.SaveDirectory, "pending_settings_reload");

    /// <summary>
    /// Reloads <c>settings.cfg</c> when native <c>GameShell</c> raised
    /// <see cref="PlayShell.ReqSettingsReload"/> (or, only in unregistered managed
    /// tests, when the legacy <c>pending_settings_reload</c> marker exists).
    /// </summary>
    public static bool SyncPendingReload()
    {
        if ((PlayShell.PeekRequests() & PlayShell.ReqSettingsReload) != 0u)
        {
            Load();
            PlayShell.AckRequest(PlayShell.ReqSettingsReload, true);
            return true;
        }

        if (Native.IsRegistered)
        {
            return false;
        }

#pragma warning disable CS0618
        string path = PendingSettingsReloadPath;
#pragma warning restore CS0618
        if (!File.Exists(path))
        {
            return false;
        }

        try
        {
            File.Delete(path);
        }
        catch (IOException)
        {
            return false;
        }

        Load();
        return true;
    }

    public static bool AutoSave { get; set; } = true;
    public static string WindowMode { get; set; } = Borderless;
    public static int ResolutionX { get; set; } = 1920;
    public static int ResolutionY { get; set; } = 1080;
    public static string ShadowQuality { get; set; } = ShadowDefault;
    public static bool Dof { get; set; } = true;
    public static bool SsAa { get; set; } = true;

    public static float MasterVolume
    {
        get => s_masterVolume;
        set
        {
            s_masterVolume = Math.Clamp(value, 0f, 1f);
            PushAudioVolumes();
        }
    }

    public static float MusicVolume
    {
        get => s_musicVolume;
        set
        {
            s_musicVolume = Math.Clamp(value, 0f, 1f);
            PushAudioVolumes();
        }
    }

    public static float AmbienceVolume
    {
        get => s_ambienceVolume;
        set
        {
            s_ambienceVolume = Math.Clamp(value, 0f, 1f);
            PushAudioVolumes();
        }
    }

    public static float SfxVolume
    {
        get => s_sfxVolume;
        set
        {
            s_sfxVolume = Math.Clamp(value, 0f, 1f);
            PushAudioVolumes();
        }
    }

    public static float UiVolume
    {
        get => s_uiVolume;
        set
        {
            s_uiVolume = Math.Clamp(value, 0f, 1f);
            PushAudioVolumes();
        }
    }

    public static bool BassCut { get; set; }
    public static float BassFreq { get; set; } = 70f;
    public static bool AudioMono { get; set; }

    public static float MouseSensitivity
    {
        get => InputController.MouseSensitivity;
        set => InputController.MouseSensitivity = value;
    }

    public static void Apply(string setting, object value) =>
        Apply(setting, value, store: false);

    public static void Apply(string setting, object value, bool store)
    {
        SyncPendingReload();
        switch (setting)
        {
            case "auto_save":
                AutoSave = AsBool(value, true);
                break;
            case "window_mode":
                WindowMode = value as string ?? Borderless;
                break;
            case "resolution":
                if (value is ValueTuple<int, int> res)
                {
                    ResolutionX = res.Item1;
                    ResolutionY = res.Item2;
                }

                break;
            case "shadow_quality":
                ShadowQuality = value as string ?? ShadowDefault;
                break;
            case "dof":
                Dof = AsBool(value, true);
                break;
            case "ss_aa":
                SsAa = AsBool(value, true);
                break;
            case "master_volume":
                MasterVolume = AsFloat(value, 1f);
                break;
            case "music_volume":
                MusicVolume = AsFloat(value, 1f);
                break;
            case "ambience_volume":
                AmbienceVolume = AsFloat(value, 1f);
                break;
            case "sfx_volume":
                SfxVolume = AsFloat(value, 1f);
                break;
            case "ui_volume":
                UiVolume = AsFloat(value, 1f);
                break;
            case "bass_cut":
                BassCut = AsBool(value, false);
                break;
            case "bass_freq":
                BassFreq = AsFloat(value, 70f);
                break;
            case "audio_mono":
                AudioMono = AsBool(value, false);
                break;
            case "mouse_sensitivity":
                MouseSensitivity = AsFloat(value, 1f);
                break;
        }

        if (store)
        {
            Save();
        }
    }

    public static void Store(string setting, object value) =>
        Apply(setting, value, store: true);

    public static void Save()
    {
        string path = SettingsPath;
        string? dir = Path.GetDirectoryName(path);
        if (!string.IsNullOrEmpty(dir))
        {
            Directory.CreateDirectory(dir);
        }

        StringBuilder sb = new();
        sb.AppendLine("auto_save=" + (AutoSave ? "1" : "0"));
        sb.AppendLine("window_mode=" + WindowMode);
        sb.AppendLine("resolution_x=" + ResolutionX.ToString(CultureInfo.InvariantCulture));
        sb.AppendLine("resolution_y=" + ResolutionY.ToString(CultureInfo.InvariantCulture));
        sb.AppendLine("shadow_quality=" + ShadowQuality);
        sb.AppendLine("dof=" + (Dof ? "1" : "0"));
        sb.AppendLine("ss_aa=" + (SsAa ? "1" : "0"));
        sb.AppendLine("master_volume=" + s_masterVolume.ToString("0.####", CultureInfo.InvariantCulture));
        sb.AppendLine("music_volume=" + s_musicVolume.ToString("0.####", CultureInfo.InvariantCulture));
        sb.AppendLine("ambience_volume=" + s_ambienceVolume.ToString("0.####", CultureInfo.InvariantCulture));
        sb.AppendLine("sfx_volume=" + s_sfxVolume.ToString("0.####", CultureInfo.InvariantCulture));
        sb.AppendLine("ui_volume=" + s_uiVolume.ToString("0.####", CultureInfo.InvariantCulture));
        sb.AppendLine("bass_cut=" + (BassCut ? "1" : "0"));
        sb.AppendLine("bass_freq=" + BassFreq.ToString("0.####", CultureInfo.InvariantCulture));
        sb.AppendLine("audio_mono=" + (AudioMono ? "1" : "0"));
        sb.AppendLine("mouse_sensitivity=" + MouseSensitivity.ToString("0.####", CultureInfo.InvariantCulture));
        File.WriteAllText(path, sb.ToString());
    }

    public static bool Load()
    {
        string path = SettingsPath;
        if (!File.Exists(path))
        {
            PushAudioVolumes();
            return false;
        }

        string[] lines = File.ReadAllLines(path);
        for (int i = 0; i < lines.Length; ++i)
        {
            string line = lines[i].Trim();
            int eq = line.IndexOf('=');
            if (eq <= 0 || eq >= line.Length - 1)
            {
                continue;
            }

            string key = line[..eq].Trim();
            string raw = line[(eq + 1)..].Trim();
            switch (key)
            {
                case "auto_save":
                    AutoSave = ParseBool(raw, true);
                    break;
                case "window_mode":
                    WindowMode = raw;
                    break;
                case "resolution_x":
                    if (int.TryParse(raw, NumberStyles.Integer, CultureInfo.InvariantCulture, out int rx) && rx > 0)
                    {
                        ResolutionX = rx;
                    }

                    break;
                case "resolution_y":
                    if (int.TryParse(raw, NumberStyles.Integer, CultureInfo.InvariantCulture, out int ry) && ry > 0)
                    {
                        ResolutionY = ry;
                    }

                    break;
                case "shadow_quality":
                    ShadowQuality = raw;
                    break;
                case "dof":
                    Dof = ParseBool(raw, true);
                    break;
                case "ss_aa":
                    SsAa = ParseBool(raw, true);
                    break;
                case "master_volume":
                    if (TryParseFloat(raw, out float mv))
                    {
                        s_masterVolume = Math.Clamp(mv, 0f, 1f);
                    }

                    break;
                case "music_volume":
                    if (TryParseFloat(raw, out float muv))
                    {
                        s_musicVolume = Math.Clamp(muv, 0f, 1f);
                    }

                    break;
                case "ambience_volume":
                    if (TryParseFloat(raw, out float av))
                    {
                        s_ambienceVolume = Math.Clamp(av, 0f, 1f);
                    }

                    break;
                case "sfx_volume":
                    if (TryParseFloat(raw, out float sv))
                    {
                        s_sfxVolume = Math.Clamp(sv, 0f, 1f);
                    }

                    break;
                case "ui_volume":
                    if (TryParseFloat(raw, out float uv))
                    {
                        s_uiVolume = Math.Clamp(uv, 0f, 1f);
                    }

                    break;
                case "bass_cut":
                    BassCut = ParseBool(raw, false);
                    break;
                case "bass_freq":
                    if (TryParseFloat(raw, out float bf))
                    {
                        BassFreq = bf;
                    }

                    break;
                case "audio_mono":
                    AudioMono = ParseBool(raw, false);
                    break;
                case "mouse_sensitivity":
                    if (TryParseFloat(raw, out float ms))
                    {
                        MouseSensitivity = ms;
                    }

                    break;
            }
        }

        PushAudioVolumes();
#pragma warning disable CS0618
        string marker = PendingSettingsReloadPath;
#pragma warning restore CS0618
        if (File.Exists(marker))
        {
            try
            {
                File.Delete(marker);
            }
            catch (IOException)
            {
            }
        }

        return true;
    }

    public static void PushAudioVolumes() =>
        Audio.SetBusVolumes(
            s_masterVolume, s_musicVolume, s_ambienceVolume, s_sfxVolume, s_uiVolume);

    public static void Reset()
    {
        AutoSave = true;
        WindowMode = Borderless;
        ResolutionX = 1920;
        ResolutionY = 1080;
        ShadowQuality = ShadowDefault;
        Dof = true;
        SsAa = true;
        s_masterVolume = 1f;
        s_musicVolume = 1f;
        s_ambienceVolume = 1f;
        s_sfxVolume = 1f;
        s_uiVolume = 1f;
        BassCut = false;
        BassFreq = 70f;
        AudioMono = false;
        MouseSensitivity = 1f;
        PushAudioVolumes();
    }

    static bool AsBool(object value, bool fallback) =>
        value is bool b ? b : fallback;

    static bool ParseBool(string raw, bool fallback)
    {
        if (raw == "1" || raw.Equals("true", StringComparison.OrdinalIgnoreCase))
        {
            return true;
        }

        if (raw == "0" || raw.Equals("false", StringComparison.OrdinalIgnoreCase))
        {
            return false;
        }

        return fallback;
    }

    static bool TryParseFloat(string raw, out float value) =>
        float.TryParse(raw, NumberStyles.Float, CultureInfo.InvariantCulture, out value);

    static float AsFloat(object value, float fallback) =>
        value switch
        {
            float f => f,
            double d => (float)d,
            int i => i,
            _ => fallback,
        };
}
