namespace Blunder;

/// <summary>
/// Ticks the 11 Godot autoload responsibilities from C#. Signal work stays
/// <see cref="Message.Send"/> 1:1 via <see cref="GameMessages"/>.
/// </summary>
public static class GameplayAutoloads
{
    static bool s_ready;

    public static void Ready()
    {
        if (s_ready)
        {
            return;
        }

        s_ready = true;
        Launch.ShowLogos();
        GameContext.Bind();
        Assignment.MarkSceneSnowVisuals();
        Persist.Register(
            () =>
            {
                Dictionary<string, object> state = GameStatus.SaveState();
                return "GameStatus gate_opened=" + ((bool)state["gate_opened"] ? "1" : "0");
            },
            line =>
            {
                if (line.StartsWith("GameStatus ", StringComparison.Ordinal))
                {
                    GameStatus.LoadState(
                        line.Contains("gate_opened=1", StringComparison.Ordinal), null);
                }
            });
    }

    public static void Tick(float deltaTime)
    {
        Ready();
        InputController.SampleFrame();
        Topple.Tick(deltaTime);
        Wiggle.Tick(deltaTime);
        Persist.Tick(deltaTime);
    }

    public static void ResetForTests()
    {
        s_ready = false;
        Launch.Reset();
        GameContext.Clear();
        Topple.Clear();
        Wiggle.Clear();
        Persist.ClearRegistrations();
        GameStatus.ResetItems();
        GameStatus.SetState(GameState.Gameplay);
        GameSettings.Reset();
        InputController.BypassControls = false;
        InputController.ResetMovementInput();
    }
}
