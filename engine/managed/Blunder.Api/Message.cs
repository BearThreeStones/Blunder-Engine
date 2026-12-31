namespace Blunder;

public readonly struct MessageId : IEquatable<MessageId>
{
    public uint Value { get; }

    public bool IsValid => Value != 0;

    internal MessageId(uint value) => Value = value;

    public bool Equals(MessageId other) => Value == other.Value;

    public override bool Equals(object? obj) => obj is MessageId other && Equals(other);

    public override int GetHashCode() => (int)Value;

    public static bool operator ==(MessageId left, MessageId right) => left.Value == right.Value;

    public static bool operator !=(MessageId left, MessageId right) => left.Value != right.Value;

    public override string ToString() => $"MessageId({Value})";
}

public static class Message
{
    static int s_cacheGeneration = 1;

    internal static int CacheGeneration => Volatile.Read(ref s_cacheGeneration);

    /// <summary>
    /// Invalidates cached <see cref="MessageId"/> values held by
    /// <see cref="TypedMessageBase"/> instances (e.g. after hot reload or native
    /// runtime re-registration).
    /// </summary>
    public static void InvalidateCache() => Interlocked.Increment(ref s_cacheGeneration);

    public static MessageId Register(string name)
    {
        unsafe
        {
            uint id = 0;
            int rc = Native.blunder_message_register(name, &id);
            if (rc != Native.Ok)
            {
                throw new InvalidOperationException(
                    $"blunder_message_register failed for '{name}' (rc={rc}).");
            }

            return new MessageId(id);
        }
    }

    internal static unsafe void SendNative(
        ulong objectId, MessageId id, BlunderMessageArg* args, int argc)
    {
        int rc = Native.blunder_message_send(objectId, id.Value, args, argc);
        if (rc != Native.Ok)
        {
            throw new InvalidOperationException(
                $"blunder_message_send failed (rc={rc}).");
        }
    }

    public static void Send(ulong objectId, MessageId id, params MessageArg[]? args)
    {
        args ??= [];
        if (args.Length > 4)
        {
            throw new ArgumentException(
                "Message.Send supports at most 4 arguments.", nameof(args));
        }

        unsafe
        {
            if (args.Length == 0)
            {
                SendNative(objectId, id, null, 0);
                return;
            }

            BlunderMessageArg* buffer = stackalloc BlunderMessageArg[args.Length];
            for (int i = 0; i < args.Length; ++i)
            {
                buffer[i] = args[i].ToNative();
            }

            SendNative(objectId, id, buffer, args.Length);
        }
    }
}
