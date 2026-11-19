using System.Text;

namespace Blunder;

/// <summary>
/// Godot SaveManager autoload. Walks the Persist group. Auto-save is 5s.
/// Uses 1:1 <see cref="Message.Send"/> of <see cref="GameMessages.TriggerAutoSave"/>,
/// not a SignalBus.
/// </summary>
public static class Persist
{
    public const float AutoSaveInterval = 5f;

    public static float SecondsUntilAutoSave => s_timer;
    public const string DefaultKey = "0";

    public static string SaveDirectory { get; set; } =
        Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "Blunder",
            "DogWalk");

    static float s_timer = AutoSaveInterval;
    static readonly List<Func<string>> s_savers = [];
    static readonly List<Action<string>> s_loaders = [];

    /// <summary>
    /// Game C# sets this during the gate sequence. Autosave stays off until it clears.
    /// </summary>
    public static bool BlockAutoSave { get; set; }

    public static bool CanSave =>
        !BlockAutoSave &&
        GameStatus.Current == GameState.Gameplay &&
        GameStatus.Current != GameState.Loading;

    public static void Register(Func<string> save, Action<string> load)
    {
        s_savers.Add(save);
        s_loaders.Add(load);
    }

    public static void ClearRegistrations()
    {
        s_savers.Clear();
        s_loaders.Clear();
    }

    public static void Tick(float deltaTime)
    {
        if (!GameSettings.AutoSave || !CanSave)
        {
            return;
        }

        s_timer -= deltaTime;
        if (s_timer > 0f)
        {
            return;
        }

        s_timer = AutoSaveInterval;
        SaveGame();
    }

    public static void RequestAutoSave()
    {
        if (GameSettings.AutoSave)
        {
            SaveGame();
        }
    }

    public static string SavePath(string key = DefaultKey) =>
        Path.Combine(SaveDirectory, "savegame_" + key + ".save");

    public static bool SaveExists(string key = DefaultKey) => File.Exists(SavePath(key));

    public static void SaveGame(string key = DefaultKey)
    {
        if (!CanSave)
        {
            return;
        }

        Directory.CreateDirectory(SaveDirectory);
        StringBuilder body = new();
        body.AppendLine(FormatStatusLine());
        for (int i = 0; i < s_savers.Count; ++i)
        {
            string line = s_savers[i]();
            if (!string.IsNullOrEmpty(line))
            {
                body.AppendLine(line);
            }
        }

        File.WriteAllText(SavePath(key), body.ToString());
    }

    public static bool LoadGame(string key = DefaultKey)
    {
        string path = SavePath(key);
        if (!File.Exists(path))
        {
            return false;
        }

        string[] lines = File.ReadAllLines(path);
        for (int i = 0; i < lines.Length; ++i)
        {
            ParseStatusLine(lines[i]);
            for (int loader = 0; loader < s_loaders.Count; ++loader)
            {
                s_loaders[loader](lines[i]);
            }
        }

        return true;
    }

    static string FormatStatusLine()
    {
        Dictionary<string, object> state = GameStatus.SaveState();
        bool gate = (bool)state["gate_opened"];
        return "GameStatus gate_opened=" + (gate ? "1" : "0");
    }

    static void ParseStatusLine(string line)
    {
        if (!line.StartsWith("GameStatus ", StringComparison.Ordinal))
        {
            return;
        }

        bool gate = line.Contains("gate_opened=1", StringComparison.Ordinal);
        GameStatus.LoadState(gate, null);
    }
}
