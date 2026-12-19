namespace Blunder;

/// <summary>
/// Ticks the 11 Godot autoload responsibilities from C#. Signal work stays
/// <see cref="Message.Send"/> 1:1 via <see cref="GameMessages"/>.
/// </summary>
public static class GameplayAutoloads
{
    static bool s_ready;
    static long s_lastTickTimestamp;
    static bool s_inTick;

    public static void Ready()
    {
        if (s_ready)
        {
            return;
        }

        s_ready = true;
        Launch.ShowLogos();
        GameSettings.Load();
        GameContext.Bind();
        Assignment.MarkSceneSnowVisuals();
        // Do not ConsumePendingContinue here: Continue writes the marker after Ready.
        // Persist.ProcessShellMarkers() runs from Tick when the HUD Continue/Save fires.
    }

    public static void Tick(float deltaTime, bool paused = false)
    {
        // Guard against re-entrant or duplicate calls within the same engine
        // frame (e.g. Behaviour.Tick + host tickGameplay), which would double
        // mouse deltas and drop one-frame ActionPressed edges.
        if (s_inTick)
        {
            return;
        }

        long now = System.Diagnostics.Stopwatch.GetTimestamp();
        if (s_lastTickTimestamp != 0 && deltaTime > 0f)
        {
            double elapsedMs = (now - s_lastTickTimestamp) * 1000.0 / System.Diagnostics.Stopwatch.Frequency;
            if (elapsedMs < 1.5)
            {
                return;
            }
        }

        s_lastTickTimestamp = now;
        s_inTick = true;
        try
        {
            TickCore(deltaTime, paused);
        }
        finally
        {
            s_inTick = false;
        }
    }

    static void TickCore(float deltaTime, bool paused)
    {
        Ready();
        GameSettings.SyncPendingReload();
        if (Native.IsRegistered)
        {
            PlaytestReadings.PollHotkeys();
        }
        InputController.SampleFrame();
        InputController.TickPan(deltaTime);
        if (!paused)
        {
            WalkMotion.Tick(deltaTime);
            LeashSim.Tick(deltaTime);
        }
        CameraRig.Tick(deltaTime, paused);
        WorldParade.Tick(deltaTime, paused);
        Topple.Tick(deltaTime);
        Wiggle.Tick(deltaTime);
        if (WorldParade.ConsumeStatusDirty() || WorldContent.SyncFromNativeToGameStatus())
        {
            Persist.RequestAutoSave();
        }
        Persist.ProcessShellMarkers();
        Persist.Tick(deltaTime);
        PublishPlaytestNote(deltaTime);
    }

    static void PublishPlaytestNote(float deltaTime)
    {
        if (!Native.IsRegistered)
        {
            return;
        }

        string readings = PlaytestReadings.Sample(deltaTime);
        Native.blunder_log(Debug.SeverityLog, "PN " + readings, null);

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
        s_lastTickTimestamp = 0;
        s_inTick = false;
        PlaytestReadings.Reset();
        Launch.Reset();
        GameContext.Clear();
        Topple.Clear();
        Wiggle.Clear();
        Persist.ClearRegistrations();
        GameStatus.ResetItems();
        GameStatus.SetState(GameState.Gameplay);
        GameSettings.SettingsDirectory = null;
        GameSettings.Reset();
        Audio.SetBusVolumeSinkForTests(null);
        InputController.BypassControls = false;
        InputController.ResetMovementInput();
    }
}
