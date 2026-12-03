namespace Blunder;

/// <summary>Godot WiggleManager: ticks registered wiggle anims.</summary>
public static class Wiggle
{
    static readonly List<Action<float>> s_ticks = [];

    public static int Count => s_ticks.Count;

    public static void Register(Action<float> tick)
    {
        if (tick != null && !s_ticks.Contains(tick))
        {
            s_ticks.Add(tick);
        }
    }

    public static void Unregister(Action<float> tick) => s_ticks.Remove(tick);

    public static void Clear() => s_ticks.Clear();

    public static void Tick(float deltaTime)
    {
        for (int i = s_ticks.Count - 1; i >= 0; --i)
        {
            s_ticks[i](deltaTime);
        }
    }
}
