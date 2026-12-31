namespace Blunder;

/// <summary>Execution stage for ordered, non-replacing <see cref="GameplayHost"/> tick hooks.</summary>
public enum GameplayTickStage
{
    /// <summary>After Ready and settings sync, before InputController sampling.</summary>
    PreInput = 0,
    /// <summary>After InputController sampling and pan update, before simulation.</summary>
    PreSimulation = 100,
    /// <summary>Main gameplay simulation phase (receives deltaTime and paused).</summary>
    Simulation = 200,
    /// <summary>Camera update phase (receives deltaTime and paused).</summary>
    Camera = 300,
    /// <summary>After camera update and before Persist shell markers and autosave.</summary>
    PostCamera = 400,
    /// <summary>After Persist.ProcessShellMarkers and Persist.Tick (e.g. HUD/telemetry).</summary>
    Late = 500,
}

/// <summary>
/// Generic entry-point hook allowing a loaded game assembly (e.g. via
/// [ModuleInitializer]) to own the per-frame gameplay tick and playtest
/// status telemetry without coupling Blunder.ScriptHost or Blunder.Api to
/// game-specific types.
/// </summary>
public static class GameplayHost
{
    readonly record struct HookEntry<T>(ulong Id, int Order, T Callback) where T : Delegate;

    sealed class HookRegistration : IDisposable
    {
        Action? _unregister;

        public HookRegistration(Action unregister) => _unregister = unregister;

        public void Dispose() => Interlocked.Exchange(ref _unregister, null)?.Invoke();
    }

    static readonly object s_hooksLock = new();
    static ulong s_nextHookId;
    static readonly List<HookEntry<Action>> s_readyHooks = new();
    static readonly List<HookEntry<Action>> s_resetHooks = new();
    static readonly Dictionary<GameplayTickStage, List<HookEntry<Action<float, bool>>>> s_tickHooks = new();

    static Action? s_readyHook;
    static Action? s_resetHook;
    static Action<float, bool>? s_tickHook;
    static Func<float, bool, bool>? s_postCameraTickHook;
    static Func<string>? s_playtestStatusProvider;

    public static bool IsNativeRegistered => Native.IsRegistered;
    public static string PrimaryActorGroup { get; set; } = "Player";
    public static string SecondaryActorGroup { get; set; } = "Companion";
    public static string DefaultSaveSubdir { get; set; } = "Default";

    public static bool SubmitWalkDrive(in BlunderWalkDrive values) =>
        Native.IsRegistered && Native.blunder_walk_submit(in values) == Native.Ok;

    public static void SetReadyHook(Action? hook) =>
        s_readyHook = hook;

    public static void SetResetHook(Action? hook) =>
        s_resetHook = hook;

    public static void SetTickHook(Action<float, bool>? hook) =>
        s_tickHook = hook;

    public static void SetPostCameraTickHook(Func<float, bool, bool>? hook) =>
        s_postCameraTickHook = hook;

    public static void SetPlaytestStatusProvider(Func<string>? provider) =>
        s_playtestStatusProvider = provider;

    public static string? GetPlaytestStatus() =>
        s_playtestStatusProvider?.Invoke();

    public static IDisposable RegisterReadyHook(Action hook, int order = 0)
    {
        ArgumentNullException.ThrowIfNull(hook);
        return Register(s_readyHooks, hook, order);
    }

    public static IDisposable RegisterResetHook(Action hook, int order = 0)
    {
        ArgumentNullException.ThrowIfNull(hook);
        return Register(s_resetHooks, hook, order);
    }

    public static IDisposable RegisterTickHook(
        GameplayTickStage stage, Action<float, bool> hook, int order = 0)
    {
        ArgumentNullException.ThrowIfNull(hook);
        if (!Enum.IsDefined(stage))
        {
            throw new ArgumentOutOfRangeException(nameof(stage), stage, "Unknown GameplayTickStage.");
        }

        lock (s_hooksLock)
        {
            if (!s_tickHooks.TryGetValue(stage, out List<HookEntry<Action<float, bool>>>? list))
            {
                list = new List<HookEntry<Action<float, bool>>>();
                s_tickHooks[stage] = list;
            }

            ulong id = ++s_nextHookId;
            InsertSorted(list, new HookEntry<Action<float, bool>>(id, order, hook));
            return new HookRegistration(() => RemoveById(list, id));
        }
    }

    internal static int RegisteredReadyHookCount
    {
        get
        {
            lock (s_hooksLock)
            {
                return s_readyHooks.Count;
            }
        }
    }

