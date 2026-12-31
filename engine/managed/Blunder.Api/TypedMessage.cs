using System.Runtime.CompilerServices;

namespace Blunder;

/// <summary>
/// Base class for typed, lazily-registered message identifiers backed by native
/// <see cref="MessageId"/>. Constructing a typed message does not touch native
/// code; registration happens on first use and refreshes automatically when
/// <see cref="Message.CacheGeneration"/> advances.
/// </summary>
public abstract class TypedMessageBase
{
    uint _cachedId;
    int _cachedGeneration;

    protected TypedMessageBase(string name)
    {
        if (string.IsNullOrWhiteSpace(name))
        {
            throw new ArgumentException("Message name must be non-empty.", nameof(name));
        }

        Name = name;
    }

    public string Name { get; }

    public MessageId Id
    {
        get
        {
            int gen = Message.CacheGeneration;
            uint id = Volatile.Read(ref _cachedId);
            if (id != 0 && Volatile.Read(ref _cachedGeneration) == gen)
            {
                return new MessageId(id);
            }

            MessageId registered = Message.Register(Name);
            Volatile.Write(ref _cachedId, registered.Value);
            Volatile.Write(ref _cachedGeneration, gen);
            return registered;
        }
    }

    public bool Matches(MessageId id) => id.Value != 0 && id.Value == Id.Value;

    public static implicit operator MessageId(TypedMessageBase message) => message.Id;

    protected static unsafe int DispatchToGroup(
        string groupName, MessageId id, BlunderMessageArg* args, int argc)
    {
        if (Native.blunder_find_objects_in_group(groupName, out ulong[] ids) != Native.Ok ||
            ids.Length == 0)
        {
            return 0;
        }

        for (int i = 0; i < ids.Length; ++i)
        {
            Message.SendNative(ids[i], id, args, argc);
        }

        return ids.Length;
    }

    protected static unsafe int DispatchBroadcast(
        MessageId id, BlunderMessageArg* args, int argc)
    {
        ulong[] ids = ObjectHandle.SnapshotRegisteredIds();
        for (int i = 0; i < ids.Length; ++i)
        {
            Message.SendNative(ids[i], id, args, argc);
        }

        return ids.Length;
    }

    protected static unsafe int DispatchToMany(
        ReadOnlySpan<ulong> objectIds, MessageId id, BlunderMessageArg* args, int argc)
    {
        for (int i = 0; i < objectIds.Length; ++i)
        {
            Message.SendNative(objectIds[i], id, args, argc);
        }

        return objectIds.Length;
    }

    protected static unsafe int DispatchToMany(
        ReadOnlySpan<ObjectHandle> targets, MessageId id, BlunderMessageArg* args, int argc)
    {
        int count = 0;
        for (int i = 0; i < targets.Length; ++i)
        {
            ObjectHandle? target = targets[i];
            if (target == null)
            {
                continue;
            }

            Message.SendNative(target.Id, id, args, argc);
            ++count;
        }

        return count;
    }

    public override string ToString() => Name;
}

internal static class MessageArgCodec<T>
{
    static readonly bool s_supported =
        typeof(T) == typeof(bool) ||
        typeof(T) == typeof(int) ||
        typeof(T) == typeof(long) ||
        typeof(T) == typeof(float) ||
        typeof(T) == typeof(ulong) ||
        typeof(T) == typeof(ObjectHandle) ||
        typeof(T) == typeof(MessageArg);

    public static void EnsureSupported()
    {
        if (!s_supported)
        {
            throw new NotSupportedException(
                $"TypedMessage payload type '{typeof(T).FullName}' is not supported. " +
                "Supported types: bool, int, long, float, ulong, ObjectHandle, MessageArg.");
        }
    }

    [MethodImpl(MethodImplOptions.AggressiveInlining)]
    public static MessageArg Encode(T value)
    {
        if (typeof(T) == typeof(bool))
        {
            return MessageArg.FromBool(Unsafe.As<T, bool>(ref value));
        }

        if (typeof(T) == typeof(int))
        {
            return MessageArg.FromInt(Unsafe.As<T, int>(ref value));
        }

        if (typeof(T) == typeof(long))
        {
            return MessageArg.FromInt(Unsafe.As<T, long>(ref value));
        }

        if (typeof(T) == typeof(float))
        {
            return MessageArg.FromFloat(Unsafe.As<T, float>(ref value));
        }

        if (typeof(T) == typeof(ulong))
        {
            return MessageArg.FromObjectId(Unsafe.As<T, ulong>(ref value));
        }

        if (typeof(T) == typeof(ObjectHandle))
        {
            ObjectHandle? handle = Unsafe.As<T, ObjectHandle?>(ref value);
            return handle == null ? default : MessageArg.FromObjectId(handle.Id);
        }

        if (typeof(T) == typeof(MessageArg))
        {
            return Unsafe.As<T, MessageArg>(ref value);
        }

        throw new NotSupportedException(
            $"TypedMessage payload type '{typeof(T).FullName}' is not supported.");
    }

