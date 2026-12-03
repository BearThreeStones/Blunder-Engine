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

    public static void Tick(float deltaTime, bool paused = false)
    {
        Ready();
        InputController.SampleFrame();
        if (!paused)
        {
            WalkMotion.Tick(deltaTime);
            LeashSim.Tick(deltaTime);
        }
        CameraRig.Tick(deltaTime, paused);
        WorldParade.Tick(deltaTime, paused);
        Topple.Tick(deltaTime);
        Wiggle.Tick(deltaTime);
        Persist.Tick(deltaTime);
        PublishPlaytestNote();
    }

    static void PublishPlaytestNote()
    {
        if (!Native.IsRegistered)
        {
            return;
        }

        string note =
            "fsm " + PindaGameplay.LatestState +
            " loco " + PindaGameplay.LatestLoco.ToString(System.Globalization.CultureInfo.InvariantCulture) +
            " msg " + PindaGameplay.LatestMessage +
            " L" + LeashSim.PathLength.ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) +
            " game " + GameStatus.Current +
            " save " + (GameSettings.AutoSave ? "1" : "0") +
            " next " + Persist.SecondsUntilAutoSave.ToString(
                "0.0", System.Globalization.CultureInfo.InvariantCulture);
        Native.blunder_log(Debug.SeverityLog, "PT " + note, null);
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
