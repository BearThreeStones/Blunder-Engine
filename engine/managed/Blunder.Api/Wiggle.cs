namespace Blunder;

/// <summary>Godot WiggleManager: ticks registered wiggle animations every frame.</summary>
public static class Wiggle
{
    static readonly List<Action<float>> s_ticks = [];

    public static int Count => s_ticks.Count;
    public static int TotalTicks { get; private set; }

    public static bool IsRegistered(Action<float> tick) =>
        tick != null && s_ticks.Contains(tick);

    public static void Register(Action<float> tick)
    {
        if (tick != null && !s_ticks.Contains(tick))
        {
            s_ticks.Add(tick);
        }
    }

    public static void Unregister(Action<float> tick) => s_ticks.Remove(tick);

    public static void Clear()
    {
        s_ticks.Clear();
        TotalTicks = 0;
    }

    public static void Tick(float deltaTime)
    {
        if (s_ticks.Count == 0)
        {
            return;
        }

        Action<float>[] snapshot = s_ticks.ToArray();
        for (int i = 0; i < snapshot.Length; ++i)
        {
            if (s_ticks.Contains(snapshot[i]))
            {
                snapshot[i](deltaTime);
                ++TotalTicks;
            }
        }
    }
}