    [MethodImpl(MethodImplOptions.AggressiveInlining)]
    public static bool TryDecode(in MessageArg arg, out T value)
    {
        if (typeof(T) == typeof(bool))
        {
            if (arg.Kind == MessageArgKind.Bool)
            {
                bool v = arg.BoolValue;
                value = Unsafe.As<bool, T>(ref v);
                return true;
            }

            value = default!;
            return false;
        }

        if (typeof(T) == typeof(int))
        {
            if (arg.Kind == MessageArgKind.Int &&
                arg.IntValue >= int.MinValue &&
                arg.IntValue <= int.MaxValue)
            {
                int v = (int)arg.IntValue;
                value = Unsafe.As<int, T>(ref v);
                return true;
            }

            value = default!;
            return false;
        }

        if (typeof(T) == typeof(long))
        {
            if (arg.Kind == MessageArgKind.Int)
            {
                long v = arg.IntValue;
                value = Unsafe.As<long, T>(ref v);
                return true;
            }

            value = default!;
            return false;
        }

        if (typeof(T) == typeof(float))
        {
            if (arg.Kind == MessageArgKind.Float)
            {
                float v = arg.FloatValue;
                value = Unsafe.As<float, T>(ref v);
                return true;
            }

            value = default!;
            return false;
        }

        if (typeof(T) == typeof(ulong))
        {
            if (arg.Kind == MessageArgKind.ObjectId)
            {
                ulong v = arg.ObjectIdValue;
                value = Unsafe.As<ulong, T>(ref v);
                return true;
            }

            value = default!;
            return false;
        }

        if (typeof(T) == typeof(ObjectHandle))
        {
            if (arg.Kind == MessageArgKind.Nil)
            {
                ObjectHandle? v = null;
                value = Unsafe.As<ObjectHandle?, T>(ref v);
                return true;
            }

            if (arg.Kind == MessageArgKind.ObjectId)
            {
                ObjectHandle? v = arg.ObjectIdValue == 0
                    ? null
                    : ObjectHandle.GetOrCreate(arg.ObjectIdValue);
                value = Unsafe.As<ObjectHandle?, T>(ref v);
                return true;
            }

            value = default!;
            return false;
        }

        if (typeof(T) == typeof(MessageArg))
        {
            MessageArg v = arg;
            value = Unsafe.As<MessageArg, T>(ref v);
            return true;
        }

        value = default!;
        return false;
    }
}

public sealed class TypedMessage : TypedMessageBase
{
    public TypedMessage(string name) : base(name) { }

    public unsafe void Send(ulong objectId) => Message.SendNative(objectId, Id, null, 0);

    public void Send(ObjectHandle target)
    {
        ArgumentNullException.ThrowIfNull(target);
        Send(target.Id);
    }

    public unsafe int SendToGroup(string groupName) => DispatchToGroup(groupName, Id, null, 0);

    public unsafe int SendToMany(ReadOnlySpan<ulong> objectIds) =>
        DispatchToMany(objectIds, Id, null, 0);

    public unsafe int SendToMany(ReadOnlySpan<ObjectHandle> targets) =>
        DispatchToMany(targets, Id, null, 0);

    public unsafe int Broadcast() => DispatchBroadcast(Id, null, 0);

    public bool TryMatch(MessageId id, ReadOnlySpan<MessageArg> args) =>
        Matches(id) && args.Length == 0;
}

public sealed class TypedMessage<T1> : TypedMessageBase
{
    public TypedMessage(string name) : base(name)
    {
        MessageArgCodec<T1>.EnsureSupported();
    }