    internal static int RegisteredResetHookCount
    {
        get
        {
            lock (s_hooksLock)
            {
                return s_resetHooks.Count;
            }
        }
    }

    internal static int RegisteredTickHookCount
    {
        get
        {
            lock (s_hooksLock)
            {
                int count = 0;
                foreach (List<HookEntry<Action<float, bool>>> list in s_tickHooks.Values)
                {
                    count += list.Count;
                }

                return count;
            }
        }
    }

    internal static void InvokeReady()
    {
        Action? legacy = s_readyHook;
        if (legacy != null)
        {
            try
            {
                legacy();
            }
            catch (Exception ex)
            {
                LogHookException(ex);
            }
        }

        InvokeActionList(s_readyHooks);
    }

    internal static void InvokeReset()
    {
        Action? legacy = s_resetHook;
        if (legacy != null)
        {
            try
            {
                legacy();
            }
            catch (Exception ex)
            {
                LogHookException(ex);
            }
        }

        InvokeActionList(s_resetHooks);
    }

    internal static void InvokeTickStage(GameplayTickStage stage, float deltaTime, bool paused)
    {
        Action<float, bool>[]? snapshot = null;
        lock (s_hooksLock)
        {
            if (s_tickHooks.TryGetValue(stage, out List<HookEntry<Action<float, bool>>>? list) &&
                list.Count > 0)
            {
                snapshot = new Action<float, bool>[list.Count];
                for (int i = 0; i < list.Count; ++i)
                {
                    snapshot[i] = list[i].Callback;
                }
            }
        }

        if (snapshot == null)
        {
            return;
        }

        foreach (Action<float, bool> callback in snapshot)
        {
            try
            {
                callback(deltaTime, paused);
            }
            catch (Exception ex)
            {
                LogHookException(ex);
            }
        }
    }

    internal static bool InvokePostCameraTick(float deltaTime, bool paused) =>
        s_postCameraTickHook != null && s_postCameraTickHook(deltaTime, paused);

    internal static void ClearAllHooks()
    {
        s_readyHook = null;
        s_resetHook = null;
        s_tickHook = null;
        s_postCameraTickHook = null;
        s_playtestStatusProvider = null;
        lock (s_hooksLock)
        {
            s_readyHooks.Clear();
            s_resetHooks.Clear();
            s_tickHooks.Clear();
        }
    }

    public static void Tick(float deltaTime, bool paused = false)
    {
        Action<float, bool>? hook = s_tickHook;
        if (hook != null)
        {
            hook(deltaTime, paused);
            return;
        }

        GameplayAutoloads.Tick(deltaTime, paused);
    }

    static IDisposable Register(List<HookEntry<Action>> list, Action hook, int order)
    {
        lock (s_hooksLock)
        {
            ulong id = ++s_nextHookId;
            InsertSorted(list, new HookEntry<Action>(id, order, hook));
            return new HookRegistration(() => RemoveById(list, id));
        }
    }

    static void InsertSorted<T>(List<HookEntry<T>> list, HookEntry<T> entry) where T : Delegate
    {
        int index = list.Count;
        while (index > 0)
        {
            HookEntry<T> prev = list[index - 1];
            if (prev.Order < entry.Order || (prev.Order == entry.Order && prev.Id < entry.Id))
            {
                break;
            }

            --index;
        }

        list.Insert(index, entry);
    }

    static void RemoveById<T>(List<HookEntry<T>> list, ulong id) where T : Delegate
    {
        lock (s_hooksLock)
        {
            for (int i = 0; i < list.Count; ++i)
            {
                if (list[i].Id == id)
                {
                    list.RemoveAt(i);
                    return;
                }
            }
        }
    }

    static void InvokeActionList(List<HookEntry<Action>> list)
    {
        Action[]? snapshot = null;
        lock (s_hooksLock)
        {
            if (list.Count > 0)
            {
                snapshot = new Action[list.Count];
                for (int i = 0; i < list.Count; ++i)
                {
                    snapshot[i] = list[i].Callback;
                }
            }
        }

        if (snapshot == null)
        {
            return;
        }

        foreach (Action callback in snapshot)
        {
            try
            {
                callback();
            }
            catch (Exception ex)
            {
                LogHookException(ex);
            }
        }
    }

    static void LogHookException(Exception ex)
    {
        if (Native.IsRegistered)
        {
            Debug.LogErrorCaptured(ex.ToString(), ex.StackTrace);
        }
    }
}
