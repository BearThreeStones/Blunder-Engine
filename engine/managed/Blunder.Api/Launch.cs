namespace Blunder;

/// <summary>
/// Godot Launch autoload. Logos UI is the January Slint shell; this only
/// records that launch started.
/// </summary>
public static class Launch
{
    public static bool Shown { get; private set; }

    public static void ShowLogos() => Shown = true;

    public static void Reset() => Shown = false;
}