    public unsafe void Send(ulong objectId, T1 arg1)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[1];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        Message.SendNative(objectId, Id, buffer, 1);
    }

    public void Send(ObjectHandle target, T1 arg1)
    {
        ArgumentNullException.ThrowIfNull(target);
        Send(target.Id, arg1);
    }

    public unsafe int SendToGroup(string groupName, T1 arg1)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[1];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        return DispatchToGroup(groupName, Id, buffer, 1);
    }

    public unsafe int SendToMany(ReadOnlySpan<ulong> objectIds, T1 arg1)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[1];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        return DispatchToMany(objectIds, Id, buffer, 1);
    }

    public unsafe int SendToMany(ReadOnlySpan<ObjectHandle> targets, T1 arg1)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[1];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        return DispatchToMany(targets, Id, buffer, 1);
    }

    public unsafe int Broadcast(T1 arg1)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[1];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        return DispatchBroadcast(Id, buffer, 1);
    }

    public bool TryMatch(MessageId id, ReadOnlySpan<MessageArg> args, out T1 arg1)
    {
        if (Matches(id) &&
            args.Length == 1 &&
            MessageArgCodec<T1>.TryDecode(in args[0], out arg1))
        {
            return true;
        }

        arg1 = default!;
        return false;
    }
}

public sealed class TypedMessage<T1, T2> : TypedMessageBase
{
    public TypedMessage(string name) : base(name)
    {
        MessageArgCodec<T1>.EnsureSupported();
        MessageArgCodec<T2>.EnsureSupported();
    }

    public unsafe void Send(ulong objectId, T1 arg1, T2 arg2)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[2];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        Message.SendNative(objectId, Id, buffer, 2);
    }

    public void Send(ObjectHandle target, T1 arg1, T2 arg2)
    {
        ArgumentNullException.ThrowIfNull(target);
        Send(target.Id, arg1, arg2);
    }

    public unsafe int SendToGroup(string groupName, T1 arg1, T2 arg2)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[2];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        return DispatchToGroup(groupName, Id, buffer, 2);
    }

    public unsafe int SendToMany(ReadOnlySpan<ulong> objectIds, T1 arg1, T2 arg2)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[2];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        return DispatchToMany(objectIds, Id, buffer, 2);
    }

    public unsafe int SendToMany(ReadOnlySpan<ObjectHandle> targets, T1 arg1, T2 arg2)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[2];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        return DispatchToMany(targets, Id, buffer, 2);
    }

    public unsafe int Broadcast(T1 arg1, T2 arg2)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[2];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        return DispatchBroadcast(Id, buffer, 2);
    }

    public bool TryMatch(
        MessageId id, ReadOnlySpan<MessageArg> args, out T1 arg1, out T2 arg2)
    {
        if (Matches(id) &&
            args.Length == 2 &&
            MessageArgCodec<T1>.TryDecode(in args[0], out arg1) &&
            MessageArgCodec<T2>.TryDecode(in args[1], out arg2))
        {
            return true;
        }

        arg1 = default!;
        arg2 = default!;
        return false;
    }
}

public sealed class TypedMessage<T1, T2, T3> : TypedMessageBase
{
    public TypedMessage(string name) : base(name)
    {
        MessageArgCodec<T1>.EnsureSupported();
        MessageArgCodec<T2>.EnsureSupported();
        MessageArgCodec<T3>.EnsureSupported();
    }

    public unsafe void Send(ulong objectId, T1 arg1, T2 arg2, T3 arg3)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[3];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        buffer[2] = MessageArgCodec<T3>.Encode(arg3).ToNative();
        Message.SendNative(objectId, Id, buffer, 3);
    }

    public void Send(ObjectHandle target, T1 arg1, T2 arg2, T3 arg3)
    {
        ArgumentNullException.ThrowIfNull(target);
        Send(target.Id, arg1, arg2, arg3);
    }

    public unsafe int SendToGroup(string groupName, T1 arg1, T2 arg2, T3 arg3)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[3];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        buffer[2] = MessageArgCodec<T3>.Encode(arg3).ToNative();
        return DispatchToGroup(groupName, Id, buffer, 3);
    }

    public unsafe int SendToMany(ReadOnlySpan<ulong> objectIds, T1 arg1, T2 arg2, T3 arg3)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[3];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        buffer[2] = MessageArgCodec<T3>.Encode(arg3).ToNative();
        return DispatchToMany(objectIds, Id, buffer, 3);
    }

    public unsafe int SendToMany(ReadOnlySpan<ObjectHandle> targets, T1 arg1, T2 arg2, T3 arg3)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[3];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        buffer[2] = MessageArgCodec<T3>.Encode(arg3).ToNative();
        return DispatchToMany(targets, Id, buffer, 3);
    }

    public unsafe int Broadcast(T1 arg1, T2 arg2, T3 arg3)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[3];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        buffer[2] = MessageArgCodec<T3>.Encode(arg3).ToNative();
        return DispatchBroadcast(Id, buffer, 3);
    }

    public bool TryMatch(
        MessageId id, ReadOnlySpan<MessageArg> args, out T1 arg1, out T2 arg2, out T3 arg3)
    {
        if (Matches(id) &&
            args.Length == 3 &&
            MessageArgCodec<T1>.TryDecode(in args[0], out arg1) &&
            MessageArgCodec<T2>.TryDecode(in args[1], out arg2) &&
            MessageArgCodec<T3>.TryDecode(in args[2], out arg3))
        {
            return true;
        }

        arg1 = default!;
        arg2 = default!;
        arg3 = default!;
        return false;
    }
}

