namespace Blunder;

/// <summary>Godot Settings autoload: apply/store values. Audio apply waits on the kernel.</summary>
public static class GameSettings
{
    public const string Windowed = "WINDOWED";
    public const string Borderless = "BORDERLESS";
    public const string Fullscreen = "FULLSCREEN";
    public const string ShadowLow = "LOW";
    public const string ShadowDefault = "DEFAULT";

    public static bool AutoSave { get; set; } = true;
    public static string WindowMode { get; set; } = Borderless;
    public static int ResolutionX { get; set; } = 1920;
    public static int ResolutionY { get; set; } = 1080;
    public static string ShadowQuality { get; set; } = ShadowDefault;
    public static bool Dof { get; set; } = true;
    public static bool SsAa { get; set; } = true;
    public static float MasterVolume { get; set; } = 1f;
    public static float MusicVolume { get; set; } = 1f;
    public static float AmbienceVolume { get; set; } = 1f;
    public static float SfxVolume { get; set; } = 1f;
    public static float UiVolume { get; set; } = 1f;
    public static bool BassCut { get; set; }
    public static float BassFreq { get; set; } = 70f;
    public static bool AudioMono { get; set; }
    public static float MouseSensitivity
    {
        get => InputController.MouseSensitivity;
        set => InputController.MouseSensitivity = value;
    }

    public static void Apply(string setting, object value)
    {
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
    }

    public static void Reset()
    {
        AutoSave = true;
        WindowMode = Borderless;
        ResolutionX = 1920;
        ResolutionY = 1080;
        ShadowQuality = ShadowDefault;
        Dof = true;
        SsAa = true;
        MasterVolume = 1f;
        MusicVolume = 1f;
        AmbienceVolume = 1f;
        SfxVolume = 1f;
        UiVolume = 1f;
        BassCut = false;
        BassFreq = 70f;
        AudioMono = false;
        MouseSensitivity = 1f;
    }

    static bool AsBool(object value, bool fallback) =>
        value is bool b ? b : fallback;

    static float AsFloat(object value, float fallback) =>
        value switch
        {
            float f => f,
            double d => (float)d,
            int i => i,
            _ => fallback,
        };
}
