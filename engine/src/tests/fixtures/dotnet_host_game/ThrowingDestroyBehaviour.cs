using Blunder;

namespace DotnetHostGame;

/// <summary>
/// Fixture Behaviour that throws from OnDestroy to verify exception isolation
/// and GCHandle cleanup.
/// </summary>
public sealed class ThrowingDestroyBehaviour : Behaviour
{
    public override void OnDestroy()
    {
        throw new InvalidOperationException("throwing destroy");
    }
}