public sealed class TypedMessage<T1, T2, T3, T4> : TypedMessageBase
{
    public TypedMessage(string name) : base(name)
    {
        MessageArgCodec<T1>.EnsureSupported();
        MessageArgCodec<T2>.EnsureSupported();
        MessageArgCodec<T3>.EnsureSupported();
        MessageArgCodec<T4>.EnsureSupported();
    }

    public unsafe void Send(ulong objectId, T1 arg1, T2 arg2, T3 arg3, T4 arg4)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[4];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        buffer[2] = MessageArgCodec<T3>.Encode(arg3).ToNative();
        buffer[3] = MessageArgCodec<T4>.Encode(arg4).ToNative();
        Message.SendNative(objectId, Id, buffer, 4);
    }

    public void Send(ObjectHandle target, T1 arg1, T2 arg2, T3 arg3, T4 arg4)
    {
        ArgumentNullException.ThrowIfNull(target);
        Send(target.Id, arg1, arg2, arg3, arg4);
    }

    public unsafe int SendToGroup(string groupName, T1 arg1, T2 arg2, T3 arg3, T4 arg4)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[4];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        buffer[2] = MessageArgCodec<T3>.Encode(arg3).ToNative();
        buffer[3] = MessageArgCodec<T4>.Encode(arg4).ToNative();
        return DispatchToGroup(groupName, Id, buffer, 4);
    }

    public unsafe int SendToMany(
        ReadOnlySpan<ulong> objectIds, T1 arg1, T2 arg2, T3 arg3, T4 arg4)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[4];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        buffer[2] = MessageArgCodec<T3>.Encode(arg3).ToNative();
        buffer[3] = MessageArgCodec<T4>.Encode(arg4).ToNative();
        return DispatchToMany(objectIds, Id, buffer, 4);
    }

    public unsafe int SendToMany(
        ReadOnlySpan<ObjectHandle> targets, T1 arg1, T2 arg2, T3 arg3, T4 arg4)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[4];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        buffer[2] = MessageArgCodec<T3>.Encode(arg3).ToNative();
        buffer[3] = MessageArgCodec<T4>.Encode(arg4).ToNative();
        return DispatchToMany(targets, Id, buffer, 4);
    }

    public unsafe int Broadcast(T1 arg1, T2 arg2, T3 arg3, T4 arg4)
    {
        BlunderMessageArg* buffer = stackalloc BlunderMessageArg[4];
        buffer[0] = MessageArgCodec<T1>.Encode(arg1).ToNative();
        buffer[1] = MessageArgCodec<T2>.Encode(arg2).ToNative();
        buffer[2] = MessageArgCodec<T3>.Encode(arg3).ToNative();
        buffer[3] = MessageArgCodec<T4>.Encode(arg4).ToNative();
        return DispatchBroadcast(Id, buffer, 4);
    }

    public bool TryMatch(
        MessageId id,
        ReadOnlySpan<MessageArg> args,
        out T1 arg1,
        out T2 arg2,
        out T3 arg3,
        out T4 arg4)
    {
        if (Matches(id) &&
            args.Length == 4 &&
            MessageArgCodec<T1>.TryDecode(in args[0], out arg1) &&
            MessageArgCodec<T2>.TryDecode(in args[1], out arg2) &&
            MessageArgCodec<T3>.TryDecode(in args[2], out arg3) &&
            MessageArgCodec<T4>.TryDecode(in args[3], out arg4))
        {
            return true;
        }

        arg1 = default!;
        arg2 = default!;
        arg3 = default!;
        arg4 = default!;
        return false;
    }
}
