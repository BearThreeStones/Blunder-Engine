using System.Globalization;
using System.Text;

namespace Blunder;

/// <summary>
/// Godot SaveManager autoload. Walks registered savers and the <c>Persist</c> group.
/// Auto-save runs every 5 seconds during Gameplay when <see cref="GameSettings.AutoSave"/>
/// is enabled. Triggered via 1:1 <see cref="Message.Send"/> of
/// the auto-save message, not a SignalBus.
/// </summary>
public static class Persist
{
    public const float AutoSaveInterval = 5f;
    public const string DefaultKey = "0";

    public static float SecondsUntilAutoSave => s_timer;
    public static int SaveCount => s_saveCount;
    public static int RegistrationCount => s_entries.Count;
    public static bool SequenceGateActive { get; set; }
    public static bool ActorInInteraction { get; set; }

    static string? s_saveDirectoryOverride;

    public static string SaveDirectory
    {
        get
        {
            if (!string.IsNullOrEmpty(s_saveDirectoryOverride))
            {
                return s_saveDirectoryOverride;
            }

            if (Native.IsRegistered &&
                Native.blunder_shell_save_directory(out string nativeDir) == Native.Ok &&
                !string.IsNullOrWhiteSpace(nativeDir))
            {
                return nativeDir;
            }

            return Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "Blunder",
                GameplayHost.DefaultSaveSubdir);
        }
        set => s_saveDirectoryOverride = string.IsNullOrEmpty(value) ? null : value;
    }

    static float s_timer = AutoSaveInterval;
    static int s_saveCount;
    static readonly List<(Func<string> Save, Action<string> Load)> s_entries = [];

    /// <summary>
    /// Game C# sets this during the gate sequence. Autosave stays off until it clears.
    /// </summary>
    public static bool BlockAutoSave { get; set; }

    public static bool CanSave =>
        !BlockAutoSave &&
        GameStatus.Current == GameState.Gameplay &&
        !SequenceGateActive &&
        !ActorInInteraction;

    public static void Register(Func<string> save, Action<string> load)
    {
        if (save == null || load == null)
        {
            return;
        }

        for (int i = 0; i < s_entries.Count; ++i)
        {
            if (s_entries[i].Save == save && s_entries[i].Load == load)
            {
                return;
            }
        }

        s_entries.Add((save, load));
    }

    public static void Unregister(Func<string> save, Action<string> load)
    {
        for (int i = s_entries.Count - 1; i >= 0; --i)
        {
            if (s_entries[i].Save == save && s_entries[i].Load == load)
            {
                s_entries.RemoveAt(i);
            }
        }
    }

    public static void ClearRegistrations()
    {
        s_entries.Clear();
        s_timer = AutoSaveInterval;
        s_saveCount = 0;
        SequenceGateActive = false;
        ActorInInteraction = false;
    }

    public static void ResetTimer() => s_timer = AutoSaveInterval;

    public static ObjectHandle[] FindPersistGroupObjects()
    {
        if (!Native.IsRegistered)
        {
            return [];
        }

        return ObjectHandle.FindObjectsInGroup(GameStatus.PersistGroup);
    }

    public static void Tick(float deltaTime)
    {
        GameSettings.SyncPendingReload();
        if (deltaTime <= 0f || !GameSettings.AutoSave || !CanSave)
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
        GameSettings.SyncPendingReload();
        if (GameSettings.AutoSave)
        {
            SaveGame();
        }
    }

    public static string SavePath(string key = DefaultKey) =>
        Path.Combine(SaveDirectory, "savegame_" + key + ".save");

    [Obsolete("Use PlayShell.PeekRequests/AckRequest C-ABI shell events.")]
    public static string PendingContinuePath =>
        Path.Combine(SaveDirectory, "pending_continue");

    [Obsolete("Use PlayShell.PeekRequests/AckRequest C-ABI shell events.")]
    public static string PendingManualSavePath =>
        Path.Combine(SaveDirectory, "pending_manual_save");

    [Obsolete("Use PlayShell.PeekRequests/AckRequest C-ABI shell events.")]
    public static string PendingSettingsReloadPath =>
        Path.Combine(SaveDirectory, "pending_settings_reload");

    public static bool SaveExists(string key = DefaultKey) => File.Exists(SavePath(key));

    /// <summary>
    /// Consumes HUD Continue / Save / Settings requests raised by native <c>GameShell</c>
    /// over C-ABI. Retains legacy disk marker fallback only when <c>!Native.IsRegistered</c>
    /// for standalone managed tests.
    /// </summary>
    public static void ProcessShellMarkers(string key = DefaultKey)
    {
        bool reloaded = GameSettings.SyncPendingReload();
        uint reqs = PlayShell.PeekRequests();
        if ((reqs & PlayShell.ReqManualSave) != 0u)
        {
            SaveGameForced(key);
            PlayShell.AckRequest(PlayShell.ReqManualSave, true);
        }

        if ((reqs & PlayShell.ReqContinueLoad) != 0u)
        {
            bool loaded = LoadGame(key);
            if (loaded)
            {
                WorldContent.PushGameStatusToNative();
            }

            PlayShell.AckRequest(PlayShell.ReqContinueLoad, loaded);
        }

        if (Native.IsRegistered)
        {
            return;
        }

#pragma warning disable CS0618
        if (!reloaded && TryDeleteMarker(PendingSettingsReloadPath))
        {
            GameSettings.Load();
        }

        if (TryDeleteMarker(PendingManualSavePath))
        {
            SaveGameForced(key);
        }

        if (File.Exists(PendingContinuePath) && ConsumePendingContinue(key))
        {
            WorldContent.PushGameStatusToNative();
        }
#pragma warning restore CS0618
    }

    public static bool ConsumePendingContinue(string key = DefaultKey)
    {
        if ((PlayShell.PeekRequests() & PlayShell.ReqContinueLoad) != 0u)
        {
            bool loaded = LoadGame(key);
            PlayShell.AckRequest(PlayShell.ReqContinueLoad, loaded);
            return loaded;
        }

        if (Native.IsRegistered)
        {
            return false;
        }

#pragma warning disable CS0618
        if (!TryDeleteMarker(PendingContinuePath))
        {
            return false;
        }
#pragma warning restore CS0618

        return LoadGame(key);
    }

    public static void SaveGame(string key = DefaultKey)
    {
        if (!CanSave)
        {
            return;
        }

        WriteSaveFile(key);
    }

    /// <summary>HUD Save path: write rich save even when AutoSave is off / pause gates hold.</summary>
    public static void SaveGameForced(string key = DefaultKey)
    {
        if (GameStatus.Current == GameState.Loading)
        {
            return;
        }

        WriteSaveFile(key);
    }

    static void WriteSaveFile(string key)
    {
        Directory.CreateDirectory(SaveDirectory);
        StringBuilder body = new();
        body.AppendLine(FormatStatusLine());

        for (int i = 0; i < s_entries.Count; ++i)
        {
            string line = s_entries[i].Save();
            if (!string.IsNullOrEmpty(line))
            {
                body.AppendLine(line);
            }
        }

        ObjectHandle[] persistObjects = FindPersistGroupObjects();
        for (int i = 0; i < persistObjects.Length; ++i)
        {
            ObjectHandle obj = persistObjects[i];
            if (!obj.IsValid)
            {
                continue;
            }

            string name = obj.Name;
            if (string.IsNullOrEmpty(name))
            {
                continue;
            }

            Vec3 pos = obj.Position;
            body.Append("PersistEntity ");
            body.Append(name);
            body.Append(' ');
            body.Append(pos.X.ToString("R", CultureInfo.InvariantCulture));
            body.Append(' ');
            body.Append(pos.Y.ToString("R", CultureInfo.InvariantCulture));
            body.Append(' ');
            body.AppendLine(pos.Z.ToString("R", CultureInfo.InvariantCulture));
        }

        File.WriteAllText(SavePath(key), body.ToString());
        ++s_saveCount;
    }

    static bool TryDeleteMarker(string path)
    {
        if (!File.Exists(path))
        {
            return false;
        }

        try
        {
            File.Delete(path);
            return true;
        }
        catch (IOException)
        {
            return false;
        }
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
            string line = lines[i];
            if (string.IsNullOrWhiteSpace(line))
            {
                continue;
            }

            ParseStatusLine(line);
            ParsePersistEntityLine(line);
            for (int loader = 0; loader < s_entries.Count; ++loader)
            {
                s_entries[loader].Load(line);
            }
        }

        return true;
    }

    static string FormatStatusLine()
    {
        Dictionary<string, object> state = GameStatus.SaveState();
        bool gate = (bool)state["gate_opened"];
        Dictionary<string, int> items = (Dictionary<string, int>)state["items_status"];
        StringBuilder sb = new();
        sb.Append("GameStatus gate_opened=");
        sb.Append(gate ? '1' : '0');
        foreach (InteractableId id in GameStatus.SnowmanItemIds)
        {
            string name = id.ToString();
            int value = items.TryGetValue(name, out int v) ? v : (int)ItemState.None;
            sb.Append(' ');
            sb.Append(name);
            sb.Append('=');
            sb.Append(value.ToString(CultureInfo.InvariantCulture));
        }

        return sb.ToString();
    }

    static void ParseStatusLine(string line)
    {
        if (!line.StartsWith("GameStatus ", StringComparison.Ordinal))
        {
            return;
        }

        bool gate = false;
        Dictionary<string, int>? items = null;
        string[] tokens = line.Split(' ', StringSplitOptions.RemoveEmptyEntries);
        for (int i = 1; i < tokens.Length; ++i)
        {
            int eq = tokens[i].IndexOf('=');
            if (eq <= 0 || eq >= tokens[i].Length - 1)
            {
                continue;
            }

            string key = tokens[i][..eq];
            string raw = tokens[i][(eq + 1)..];
            if (key == "gate_opened")
            {
                gate = raw == "1" || raw.Equals("true", StringComparison.OrdinalIgnoreCase);
            }
            else if (int.TryParse(raw, NumberStyles.Integer, CultureInfo.InvariantCulture, out int itemValue))
            {
                items ??= new Dictionary<string, int>(StringComparer.Ordinal);
                items[key] = itemValue;
            }
        }

        GameStatus.LoadState(gate, items);
    }

    static void ParsePersistEntityLine(string line)
    {
        if (!Native.IsRegistered || !line.StartsWith("PersistEntity ", StringComparison.Ordinal))
        {
            return;
        }

        string[] parts = line.Split(' ', StringSplitOptions.RemoveEmptyEntries);
        if (parts.Length < 5)
        {
            return;
        }

        if (!float.TryParse(parts[2], NumberStyles.Float, CultureInfo.InvariantCulture, out float x) ||
            !float.TryParse(parts[3], NumberStyles.Float, CultureInfo.InvariantCulture, out float y) ||
            !float.TryParse(parts[4], NumberStyles.Float, CultureInfo.InvariantCulture, out float z))
        {
            return;
        }

        ObjectHandle[] persistObjects = FindPersistGroupObjects();
        for (int i = 0; i < persistObjects.Length; ++i)
        {
            if (persistObjects[i].IsValid && persistObjects[i].Name == parts[1])
            {
                persistObjects[i].Position = new Vec3(x, y, z);
                return;
            }
        }
    }
}
