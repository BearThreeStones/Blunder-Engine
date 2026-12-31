using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Runtime.Loader;
using System.Text;
using System.Text.Json;

namespace Blunder.ScriptHost;

/// <summary>
/// UnmanagedCallersOnly entry points resolved by native <c>DotNetHost</c> via hostfxr.
/// </summary>
public static class HostExports
{
    static Assembly? s_gameAssembly;
    static GameAssemblyLoadContext? s_gameAlc;

    /// <summary>
    /// Collectible ALC that loads game assemblies (and companion DLLs in
    /// <c>_baseDir</c>) from memory streams so Windows never locks files on
    /// disk during in-place rebuilds. Forces Blunder.Api and Blunder.ScriptHost
    /// to resolve to ScriptHost's copies so Behaviour type identity and the
    /// registered Native C-ABI table stay unified.
    /// </summary>
    sealed class GameAssemblyLoadContext : AssemblyLoadContext
    {
        readonly string _baseDir;

        public GameAssemblyLoadContext(string baseDir)
            : base(name: "BlunderGameScripts", isCollectible: true)
        {
            _baseDir = baseDir;
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        protected override Assembly? Load(AssemblyName assemblyName)
        {
            if (assemblyName.Name == "Blunder.Api")
            {
                return typeof(Behaviour).Assembly;
            }

            if (assemblyName.Name == "Blunder.ScriptHost")
            {
                return typeof(HostExports).Assembly;
            }

            if (!string.IsNullOrEmpty(_baseDir) && !string.IsNullOrEmpty(assemblyName.Name))
            {
                string candidate = Path.Combine(_baseDir, assemblyName.Name + ".dll");
                if (File.Exists(candidate))
                {
                    return LoadAssemblyFromDiskNoLock(this, candidate);
                }
            }

            return null;
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static Assembly LoadAssemblyFromDiskNoLock(GameAssemblyLoadContext alc, string fullPath)
    {
        byte[] dllBytes = File.ReadAllBytes(fullPath);
        string pdbPath = Path.ChangeExtension(fullPath, ".pdb");
        byte[]? pdbBytes = File.Exists(pdbPath) ? File.ReadAllBytes(pdbPath) : null;
        using MemoryStream dllStream = new(dllBytes);
        using MemoryStream? pdbStream = pdbBytes != null ? new MemoryStream(pdbBytes) : null;
        return alc.LoadFromStream(dllStream, pdbStream);
    }

    /// <summary>
    /// Stores the native C-ABI function-pointer table into Blunder.Api.
    /// Must run before any managed Native / ObjectHandle C-ABI call.
    /// </summary>
    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static unsafe int RegisterNativeAbi(BlunderNativeAbi* abi)
    {
        if (abi == null)
        {
            return Native.Error;
        }

        try
        {
            Native.Register(in *abi);
            return Native.Ok;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"RegisterNativeAbi exception: {ex}");
            return Native.Error;
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void LoadGameAssemblyCore(string fullPath)
    {
        string baseDir = Path.GetDirectoryName(fullPath) ?? "";
        GameAssemblyLoadContext alc = new(baseDir);
        try
        {
            Assembly loaded = LoadAssemblyFromDiskNoLock(alc, fullPath);
            RuntimeHelpers.RunModuleConstructor(loaded.ManifestModule.ModuleHandle);
            s_gameAlc = alc;
            s_gameAssembly = loaded;
        }
        catch
        {
            s_gameAssembly = null;
            s_gameAlc = null;
            alc.Unload();
            throw;
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static WeakReference? UnloadGameAssemblyCore()
    {
        if (s_gameAlc == null && s_gameAssembly == null)
        {
            PeerTable.ClearAndDetachNativePeers();
            ObjectHandle.ClearRegistry();
            GameplayAutoloads.ResetForReload();
            return null;
        }

        PeerTable.ClearAndDetachNativePeers();
        ObjectHandle.ClearRegistry();
        GameplayAutoloads.ResetForReload();

        WeakReference? alcRef = s_gameAlc != null
            ? new WeakReference(s_gameAlc, trackResurrection: true)
            : null;
        s_gameAssembly = null;
        GameAssemblyLoadContext? alc = s_gameAlc;
        s_gameAlc = null;
        alc?.Unload();
        return alcRef;
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static bool UnloadAndCollectGameAssembly()
    {
        WeakReference? alcRef = UnloadGameAssemblyCore();
        if (alcRef != null)
        {
            for (int i = 0; i < 10 && alcRef.IsAlive; ++i)
            {
                GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
                GC.WaitForPendingFinalizers();
            }

            if (alcRef.IsAlive)
            {
                GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
            }
        }

        return alcRef == null || !alcRef.IsAlive;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static unsafe int UnloadGameAssembly(int* outUnloaded)
    {
        try
        {
            bool unloaded = UnloadAndCollectGameAssembly();
            if (outUnloaded != null)
            {
                *outUnloaded = unloaded ? 1 : 0;
            }

            return Native.Ok;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"UnloadGameAssembly exception: {ex}");
            if (outUnloaded != null)
            {
                *outUnloaded = 0;
            }

            return Native.Error;
        }
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static int LoadGameAssembly(IntPtr utf8Path)
    {
        try
        {
            string? path = Utf8ToString(utf8Path);
            if (string.IsNullOrEmpty(path) || !File.Exists(path))
            {
                return Native.Error;
            }

            if (s_gameAlc != null || s_gameAssembly != null)
            {
                _ = UnloadAndCollectGameAssembly();
            }

            string fullPath = Path.GetFullPath(path);
            LoadGameAssemblyCore(fullPath);
            return Native.Ok;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"LoadGameAssembly exception: {ex}");
            return Native.Error;
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static unsafe int AttachBehaviourCore(
        ulong objectId, string typeName, ulong preferredId, ulong* behaviourId)
    {
        Type? type = ResolveBehaviourType(typeName);
        if (type == null)
        {
            Console.Error.WriteLine(
                $"AttachBehaviour: type not found: {typeName}");
            return Native.Error;
        }

        if (!typeof(Behaviour).IsAssignableFrom(type) || type.IsAbstract)
        {
            Console.Error.WriteLine(
                $"AttachBehaviour: not a Behaviour: {type.FullName} " +
                $"(base={type.BaseType?.AssemblyQualifiedName} " +
                $"mvid={type.BaseType?.Assembly.ManifestModule.ModuleVersionId}; " +
                $"expected={typeof(Behaviour).AssemblyQualifiedName} " +
                $"mvid={typeof(Behaviour).Assembly.ManifestModule.ModuleVersionId})");
            return Native.Error;
        }

        ulong id;
        bool mountedExisting = false;
        if (preferredId != 0)
        {
            // Scene restore already created the slot; bind a peer only.
            IntPtr existingPeer =
                Native.blunder_object_get_behaviour_peer(objectId, preferredId);
            if (existingPeer != IntPtr.Zero)
            {
                *behaviourId = preferredId;
                return Native.Ok;
            }

            id = preferredId;
            mountedExisting = true;
        }
        else
        {
            id = Native.blunder_object_add_behaviour(objectId, typeName);
            if (id == 0)
            {
                Console.Error.WriteLine(
                    $"AttachBehaviour: add_behaviour failed for object {objectId}");
                return Native.Error;
            }
        }

        object? instance = Activator.CreateInstance(type);
        if (instance is not Behaviour behaviour)
        {
            Console.Error.WriteLine(
                $"AttachBehaviour: CreateInstance type mismatch: {instance?.GetType().FullName}");
            if (!mountedExisting)
            {
                Native.blunder_object_remove_behaviour(objectId, id);
            }

            return Native.Error;
        }

        ObjectHandle host = ObjectHandle.GetOrCreate(objectId);
        behaviour.Object = host;
        behaviour.BehaviourId = id;
        host.RegisterBehaviour(behaviour);

        GCHandle handle = GCHandle.Alloc(behaviour, GCHandleType.Normal);
        IntPtr peer = GCHandle.ToIntPtr(handle);
        if (Native.blunder_object_set_behaviour_peer(objectId, id, peer) !=
            Native.Ok)
        {
            Console.Error.WriteLine("AttachBehaviour: set_behaviour_peer failed");
            handle.Free();
            if (!mountedExisting)
            {
                Native.blunder_object_remove_behaviour(objectId, id);
            }

            return Native.Error;
        }

        PeerTable.Register(objectId, id, handle);
        *behaviourId = id;
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static unsafe int AttachBehaviour(
        ulong objectId, IntPtr utf8TypeName, ulong* behaviourId)
    {
        if (behaviourId == null)
        {
            return Native.Error;
        }

        // In/out: non-zero = mount onto an existing restored BehaviourId slot.
        ulong preferredId = *behaviourId;
        *behaviourId = 0;

        try
        {
            string? typeName = Utf8ToString(utf8TypeName);
            if (string.IsNullOrEmpty(typeName) || objectId == 0)
            {
                return Native.Error;
            }

            return AttachBehaviourCore(objectId, typeName, preferredId, behaviourId);
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"AttachBehaviour exception: {ex}");
            return Native.Error;
        }
    }

    /// <summary>
    /// Apply a JSON object of bool/number/string properties onto a mounted
    /// Behaviour. Unknown keys and type mismatches are skipped.
    /// </summary>
    [MethodImpl(MethodImplOptions.NoInlining)]
    static int ApplyBehaviourPropertiesCore(ulong objectId, ulong behaviourId, string json)
    {
        if (!PeerTable.TryGet(objectId, behaviourId, out GCHandle handle) ||
            handle.Target is not Behaviour behaviour)
        {
            Console.Error.WriteLine(
                $"ApplyBehaviourProperties: no peer for object {objectId} behaviour {behaviourId}");
            return Native.Error;
        }

        ApplyJsonProperties(behaviour, json);
        return Native.Ok;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static unsafe int ApplyBehaviourProperties(
        ulong objectId, ulong behaviourId, IntPtr utf8Json)
    {
        if (objectId == 0 || behaviourId == 0)
        {
            return Native.Error;
        }

        try
        {
            string? json = Utf8ToString(utf8Json);
            if (string.IsNullOrEmpty(json))
            {
                return Native.Ok;
            }

            return ApplyBehaviourPropertiesCore(objectId, behaviourId, json);
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"ApplyBehaviourProperties exception: {ex}");
            return Native.Error;
        }
    }

    /// <summary>
    /// Captures public instance fields and readable+writable non-indexer
    /// properties of supported MVP types (bool, int, long, float, double,
    /// string, and Nullable equivalents) as a UTF-8 JSON object.
    /// </summary>
    [MethodImpl(MethodImplOptions.NoInlining)]
    static byte[]? CaptureBehaviourPropertiesCore(ulong objectId, ulong behaviourId)
    {
        if (!PeerTable.TryGet(objectId, behaviourId, out GCHandle handle) ||
            handle.Target is not Behaviour behaviour)
        {
            return null;
        }

        return SerializeBehaviourProperties(behaviour);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static byte[] SerializeBehaviourProperties(Behaviour behaviour)
    {
        using MemoryStream stream = new();
        using (Utf8JsonWriter writer = new(stream))
        {
            writer.WriteStartObject();
            Type type = behaviour.GetType();
            const BindingFlags flags = BindingFlags.Public | BindingFlags.Instance;

            foreach (FieldInfo field in type.GetFields(flags))
            {
                if (field.IsInitOnly || field.IsLiteral)
                {
                    continue;
                }

                if (!IsSupportedPropertyType(field.FieldType))
                {
                    continue;
                }

                WriteJsonMember(writer, field.Name, field.FieldType, field.GetValue(behaviour));
            }

            foreach (PropertyInfo property in type.GetProperties(flags))
            {
                if (!property.CanRead || !property.CanWrite ||
                    property.GetIndexParameters().Length != 0 ||
                    property.GetMethod?.IsPublic != true ||
                    property.SetMethod?.IsPublic != true)
                {
                    continue;
                }

                if (!IsSupportedPropertyType(property.PropertyType))
                {
                    continue;
                }

                WriteJsonMember(
                    writer, property.Name, property.PropertyType, property.GetValue(behaviour));
            }

            writer.WriteEndObject();
        }

        return stream.ToArray();
    }

    static bool IsSupportedPropertyType(Type target)
    {
        Type underlying = Nullable.GetUnderlyingType(target) ?? target;
        return underlying == typeof(bool) ||
               underlying == typeof(int) ||
               underlying == typeof(long) ||
               underlying == typeof(float) ||
               underlying == typeof(double) ||
               underlying == typeof(string);
    }

    static void WriteJsonMember(
        Utf8JsonWriter writer, string name, Type target, object? value)
    {
        if (value == null)
        {
            return;
        }

        Type underlying = Nullable.GetUnderlyingType(target) ?? target;
        if (underlying == typeof(bool) && value is bool b)
        {
            writer.WriteBoolean(name, b);
        }
        else if (underlying == typeof(int) && value is int i)
        {
            writer.WriteNumber(name, i);
        }
        else if (underlying == typeof(long) && value is long l)
        {
            writer.WriteNumber(name, l);
        }
        else if (underlying == typeof(float) && value is float f)
        {
            if (float.IsFinite(f))
            {
                writer.WriteNumber(name, f);
            }
        }
        else if (underlying == typeof(double) && value is double d)
        {
            if (double.IsFinite(d))
            {
                writer.WriteNumber(name, d);
            }
        }
        else if (underlying == typeof(string) && value is string s)
        {
            writer.WriteString(name, s);
        }
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static unsafe int CaptureBehaviourProperties(
        ulong objectId, ulong behaviourId, byte* utf8Out, int capacity, int* outLength)
    {
        if (outLength != null)
        {
            *outLength = 0;
        }

        if (objectId == 0 || behaviourId == 0)
        {
            return Native.Error;
        }

        try
        {
            byte[]? utf8 = CaptureBehaviourPropertiesCore(objectId, behaviourId);
            if (utf8 == null)
            {
                return Native.Error;
            }

            if (outLength != null)
            {
                *outLength = utf8.Length;
            }

            if (utf8Out == null)
            {
                return outLength != null ? Native.Ok : Native.Error;
            }

            if (capacity < utf8.Length + 1)
            {
                return Native.Error;
            }

            Marshal.Copy(utf8, 0, (IntPtr)utf8Out, utf8.Length);
            utf8Out[utf8.Length] = 0;
            return Native.Ok;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"CaptureBehaviourProperties exception: {ex}");
            return Native.Error;
        }
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static void RegisterLifecycleHooks()
    {
        unsafe
        {
            delegate* unmanaged[Cdecl]<IntPtr, float, void> tick = &OnTick;
            delegate* unmanaged[Cdecl]<IntPtr, void> ready = &OnReady;
            delegate* unmanaged[Cdecl]<IntPtr, void> destroy = &OnDestroy;
            delegate* unmanaged[Cdecl]<void*, uint, BlunderMessageArg*, int, void> message =
                &OnMessage;
            Native.blunder_lifecycle_set_tick_hook("Object", (IntPtr)tick);
            Native.blunder_lifecycle_set_ready_hook("Object", (IntPtr)ready);
            Native.blunder_lifecycle_set_destroy_hook("Object", (IntPtr)destroy);
            Native.blunder_message_set_hook(message);
        }
    }

    /// <summary>
    /// Test seam: read fixture <c>ProbeBehaviour.TickCount</c> from the game
    /// assembly already loaded by <see cref="LoadGameAssembly"/> (avoid a
    /// second hostfxr load that would duplicate statics).
    /// </summary>
    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static int GetProbeTickCount() =>
        ReadGameStaticInt("DotnetHostGame.ProbeBehaviour", "TickCount");

    /// <summary>
    /// Test seam: read <c>SiblingProbeBehaviour.FoundSibling</c> after Ready
    /// (GetBehaviour sibling lookup via ScriptHost AttachBehaviour).
    /// </summary>
    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static int GetProbeSiblingFound() =>
        ReadGameStaticInt("DotnetHostGame.SiblingProbeBehaviour", "FoundSibling");

    /// <summary>
    /// Test seam: read <c>MessageProbeBehaviour.MessageCount</c> after Send.
    /// </summary>
    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static int GetMessageProbeCount() =>
        ReadGameStaticInt("DotnetHostGame.MessageProbeBehaviour", "MessageCount");

    /// <summary>
    /// Test seam: read <c>MessageProbeBehaviour.LastId</c> after Send.
    /// </summary>
    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static int GetMessageProbeLastId() =>
        ReadGameStaticUInt("DotnetHostGame.MessageProbeBehaviour", "LastId");

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static int GetDestroyProbeCount() =>
        ReadGameStaticInt("DotnetHostGame.DestroyProbeBehaviour", "DestroyCount");

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static int GetDestroyProbeLastObjectId() =>
        ReadGameStaticULongAsInt("DotnetHostGame.DestroyProbeBehaviour", "LastObjectId");

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static int GetDestroyProbeObjectReadable() =>
        ReadGameStaticInt("DotnetHostGame.DestroyProbeBehaviour", "ObjectReadable");

    /// <summary>
    /// Test seam: 1 when Ready captured object-slot bag values that override
    /// scene declaration on mount (see scene_behaviour_mount_test).
    /// </summary>
    [MethodImpl(MethodImplOptions.NoInlining)]
    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static int GetProbeObjectBagWinsOk()
    {
        try
        {
            if (s_gameAssembly == null)
            {
                return -1;
            }

            Type? type = s_gameAssembly.GetType(
                "DotnetHostGame.ProbeBehaviour", throwOnError: false);
            if (type == null)
            {
                return -1;
            }

            bool flag = ReadStaticBool(type, "LastEnabledFlag");
            float speed = ReadStaticFloat(type, "LastSpeed");
            string label = ReadStaticString(type, "LastLabel");
            if (!flag && Math.Abs(speed - 9.0f) < 0.001f && label == "bag-wins")
            {
                return 1;
            }

            return 0;
        }
        catch
        {
            return -1;
        }
    }

    /// <summary>
    /// Test seam: 1 when Ready captured EnabledFlag/Speed/Label from the
    /// property bag (see ProbeBehaviour fixture).
    /// </summary>
    [MethodImpl(MethodImplOptions.NoInlining)]
    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static int GetProbePropertyOk()
    {
        try
        {
            if (s_gameAssembly == null)
            {
                return -1;
            }

            Type? type = s_gameAssembly.GetType(
                "DotnetHostGame.ProbeBehaviour", throwOnError: false);
            if (type == null)
            {
                return -1;
            }

            bool flag = ReadStaticBool(type, "LastEnabledFlag");
            float speed = ReadStaticFloat(type, "LastSpeed");
            string label = ReadStaticString(type, "LastLabel");
            if (flag && Math.Abs(speed - 1.5f) < 0.001f && label == "hi")
            {
                return 1;
            }

            return 0;
        }
        catch
        {
            return -1;
        }
    }

    /// <summary>
    /// Clears managed peer table and type-level lifecycle hooks (host shutdown).
    /// </summary>
    [MethodImpl(MethodImplOptions.NoInlining)]
    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static void ShutdownCleanup()
    {
        PeerTable.ClearAndDetachNativePeers();
        Native.blunder_lifecycle_clear_hooks();
        Native.blunder_message_clear_hook();
        GameplayAutoloads.ResetForReload();
        s_gameAssembly = null;
        GameAssemblyLoadContext? alc = s_gameAlc;
        s_gameAlc = null;
        alc?.Unload();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void ApplyJsonProperties(Behaviour behaviour, string json)
    {
        using System.Text.Json.JsonDocument doc =
            System.Text.Json.JsonDocument.Parse(json);
        Type type = behaviour.GetType();
        const BindingFlags flags =
            BindingFlags.Public | BindingFlags.Instance | BindingFlags.IgnoreCase;

        foreach (System.Text.Json.JsonProperty prop in doc.RootElement.EnumerateObject())
        {
            FieldInfo? field = type.GetField(prop.Name, flags);
            if (field != null)
            {
                if (TryConvertJson(prop.Value, field.FieldType, out object? value))
                {
                    field.SetValue(behaviour, value);
                }

                continue;
            }

            PropertyInfo? property = type.GetProperty(prop.Name, flags);
            if (property == null || !property.CanWrite ||
                property.GetIndexParameters().Length != 0)
            {
                continue;
            }

            if (TryConvertJson(prop.Value, property.PropertyType, out object? propValue))
            {
                property.SetValue(behaviour, propValue);
            }
        }
    }

    static bool TryConvertJson(
        System.Text.Json.JsonElement element, Type target, out object? value)
    {
        value = null;
        Type underlying = Nullable.GetUnderlyingType(target) ?? target;

        if (underlying == typeof(bool) &&
            (element.ValueKind == System.Text.Json.JsonValueKind.True ||
             element.ValueKind == System.Text.Json.JsonValueKind.False))
        {
            value = element.GetBoolean();
            return true;
        }

        if (underlying == typeof(string) &&
            element.ValueKind == System.Text.Json.JsonValueKind.String)
        {
            value = element.GetString() ?? "";
            return true;
        }

        if (element.ValueKind == System.Text.Json.JsonValueKind.Number)
        {
            if (underlying == typeof(float))
            {
                value = element.GetSingle();
                return true;
            }

            if (underlying == typeof(double))
            {
                value = element.GetDouble();
                return true;
            }

            if (underlying == typeof(int))
            {
                value = element.GetInt32();
                return true;
            }

            if (underlying == typeof(long))
            {
                value = element.GetInt64();
                return true;
            }
        }

        return false;
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static int ReadGameStaticInt(string typeName, string fieldName)
    {
        try
        {
            if (s_gameAssembly == null)
            {
                return -1;
            }

            Type? type = s_gameAssembly.GetType(typeName, throwOnError: false);
            if (type == null)
            {
                return -1;
            }

            FieldInfo? field = type.GetField(
                fieldName, BindingFlags.Public | BindingFlags.Static);
            if (field == null || field.FieldType != typeof(int))
            {
                return -1;
            }

            object? value = field.GetValue(null);
            return value is int count ? count : -1;
        }
        catch
        {
            return -1;
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static int ReadGameStaticUInt(string typeName, string fieldName)
    {
        try
        {
            if (s_gameAssembly == null)
            {
                return -1;
            }

            Type? type = s_gameAssembly.GetType(typeName, throwOnError: false);
            if (type == null)
            {
                return -1;
            }

            FieldInfo? field = type.GetField(
                fieldName, BindingFlags.Public | BindingFlags.Static);
            if (field == null || field.FieldType != typeof(uint))
            {
                return -1;
            }

            object? value = field.GetValue(null);
            return value is uint id ? unchecked((int)id) : -1;
        }
        catch
        {
            return -1;
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static int ReadGameStaticULongAsInt(string typeName, string fieldName)
    {
        try
        {
            if (s_gameAssembly == null)
            {
                return -1;
            }

            Type? type = s_gameAssembly.GetType(typeName, throwOnError: false);
            if (type == null)
            {
                return -1;
            }

            FieldInfo? field = type.GetField(
                fieldName, BindingFlags.Public | BindingFlags.Static);
            if (field == null || field.FieldType != typeof(ulong))
            {
                return -1;
            }

            object? value = field.GetValue(null);
            return value is ulong id ? unchecked((int)id) : -1;
        }
        catch
        {
            return -1;
        }
    }

    static bool ReadStaticBool(Type type, string fieldName)
    {
        FieldInfo? field = type.GetField(
            fieldName, BindingFlags.Public | BindingFlags.Static);
        return field?.FieldType == typeof(bool) && field.GetValue(null) is true;
    }

    static float ReadStaticFloat(Type type, string fieldName)
    {
        FieldInfo? field = type.GetField(
            fieldName, BindingFlags.Public | BindingFlags.Static);
        return field?.FieldType == typeof(float) && field.GetValue(null) is float f
            ? f
            : 0f;
    }

    static string ReadStaticString(Type type, string fieldName)
    {
        FieldInfo? field = type.GetField(
            fieldName, BindingFlags.Public | BindingFlags.Static);
        return field?.FieldType == typeof(string) && field.GetValue(null) is string s
            ? s
            : "";
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    public static void TickGameplay(float deltaTime, int paused)
    {
        try
        {
            global::Blunder.GameplayHost.Tick(deltaTime, paused != 0);
        }
        catch (Exception ex)
        {
            Debug.LogErrorCaptured(ex.ToString(), ex.StackTrace);
        }
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static void OnTick(IntPtr peer, float deltaTime)
    {
        if (peer == IntPtr.Zero)
        {
            return;
        }

        try
        {
            GCHandle handle = GCHandle.FromIntPtr(peer);
            if (handle.Target is Behaviour behaviour)
            {
                behaviour.Tick(deltaTime);
            }
        }
        catch (Exception ex)
        {
            Debug.LogErrorCaptured(ex.ToString(), ex.StackTrace);
        }
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static void OnReady(IntPtr peer)
    {
        if (peer == IntPtr.Zero)
        {
            return;
        }

        try
        {
            GCHandle handle = GCHandle.FromIntPtr(peer);
            if (handle.Target is Behaviour behaviour)
            {
                behaviour.Ready();
            }
        }
        catch (Exception ex)
        {
            Debug.LogErrorCaptured(ex.ToString(), ex.StackTrace);
        }
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static void OnDestroy(IntPtr peer)
    {
        if (peer == IntPtr.Zero)
        {
            return;
        }

        GCHandle handle = GCHandle.FromIntPtr(peer);
        try
        {
            if (handle.IsAllocated && handle.Target is Behaviour behaviour)
            {
                ulong objId = behaviour.Object?.Id ?? 0;
                PeerTable.TryDetachHandle(objId, behaviour.BehaviourId, out _);
                behaviour.Object?.UnregisterBehaviour(behaviour);
                behaviour.InvokeDestroyOnce();
            }
        }
        catch (Exception ex)
        {
            Debug.LogErrorCaptured(ex.ToString(), ex.StackTrace);
        }
        finally
        {
            if (handle.IsAllocated)
            {
                handle.Free();
            }
        }
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    static unsafe void OnMessage(void* peer, uint id, BlunderMessageArg* args, int argc)
    {
        if (peer == null)
        {
            return;
        }

        try
        {
            GCHandle handle = GCHandle.FromIntPtr((IntPtr)peer);
            if (handle.Target is not Behaviour behaviour)
            {
                return;
            }

            if (argc <= 0 || args == null)
            {
                behaviour.OnMessage(new MessageId(id), ReadOnlySpan<MessageArg>.Empty);
                return;
            }

            Span<MessageArg> managed = stackalloc MessageArg[argc];
            for (int i = 0; i < argc; ++i)
            {
                managed[i] = MessageArg.FromNative(in args[i]);
            }

            behaviour.OnMessage(new MessageId(id), managed);
        }
        catch (Exception ex)
        {
            Debug.LogErrorCaptured(ex.ToString(), ex.StackTrace);
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static Type? ResolveBehaviourType(string typeName)
    {
        if (s_gameAssembly != null)
        {
            Type? fromGame = s_gameAssembly.GetType(typeName, throwOnError: false);
            if (fromGame != null)
            {
                return fromGame;
            }

            foreach (Type candidate in s_gameAssembly.GetTypes())
            {
                if (candidate.FullName == typeName || candidate.Name == typeName)
                {
                    return candidate;
                }
            }
        }

        return Type.GetType(typeName, throwOnError: false);
    }

    static string? Utf8ToString(IntPtr utf8)
    {
        if (utf8 == IntPtr.Zero)
        {
            return null;
        }

        unsafe
        {
            byte* p = (byte*)utf8;
            int len = 0;
            while (p[len] != 0)
            {
                ++len;
            }

            return Encoding.UTF8.GetString(p, len);
        }
    }
}
