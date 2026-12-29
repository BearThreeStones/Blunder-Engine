namespace Blunder;

/// <summary>Godot Constants autoload: interactable ids and terrain.</summary>
public enum InteractableId
{
    PrimaryActor = 0,
    SecondaryActor = 1,
    Snowman = 2,
    Gate = 3,
    Willow = 4,
    ItemGeneric = 10,
    Branch = 11,
    TennisBall = 12,
    Shovel = 13,
    TrafficCone = 14,
    EarMuffs = 15,
}

public enum TerrainState
{
    None = 0,
    Road = 1,
    Snow = 2,
    Ice = 3,
}

public static class GameConstants
{
    public static readonly InteractableId[] ItemIds =
    [
        InteractableId.ItemGeneric,
        InteractableId.Branch,
        InteractableId.TennisBall,
        InteractableId.Shovel,
        InteractableId.TrafficCone,
        InteractableId.EarMuffs,
    ];
}
