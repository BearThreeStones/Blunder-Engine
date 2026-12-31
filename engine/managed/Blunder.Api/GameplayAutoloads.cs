namespace Blunder;

/// <summary>
/// Ticks the 11 Godot autoload responsibilities from C#. Signal work stays
/// <see cref="Message.Send"/> 1:1.
/// </summary>
public static class GameplayAutoloads
{
    static bool s_ready;
    static bool s_haveFrameId;
    static ulong s_lastFrameId;
    static bool s_inTick;
    static bool s_wasActiveSession;

    public static void Ready()
    {
        if (s_ready)
        {
            return;
        }

        GameSettings.Load();
        GameplayHost.InvokeReady();
        Assignment.MarkSceneSnowVisuals();
        s_ready = true;
        // Do not ConsumePendingContinue here: Continue writes the marker after Ready.
        // Persist.ProcessShellMarkers() runs from Tick when the HUD Continue/Save fires.
    }

    public static void Tick(float deltaTime, bool paused = false)
    {
        // Guard against re-entrant or duplicate calls within the same engine
        // frame (e.g. Behaviour.Tick + host tickGameplay), using the engine's
        // monotonic input frame ID instead of a wall-clock heuristic.
        if (s_inTick)
        {
            return;
        }

        if (Native.IsRegistered &&
            Native.blunder_gameplay_input_get_frame_id(out ulong frameId) == Native.Ok &&
            frameId != 0)
        {
            if (s_haveFrameId && frameId == s_lastFrameId)
            {
                return;
            }

            s_haveFrameId = true;
            s_lastFrameId = frameId;
        }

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
        GameplayHost.InvokeTickStage(GameplayTickStage.PreInput, deltaTime, paused);
        if (Native.IsRegistered)
        {
            PlaytestReadings.PollHotkeys();
        }
        InputController.SyncSettingsFromNative();
        InputController.SampleFrame();
        InputController.TickPan(deltaTime);
        GameplayHost.InvokeTickStage(GameplayTickStage.PreSimulation, deltaTime, paused);
        LeashSim.SyncFromSceneComponent();
        if (!paused)
        {
            if (!s_wasActiveSession)
            {
                s_wasActiveSession = true;
                // Clear any visual-only wrap created on the title backdrop
                // before the first active tick computes tether forces.
                LeashSim.ResetTopology();
            }

            WalkMotion.Tick(deltaTime);
            LeashSim.Tick(deltaTime);
        }
        else if (Native.IsRegistered &&
                 Native.blunder_shell_get_screen(out int screen) == Native.Ok &&
                 screen == 0)
        {
            if (s_wasActiveSession)
            {
                s_wasActiveSession = false;
                LeashSim.ResetTopology();
            }

            // Keep the visual leash ribbon live on the 3D title backdrop
            // without running gameplay tether forces.
            LeashSim.UpdateRibbonVisualOnly();
        }
        GameplayHost.InvokeTickStage(GameplayTickStage.Simulation, deltaTime, paused);
        CameraRig.Tick(deltaTime, paused);
        GameplayHost.InvokeTickStage(GameplayTickStage.Camera, deltaTime, paused);
        bool worldDirty = false;
        try
        {
            worldDirty = GameplayHost.InvokePostCameraTick(deltaTime, paused);
        }
        catch (Exception ex)
        {
            if (Native.IsRegistered)
            {
                Debug.LogErrorCaptured(ex.ToString(), ex.StackTrace);
            }
        }
        GameplayHost.InvokeTickStage(GameplayTickStage.PostCamera, deltaTime, paused);
        Topple.Tick(deltaTime);
        Wiggle.Tick(deltaTime);
        if (worldDirty || WorldContent.SyncFromNativeToGameStatus())
        {
            Persist.RequestAutoSave();
        }
        Persist.ProcessShellMarkers();
        Persist.Tick(deltaTime);
        GameplayHost.InvokeTickStage(GameplayTickStage.Late, deltaTime, paused);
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

        string status = GameplayHost.GetPlaytestStatus() ?? "fsm idle loco 0 msg none";
        string note =
            status +
            " L" + LeashSim.PathLength.ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) +
            " game " + GameStatus.Current +
            " save " + (GameSettings.AutoSave ? "1" : "0") +
            " next " + Persist.SecondsUntilAutoSave.ToString(
                "0.0", System.Globalization.CultureInfo.InvariantCulture);
        Native.blunder_log(Debug.SeverityLog, "PT " + note, null);
    }

    /// <summary>
    /// Releases every managed delegate, sink, handle registry, and autoload
    /// flag that can pin a collectible game AssemblyLoadContext. Leaves
    /// <see cref="Native.IsRegistered"/> intact for subsequent hot reload.
    /// </summary>
    public static void ResetForReload()
    {
        s_ready = false;
        s_haveFrameId = false;
        s_lastFrameId = 0;
        s_inTick = false;
        s_wasActiveSession = false;
        LeashSim.ClearFixedAnchor();
        LeashSim.ResetTopology();
        PlaytestReadings.Reset();
        GameplayHost.InvokeReset();

        GameplayHost.ClearAllHooks();
        GameplayHost.PrimaryActorGroup = "Player";
        GameplayHost.SecondaryActorGroup = "Companion";
        GameplayHost.DefaultSaveSubdir = "Default";
        Topple.Clear();
        Wiggle.Clear();
        Persist.ClearRegistrations();
        Audio.SetBusVolumeSinkForTests(null);
        WorldContent.SetTestSinks(null, null);
        PlayShell.SetHook(null);
        PlayShell.ResetManagedRequestsForTests();
        ObjectHandle.ClearRegistry();
        Message.InvalidateCache();
    }

    public static void ResetForTests()
    {
        s_ready = false;
        s_haveFrameId = false;
        s_lastFrameId = 0;
        s_inTick = false;
        s_wasActiveSession = false;
        LeashSim.ClearFixedAnchor();
        LeashSim.ResetTopology();
        PlaytestReadings.Reset();
        GameplayHost.InvokeReset();
        Topple.Clear();
        Wiggle.Clear();
        Persist.ClearRegistrations();
        GameStatus.ResetItems();
        GameStatus.SetState(GameState.Gameplay);
        GameSettings.SettingsDirectory = null;
        GameSettings.Reset();
        Audio.SetBusVolumeSinkForTests(null);
        WorldContent.SetTestSinks(null, null);
        InputController.BypassControls = false;
        InputController.ResetMovementInput();
        PlayShell.ResetManagedRequestsForTests();
        Message.InvalidateCache();
    }
}
