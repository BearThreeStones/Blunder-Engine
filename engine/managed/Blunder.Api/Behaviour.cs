namespace Blunder;

/// <summary>
/// Unity-style gameplay script attached to a host <see cref="ObjectHandle"/>.
/// Not an Object subclass and not an ECS Component.
/// </summary>
public abstract class Behaviour
{
    bool _destroyed;

    public ObjectHandle Object { get; internal set; } = null!;

    /// <summary>Stable native BehaviourId (not a list index).</summary>
    public ulong BehaviourId { get; internal set; }

    public virtual void Ready() { }

    public virtual void Tick(float deltaTime) { }

    public virtual void OnMessage(MessageId id, ReadOnlySpan<MessageArg> args) { }

    public virtual void OnDestroy() { }

    internal void InvokeDestroyOnce()
    {
        if (_destroyed)
        {
            return;
        }

        _destroyed = true;
        try
        {
            OnDestroy();
        }
        catch (Exception ex)
        {
            Debug.LogErrorCaptured(ex.ToString(), ex.StackTrace);
        }
    }
}
