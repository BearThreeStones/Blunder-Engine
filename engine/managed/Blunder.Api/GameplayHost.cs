namespace Blunder;

/// <summary>
/// Generic entry-point hook allowing a loaded game assembly (e.g. via
/// [ModuleInitializer]) to own the per-frame gameplay tick and playtest
/// status telemetry without coupling Blunder.ScriptHost or Blunder.Api to
/// game-specific types.
/// </summary>
public static class GameplayHost
{
    static Action? s_readyHook;
    static Action? s_resetHook;
    static Action<float, bool>? s_tickHook;
    static Func<float, bool, bool>? s_postCameraTickHook;
    static Func<string>? s_playtestStatusProvider;

    public static bool IsNativeRegistered => Native.IsRegistered;
    public static string PrimaryActorGroup { get; set; } = "Player";
    public static string SecondaryActorGroup { get; set; } = "Companion";
    public static string DefaultSaveSubdir { get; set; } = "Default";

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

    internal static void InvokeReady() =>
        s_readyHook?.Invoke();

    internal static void InvokeReset() =>
        s_resetHook?.Invoke();

    internal static bool InvokePostCameraTick(float deltaTime, bool paused) =>
        s_postCameraTickHook != null && s_postCameraTickHook(deltaTime, paused);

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
}
