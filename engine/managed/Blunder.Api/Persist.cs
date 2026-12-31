using System.Globalization;
using System.Text;

namespace Blunder;

/// <summary>
/// Generic persistence autoload. Walks registered savers and the
/// <see cref="PersistGroup"/> group. Auto-save runs every 5 seconds when
/// <see cref="GameSettings.AutoSave"/> is enabled and <see cref="CanSave"/> is true.
/// </summary>
public static class Persist
{
    public const float AutoSaveInterval = 5f;
    public const string DefaultKey = "0";

    public static string PersistGroup { get; set; } = "Persist";
    public static float SecondsUntilAutoSave => s_timer;
    public static int SaveCount => s_saveCount;
    public static int RegistrationCount => s_entries.Count;
    public static bool SequenceGateActive { get; set; }
    public static bool ActorInInteraction { get; set; }
    public static Func<bool>? CanSavePredicate { get; set; }
    public static Func<bool>? CanForceSavePredicate { get; set; }
    public static event Action<string>? AfterLoad;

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
        !SequenceGateActive &&
        !ActorInInteraction &&
        (CanSavePredicate == null || CanSavePredicate());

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
        CanSavePredicate = null;
        CanForceSavePredicate = null;
        AfterLoad = null;
        PersistGroup = "Persist";
    }

    public static void ResetTimer() => s_timer = AutoSaveInterval;

    public static ObjectHandle[] FindPersistGroupObjects()
    {
        if (!Native.IsRegistered)
        {
            return [];
        }

        return ObjectHandle.FindObjectsInGroup(PersistGroup);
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

    public static bool SaveExists(string key = DefaultKey) => File.Exists(SavePath(key));

    /// <summary>
    /// Consumes HUD Continue / Save / Settings requests raised by <c>GameShell</c>
    /// (native C-ABI v24) or <see cref="PlayShell.RequestAction"/> (in-memory offline tests).
    /// </summary>
    public static void ProcessShellMarkers(string key = DefaultKey)
    {
        _ = GameSettings.SyncPendingReload();
        uint reqs = PlayShell.PeekRequests();
        if ((reqs & PlayShell.ReqManualSave) != 0u)
        {
            bool saved = TrySaveGameForced(key);
            PlayShell.AckRequest(PlayShell.ReqManualSave, saved);
        }

        if ((reqs & PlayShell.ReqContinueLoad) != 0u)
        {
            bool loaded = LoadGame(key);
            if (loaded)
            {
                AfterLoad?.Invoke(key);
            }

            PlayShell.AckRequest(PlayShell.ReqContinueLoad, loaded);
        }
    }

    public static bool ConsumePendingContinue(string key = DefaultKey)
    {
        if ((PlayShell.PeekRequests() & PlayShell.ReqContinueLoad) == 0u)
        {
            return false;
        }

        bool loaded = LoadGame(key);
        PlayShell.AckRequest(PlayShell.ReqContinueLoad, loaded);
        return loaded;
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
        _ = TrySaveGameForced(key);
    }

    static bool TrySaveGameForced(string key)
    {
        if (CanForceSavePredicate != null && !CanForceSavePredicate())
        {
            return false;
        }

        WriteSaveFile(key);
        return true;
    }

    static void WriteSaveFile(string key)
    {
        Directory.CreateDirectory(SaveDirectory);
        StringBuilder body = new();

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

            ParsePersistEntityLine(line);
            for (int loader = 0; loader < s_entries.Count; ++loader)
            {
                s_entries[loader].Load(line);
            }
        }

        return true;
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
