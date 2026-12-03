namespace Blunder;

/// <summary>
/// Godot Context autoload: node-ref blackboard. Not PlayerContext.
/// Kid is the Pinda group, never Find("Pinda") (that hits the dog skeleton empty).
/// </summary>
public static class GameContext
{
    public const string ChocomelName = "Chocomel";
    public const string PindaKidName = "PindaKid";
    public const string PindaGroup = "Pinda";

    public static ObjectHandle? Chocomel { get; private set; }
    public static ObjectHandle? Pinda { get; private set; }
    public static ObjectHandle? Camera { get; private set; }
    public static ObjectHandle? Leash { get; private set; }

    public static void Bind()
    {
        Chocomel = ObjectHandle.Find(ChocomelName);
        Pinda = FindPindaKid();
        Camera = ObjectHandle.Find("Camera");
        Leash = ObjectHandle.Find("Leash");
    }

    public static ObjectHandle? FindPindaKid()
    {
        ObjectHandle? named = ObjectHandle.Find(PindaKidName);
        if (named != null && named.IsValid)
        {
            return named;
        }

        ObjectHandle[] kids = ObjectHandle.FindObjectsInGroup(PindaGroup);
        for (int i = 0; i < kids.Length; ++i)
        {
            if (kids[i].IsValid)
            {
                return kids[i];
            }
        }

        return null;
    }

    public static void Clear()
    {
        Chocomel = null;
        Pinda = null;
        Camera = null;
        Leash = null;
    }
}
