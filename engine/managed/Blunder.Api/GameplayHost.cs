namespace Blunder;

/// <summary>
/// Generic entry-point hook allowing a loaded game assembly (e.g. via
/// [ModuleInitializer]) to own the per-frame gameplay tick and playtest
/// status telemetry without coupling Blunder.ScriptHost or Blunder.Api to
/// game-specific types.
/// </summary>
public static class GameplayHost
{
    static Action<float, bool>? s_tickHook;
    static Func<string>? s_playtestStatusProvider;

    public static void SetTickHook(Action<float, bool>? hook) =>
        s_tickHook = hook;

    public static void SetPlaytestStatusProvider(Func<string>? provider) =>
        s_playtestStatusProvider = provider;

    public static string? GetPlaytestStatus() =>
        s_playtestStatusProvider?.Invoke();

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
