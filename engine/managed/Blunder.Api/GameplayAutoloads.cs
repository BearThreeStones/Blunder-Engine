namespace Blunder;

/// <summary>
/// Generic engine gameplay autoload coordinator. Runs settings reload, input
/// sampling, camera rig update, persistence markers/autosave, and ordered
/// <see cref="GameplayTickStage"/> hooks registered by the loaded game assembly.
/// </summary>
public static class GameplayAutoloads
{
    static bool s_ready;
    static bool s_haveFrameId;
    static ulong s_lastFrameId;
    static bool s_inTick;

    public static void Ready()
    {
        if (s_ready)
        {
            return;
        }

        GameSettings.Load();
        GameplayHost.InvokeReady();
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
        InputController.SyncSettingsFromNative();
        InputController.SampleFrame();
        InputController.TickPan(deltaTime);
        GameplayHost.InvokeTickStage(GameplayTickStage.PreSimulation, deltaTime, paused);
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
        if (worldDirty)
        {
            Persist.RequestAutoSave();
        }
        Persist.ProcessShellMarkers();
        Persist.Tick(deltaTime);
        GameplayHost.InvokeTickStage(GameplayTickStage.Late, deltaTime, paused);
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
        GameplayHost.InvokeReset();

        GameplayHost.ClearAllHooks();
        GameplayHost.PrimaryActorGroup = "Player";
        GameplayHost.SecondaryActorGroup = "Companion";
        GameplayHost.DefaultSaveSubdir = "Default";
        InputController.GameplayInputPredicate = null;
        Persist.ClearRegistrations();
        Localization.Reset();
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
        GameplayHost.InvokeReset();
        Persist.ClearRegistrations();
        GameSettings.SettingsDirectory = null;
        GameSettings.Reset();
        Localization.Reset();
        Audio.SetBusVolumeSinkForTests(null);
        WorldContent.SetTestSinks(null, null);
        InputController.BypassControls = false;
        InputController.GameplayInputPredicate = null;
        InputController.ResetMovementInput();
        PlayShell.ResetManagedRequestsForTests();
        Message.InvalidateCache();
    }
}
