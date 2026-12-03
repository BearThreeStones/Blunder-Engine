namespace Blunder;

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

    public static GameState Current { get; private set; } = GameState.Gameplay;
    public static GameState Previous { get; private set; } = GameState.Gameplay;
    public static bool GateOpened { get; set; }
    public static bool DebugUi { get; set; }
    public static bool DebugLowStamina { get; set; }
    public static bool DebugLowMood { get; set; }

    static readonly Dictionary<InteractableId, ItemState> s_items = CreateItems();

    public static bool AllowsGameplayInput =>
        Current is GameState.Gameplay or GameState.Intro;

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

    public static void PickedUpItem(InteractableId id) => s_items[id] = ItemState.Held;

    public static void PlacedItem(InteractableId id) => s_items[id] = ItemState.Placed;

    public static bool AllItemsPlaced()
    {
        foreach (InteractableId id in GameConstants.ItemIds)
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
        foreach (InteractableId id in GameConstants.ItemIds)
        {
            s_items[id] = ItemState.None;
        }

        GateOpened = false;
    }

    static Dictionary<InteractableId, ItemState> CreateItems()
    {
        Dictionary<InteractableId, ItemState> items = new();
        foreach (InteractableId id in GameConstants.ItemIds)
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
            s_items[id] = (ItemState)value;
        }
    }
}
