namespace Blunder;

/// <summary>
/// Message names covering Godot SignalBus jobs without a SignalBus type.
/// November contract: <see cref="Message.Send"/> is 1:1. Dog sends
/// <see cref="PindaWalk"/> / <see cref="PindaIdle"/>. Kid handles OnMessage.
/// Never Find("Pinda"). No PlayerContext.
/// </summary>
public static class GameMessages
{
    public const string PindaWalk = "PindaWalk";
    public const string PindaIdle = "PindaIdle";
    public const string PindaTrippingHazard = "PindaTrippingHazard";
    public const string CameraMagnetEnter = "ChocomelEnteredCameraMagnetZone";
    public const string CameraMagnetExit = "ChocomelExitedCameraMagnetZone";
    public const string CreditsNextSlide = "CreditsNextSlide";
    public const string TriggerAutoSave = "TriggerAutoSave";
}
