namespace Blunder;

/// <summary>
/// Managed localization string-table lookup (`Tr`) mirrored with native
/// <c>Blunder::Localization</c>. Delegates to native when registered and uses
/// an English fallback table for standalone unit tests.
/// </summary>
public static class Localization
{
    static string s_locale = "en";
    static readonly Dictionary<string, Dictionary<string, string>> s_tables = CreateDefaultTables();

    public static string Locale
    {
        get => s_locale;
        set => s_locale = string.IsNullOrWhiteSpace(value) ? "en" : value.Trim();
    }

    public static void Reset()
    {
        s_locale = "en";
        s_tables.Clear();
        foreach (KeyValuePair<string, Dictionary<string, string>> pair in CreateDefaultTables())
        {
            s_tables[pair.Key] = pair.Value;
        }
    }

    public static void SetEntry(string locale, string key, string value)
    {
        if (string.IsNullOrWhiteSpace(locale) || string.IsNullOrWhiteSpace(key))
        {
            return;
        }

        if (!s_tables.TryGetValue(locale, out Dictionary<string, string>? table))
        {
            table = new Dictionary<string, string>(StringComparer.Ordinal);
            s_tables[locale] = table;
        }

        table[key] = value ?? string.Empty;
    }

    public static string Tr(string key)
    {
        if (string.IsNullOrEmpty(key))
        {
            return string.Empty;
        }

        if (Native.IsRegistered &&
            Native.blunder_localization_tr(key, out string nativeValue) == Native.Ok &&
            !string.IsNullOrEmpty(nativeValue) &&
            nativeValue != key)
        {
            return nativeValue;
        }

        if (s_tables.TryGetValue(s_locale, out Dictionary<string, string>? active) &&
            active.TryGetValue(key, out string? found))
        {
            return found;
        }

        if (s_locale != "en" &&
            s_tables.TryGetValue("en", out Dictionary<string, string>? en) &&
            en.TryGetValue(key, out string? fallback))
        {
            return fallback;
        }

        return key;
    }

    public static bool HasKey(string key, string? locale = null)
    {
        if (string.IsNullOrEmpty(key))
        {
            return false;
        }

        string loc = string.IsNullOrWhiteSpace(locale) ? s_locale : locale;
        return s_tables.TryGetValue(loc, out Dictionary<string, string>? table) &&
               table.ContainsKey(key);
    }

    static Dictionary<string, Dictionary<string, string>> CreateDefaultTables() =>
        new(StringComparer.Ordinal)
        {
            ["en"] = new Dictionary<string, string>(StringComparer.Ordinal)
            {
                ["ui.title"] = "Dog Walk",
                ["ui.new_game"] = "New Game",
                ["ui.continue"] = "Continue",
                ["ui.settings"] = "Settings",
                ["ui.quit"] = "Quit",
                ["ui.paused"] = "Paused",
                ["ui.resume"] = "Resume",
                ["ui.save"] = "Save",
                ["ui.load"] = "Load",
                ["ui.quit_to_menu"] = "Quit to Menu",
                ["ui.save_and_quit"] = "Save & Quit",
                ["ui.window_mode"] = "Window",
                ["ui.resolution"] = "Resolution",
                ["ui.auto_save"] = "Auto-Save",
                ["ui.dof"] = "Depth of Field",
                ["ui.vol_master"] = "Master",
                ["ui.vol_music"] = "Music",
                ["ui.vol_ambience"] = "Ambience",
                ["ui.vol_sfx"] = "SFX",
                ["ui.vol_ui"] = "UI",
                ["ui.apply"] = "Apply",
                ["ui.back"] = "Back",
                ["ui.reset"] = "Reset",
                ["ui.on"] = "On",
                ["ui.off"] = "Off",
                ["ui.window_windowed"] = "Windowed",
                ["ui.window_borderless"] = "Borderless",
                ["ui.window_fullscreen"] = "Fullscreen",
                ["sub.lets_walk"] = "Let's walk.",
                ["sub.welcome_back"] = "Welcome back.",
                ["sub.game_saved"] = "Game saved.",
                ["sub.game_loaded"] = "Save loaded.",
                ["sub.settings_saved"] = "Settings saved.",
                ["sub.item_branch"] = "Found a sturdy branch!",
                ["sub.item_tennis_ball"] = "Found a tennis ball!",
                ["sub.item_shovel"] = "Found a snow shovel!",
                ["sub.item_traffic_cone"] = "Found a traffic cone!",
                ["sub.snowman_piece"] = "Added a piece to the snowman.",
                ["sub.gate_opened"] = "The fence gate swung open.",
                ["sub.the_end"] = "The snowman is complete. The end.",
            },
        };
}
