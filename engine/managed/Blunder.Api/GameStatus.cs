namespace Blunder;

/// <summary>Interactable identifiers preserved for source and binary compatibility.</summary>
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

public enum GameState
{
    MainMenu = 0,
    Loading = 1,
    Intro = 2,
    Gameplay = 3,
    Ending = 4,
    Credits = 5,
}

public enum ItemState
{
    None = -1,
    Held = 1,
    Placed = 2,
}

/// <summary>Godot GameStatus autoload. Persist group name is <see cref="PersistGroup"/>.</summary>
public static class GameStatus
{
    public const string PersistGroup = "Persist";

    /// <summary>The 4 snowman collectibles tracked in Godot's GameStatus.items_status.</summary>
    public static readonly InteractableId[] SnowmanItemIds =
    [
        InteractableId.Branch,
        InteractableId.TennisBall,
        InteractableId.Shovel,
        InteractableId.TrafficCone,
    ];

    public static GameState Current { get; private set; } = GameState.Gameplay;
    public static GameState Previous { get; private set; } = GameState.Gameplay;
    public static bool GateOpened { get; set; }
    public static bool DebugUi { get; set; }
    public static bool DebugLowStamina { get; set; }
    public static bool DebugLowMood { get; set; }

    static readonly Dictionary<InteractableId, ItemState> s_items = CreateItems();

    public static bool AllowsGameplayInput =>
        Current is GameState.Gameplay or GameState.Intro;

    public static bool ReadyForEnding => AllItemsPlaced();

    public static bool AllItemsFound
    {
        get
        {
            foreach (InteractableId id in SnowmanItemIds)
            {
                if (!s_items.TryGetValue(id, out ItemState state) || state == ItemState.None)
                {
                    return false;
                }
            }

            return true;
        }
    }

    public static IReadOnlyDictionary<InteractableId, ItemState> Items => s_items;

    public static void SetState(GameState next)
    {
        if (next == Current)
        {
            return;
        }

        Previous = Current;
        Current = next;
    }

    public static ItemState GetItem(InteractableId id) =>
        s_items.TryGetValue(id, out ItemState state) ? state : ItemState.None;

    public static void SetItemState(InteractableId id, ItemState state) => s_items[id] = state;

    public static void PickedUpItem(InteractableId id) => s_items[id] = ItemState.Held;

    public static void PlacedItem(InteractableId id) => s_items[id] = ItemState.Placed;

    public static bool AllItemsPlaced()
    {
        foreach (InteractableId id in SnowmanItemIds)
        {
            if (!s_items.TryGetValue(id, out ItemState state) || state != ItemState.Placed)
            {
                return false;
            }
        }

        return true;
    }

    public static Dictionary<string, object> SaveState() =>
        new()
        {
            ["node"] = "GameStatus",
            ["gate_opened"] = GateOpened,
            ["items_status"] = new Dictionary<string, int>
            {
                [nameof(InteractableId.Branch)] = (int)GetItem(InteractableId.Branch),
                [nameof(InteractableId.TennisBall)] = (int)GetItem(InteractableId.TennisBall),
                [nameof(InteractableId.Shovel)] = (int)GetItem(InteractableId.Shovel),
                [nameof(InteractableId.TrafficCone)] = (int)GetItem(InteractableId.TrafficCone),
            },
        };

    public static void LoadState(bool gateOpened, IReadOnlyDictionary<string, int>? items)
    {
        GateOpened = gateOpened;
        if (items == null)
        {
            return;
        }

        TryLoadItem(items, nameof(InteractableId.Branch), InteractableId.Branch);
        TryLoadItem(items, nameof(InteractableId.TennisBall), InteractableId.TennisBall);
        TryLoadItem(items, nameof(InteractableId.Shovel), InteractableId.Shovel);
        TryLoadItem(items, nameof(InteractableId.TrafficCone), InteractableId.TrafficCone);
    }

    public static void ResetItems()
    {
        s_items.Clear();
        foreach (InteractableId id in SnowmanItemIds)
        {
            s_items[id] = ItemState.None;
        }

        GateOpened = false;
    }

    static Dictionary<InteractableId, ItemState> CreateItems()
    {
        Dictionary<InteractableId, ItemState> items = new();
        foreach (InteractableId id in SnowmanItemIds)
        {
            items[id] = ItemState.None;
        }

        return items;
    }

    static void TryLoadItem(
        IReadOnlyDictionary<string, int> items, string key, InteractableId id)
    {
        if (items.TryGetValue(key, out int value))
        {
            s_items[id] = value switch
            {
                (int)ItemState.Held => ItemState.Held,
                (int)ItemState.Placed => ItemState.Placed,
                _ => ItemState.None,
            };
        }
    }
}
