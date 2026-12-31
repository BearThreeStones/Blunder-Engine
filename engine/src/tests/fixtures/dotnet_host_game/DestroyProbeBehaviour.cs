using Blunder;

namespace DotnetHostGame;

/// <summary>
/// Fixture Behaviour that tracks OnDestroy invocations, verifies Object is
/// still readable during OnDestroy, and optionally triggers a re-entrant
/// Object.Destroy() call to prove single-fire guarantees.
/// </summary>
public sealed class DestroyProbeBehaviour : Behaviour
{
    public static int DestroyCount;
    public static ulong LastObjectId;
    public static ulong LastBehaviourId;
    public static int ObjectReadable;
    public bool ReentrantDestroy;

    public override void OnDestroy()
    {
        ++DestroyCount;
        if (Object != null && Object.Id != 0)
        {
            ObjectReadable = 1;
            LastObjectId = Object.Id;
            LastBehaviourId = BehaviourId;
            if (ReentrantDestroy)
            {
                Object.Destroy();
            }
        }
        else
        {
            ObjectReadable = 0;
        }
    }
}
