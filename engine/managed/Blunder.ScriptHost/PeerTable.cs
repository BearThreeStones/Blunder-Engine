using System.Runtime.InteropServices;

namespace Blunder.ScriptHost;

/// <summary>
/// Maps native <c>(ObjectId, BehaviourId)</c> pairs to managed
/// <see cref="GCHandle"/> peers. Keyed by both IDs because
/// <c>Object::m_next_behaviour_id</c> starts at 1 per object.
/// </summary>
internal static class PeerTable
{
    static readonly Dictionary<(ulong ObjectId, ulong BehaviourId), GCHandle> Handles = new();

    public static void Register(ulong objectId, ulong behaviourId, GCHandle handle)
    {
        var key = (objectId, behaviourId);
        if (Handles.TryGetValue(key, out GCHandle existing) && existing.IsAllocated)
        {
            existing.Free();
        }

        Handles[key] = handle;
    }

    public static bool TryGet(ulong objectId, ulong behaviourId, out GCHandle handle) =>
        Handles.TryGetValue((objectId, behaviourId), out handle);

    public static bool TryDetachHandle(ulong objectId, ulong behaviourId, out GCHandle handle) =>
        Handles.Remove((objectId, behaviourId), out handle);

    public static void Remove(ulong objectId, ulong behaviourId)
    {
        if (Handles.Remove((objectId, behaviourId), out GCHandle handle))
        {
            if (Native.IsRegistered)
            {
                Native.blunder_object_set_behaviour_peer(objectId, behaviourId, IntPtr.Zero);
            }

            if (handle.IsAllocated)
            {
                handle.Free();
            }
        }
    }

    /// <summary>
    /// Detaches every native <c>script_peer</c> pointer (which also resets
    /// <c>ready_invoked</c> natively), frees all managed <see cref="GCHandle"/>
    /// roots, and clears the table. Must run before <c>alc.Unload()</c>.
    /// </summary>
    public static void ClearAndDetachNativePeers()
    {
        if (Handles.Count == 0)
        {
            return;
        }

        var snapshot = new List<((ulong ObjectId, ulong BehaviourId) Key, GCHandle Handle)>(
            Handles.Count);
        foreach (var kv in Handles)
        {
            snapshot.Add((kv.Key, kv.Value));
        }

        Handles.Clear();

        foreach (var entry in snapshot)
        {
            if (Native.IsRegistered)
            {
                Native.blunder_object_set_behaviour_peer(
                    entry.Key.ObjectId, entry.Key.BehaviourId, IntPtr.Zero);
            }

            try
            {
                if (entry.Handle.IsAllocated && entry.Handle.Target is Behaviour behaviour)
                {
                    behaviour.Object?.UnregisterBehaviour(behaviour);
                    behaviour.InvokeDestroyOnce();
                }
            }
            finally
            {
                if (entry.Handle.IsAllocated)
                {
                    entry.Handle.Free();
                }
            }
        }
    }

    public static void Clear()
    {
        foreach (GCHandle handle in Handles.Values)
        {
            if (handle.IsAllocated)
            {
                handle.Free();
            }
        }

        Handles.Clear();
    }
}
