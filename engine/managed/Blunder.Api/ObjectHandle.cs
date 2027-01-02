namespace Blunder;

/// <summary>
/// Managed façade over a native Object id. Sibling Behaviours share one
/// canonical handle per ObjectId so <see cref="GetBehaviour{T}"/> works for
/// both <see cref="AddBehaviour{T}"/> and ScriptHost AttachBehaviour.
/// </summary>
public sealed class ObjectHandle
{
    const string ObjectClass = "Object";
    const string PositionProperty = "position";
    const string RotationProperty = "rotation";
    const string ScaleProperty = "scale";
    const string EnabledProperty = "enabled";

    static readonly Dictionary<ulong, ObjectHandle> s_byId = new();

    readonly List<Behaviour> _behaviours = new();
    AnimationPlayer? _animationPlayer;
    AnimationTree? _animationTree;
    CharacterController? _characterController;

    ObjectHandle(ulong id)
    {
        Id = id;
    }

    public ulong Id { get; }

    public Vec3 Position
    {
        get
        {
            if (Native.blunder_object_get_vec3_property(
                    Id, ObjectClass, PositionProperty, out float x, out float y, out float z) !=
                Native.Ok)
            {
                return default;
            }

            return new Vec3(x, y, z);
        }
        set =>
            Native.blunder_object_set_vec3_property(
                Id, ObjectClass, PositionProperty, value.X, value.Y, value.Z);
    }

    /// <summary>
    /// Translation of the entity world matrix. <see cref="Position"/> stays local.
    /// </summary>
    public Vec3 WorldPosition
    {
        get
        {
            if (Native.blunder_object_get_world_position(
                    Id, out float x, out float y, out float z) != Native.Ok)
            {
                return default;
            }

            return new Vec3(x, y, z);
        }
        set => Native.blunder_object_set_world_position(Id, value.X, value.Y, value.Z);
    }

    public Quat Rotation
    {
        get
        {
            if (Native.blunder_object_get_quat_property(
                    Id,
                    ObjectClass,
                    RotationProperty,
                    out float x,
                    out float y,
                    out float z,
                    out float w) != Native.Ok)
            {
                return Quat.Identity;
            }

            return new Quat(x, y, z, w);
        }
        set =>
            Native.blunder_object_set_quat_property(
                Id, ObjectClass, RotationProperty, value.X, value.Y, value.Z, value.W);
    }

    public Vec3 Scale
    {
        get
        {
            if (Native.blunder_object_get_vec3_property(
                    Id, ObjectClass, ScaleProperty, out float x, out float y, out float z) !=
                Native.Ok)
            {
                return new Vec3(1f, 1f, 1f);
            }

            return new Vec3(x, y, z);
        }
        set =>
            Native.blunder_object_set_vec3_property(
                Id, ObjectClass, ScaleProperty, value.X, value.Y, value.Z);
    }

    public bool TryGetScale(out Vec3 scale)
    {
        if (!Native.IsRegistered ||
            Native.blunder_object_get_vec3_property(
                Id, ObjectClass, ScaleProperty, out float x, out float y, out float z) != Native.Ok)
        {
            scale = new Vec3(1f, 1f, 1f);
            return false;
        }

        scale = new Vec3(x, y, z);
        return true;
    }

    public bool TrySetScale(Vec3 scale) =>
        Native.IsRegistered &&
        Native.blunder_object_set_vec3_property(
            Id, ObjectClass, ScaleProperty, scale.X, scale.Y, scale.Z) == Native.Ok;

    public bool Enabled
    {
        get
        {
            if (Native.blunder_object_get_bool_property(
                    Id, ObjectClass, EnabledProperty, out int value) != Native.Ok)
            {
                return true;
            }

            return value != 0;
        }
        set =>
            Native.blunder_object_set_bool_property(
                Id, ObjectClass, EnabledProperty, value ? 1 : 0);
    }

    /// <summary>
    /// Returns the canonical handle for <paramref name="id"/>, creating one if
    /// needed so AttachBehaviour and AddBehaviour share sibling lists.
    /// </summary>
    public static ObjectHandle GetOrCreate(ulong id)
    {
        if (id == 0)
        {
            throw new ArgumentOutOfRangeException(nameof(id));
        }

        lock (s_byId)
        {
            if (s_byId.TryGetValue(id, out ObjectHandle? existing))
            {
                return existing;
            }

            ObjectHandle created = new(id);
            s_byId[id] = created;
            return created;
        }
    }

    /// <summary>Registers a managed Behaviour instance for sibling queries.</summary>
    internal void RegisterBehaviour(Behaviour behaviour)
    {
        _behaviours.Add(behaviour);
    }

    internal void UnregisterBehaviour(Behaviour behaviour)
    {
        _behaviours.Remove(behaviour);
    }

    internal static ulong[] SnapshotRegisteredIds()
    {
        lock (s_byId)
        {
            if (s_byId.Count == 0)
            {
                return [];
            }

            ulong[] ids = new ulong[s_byId.Count];
            s_byId.Keys.CopyTo(ids, 0);
            return ids;
        }
    }

    /// <summary>Drops all canonical handles (host shutdown / test teardown).</summary>
    internal static void ClearRegistry()
    {
        List<Behaviour>? remaining = null;
        lock (s_byId)
        {
            foreach (ObjectHandle handle in s_byId.Values)
            {
                if (handle._behaviours.Count > 0)
                {
                    remaining ??= new List<Behaviour>();
                    remaining.AddRange(handle._behaviours);
                }

                handle._animationPlayer?.DetachNativeListeners();
                handle._animationPlayer = null;
                handle._animationTree = null;
                handle._characterController = null;
                handle._behaviours.Clear();
            }

            s_byId.Clear();
        }

        if (remaining != null)
        {
            foreach (Behaviour behaviour in remaining)
            {
                behaviour.InvokeDestroyOnce();
            }
        }
    }

    /// <summary>
    /// Registers a Behaviour slot natively (type = <see cref="Type.FullName"/>) and
    /// constructs a managed instance for sibling queries.
    /// </summary>
    public ulong AddBehaviour<T>() where T : Behaviour, new()
    {
        // FullName for MVP: one game assembly load context (no AssemblyQualifiedName).
        string typeName = typeof(T).FullName ?? typeof(T).Name;
        ulong behaviourId = Native.blunder_object_add_behaviour(Id, typeName);
        if (behaviourId == 0)
        {
            return 0;
        }

        T behaviour = new()
        {
            Object = this,
            BehaviourId = behaviourId,
        };
        RegisterBehaviour(behaviour);
        return behaviourId;
    }

    public T? GetBehaviour<T>() where T : Behaviour
    {
        foreach (Behaviour behaviour in _behaviours)
        {
            if (behaviour is T typed)
            {
                return typed;
            }
        }

        return null;
    }

    public T[] GetBehaviours<T>() where T : Behaviour
    {
        List<T> matches = new();
        foreach (Behaviour behaviour in _behaviours)
        {
            if (behaviour is T typed)
            {
                matches.Add(typed);
            }
        }

        return matches.ToArray();
    }

    public static ObjectHandle Create() => GetOrCreate(Native.blunder_object_create());

    public static ObjectHandle? Create(string name, Vec3 position, Quat rotation, Vec3 scale)
    {
        if (!Native.IsRegistered ||
            Native.blunder_scene_create_object(
                name,
                position.X, position.Y, position.Z,
                rotation.X, rotation.Y, rotation.Z, rotation.W,
                scale.X, scale.Y, scale.Z,
                out ulong id) != Native.Ok ||
            id == 0)
        {
            return null;
        }

        return GetOrCreate(id);
    }

    public bool Destroy()
    {
        _animationPlayer?.DetachNativeListeners();
        _animationPlayer = null;
        _animationTree = null;
        int rc = Native.blunder_object_destroy(Id);
        Behaviour[]? remaining = null;
        lock (s_byId)
        {
            if (_behaviours.Count > 0)
            {
                remaining = _behaviours.ToArray();
            }

            s_byId.Remove(Id);
            _behaviours.Clear();
        }

        if (remaining != null)
        {
            foreach (Behaviour behaviour in remaining)
            {
                behaviour.InvokeDestroyOnce();
            }
        }

        return rc == Native.Ok;
    }

    public bool IsValid => Native.blunder_object_is_valid(Id) != 0;

    public static bool IsValidId(ulong id) =>
        id != 0 && Native.IsRegistered && Native.blunder_object_is_valid(id) != 0;

    public static bool TryGetValid(ulong id, out ObjectHandle? handle)
    {
        if (!IsValidId(id))
        {
            handle = null;
            return false;
        }

        handle = GetOrCreate(id);
        return true;
    }

    public bool TryGetTetherConfig(out TetherConfig config)
    {
        if (!Native.IsRegistered ||
            Native.blunder_tether_get_config(
                Id,
                out float maxLength,
                out float lockingThreshold,
                out float ribbonWidth,
                out float fixedHeight,
                out float colorR,
                out float colorG,
                out float colorB,
                out bool enabled,
                out bool startSecured,
                out string primaryGroup,
                out string handlerGroup,
                out string pivotGroup,
                out string anchorEntity) != Native.Ok)
        {
            config = default;
            return false;
        }

        config = new TetherConfig(
            enabled,
            startSecured,
            maxLength,
            lockingThreshold,
            ribbonWidth,
            fixedHeight,
            new Vec3(colorR, colorG, colorB),
            primaryGroup,
            handlerGroup,
            pivotGroup,
            anchorEntity);
        return true;
    }

    public bool TryGetCameraView(out CameraView view)
    {
        if (!Native.IsRegistered ||
            Native.blunder_camera_get_view(
                Id,
                out float fov,
                out float nearClip,
                out float farClip,
                out int dofEnabled,
                out float dofNear,
                out float dofTransition,
                out float dofAmount) != Native.Ok)
        {
            view = default;
            return false;
        }

        view = new CameraView(
            fov, nearClip, farClip, dofEnabled != 0, dofNear, dofTransition, dofAmount);
        return true;
    }

    public bool SetCameraView(in CameraView view) =>
        Native.IsRegistered &&
        Native.blunder_camera_set_view(
            Id,
            view.FovDegrees,
            view.NearClip,
            view.FarClip,
            view.DofEnabled ? 1 : 0,
            view.DofNearDistance,
            view.DofTransition,
            view.DofAmount) == Native.Ok;

    public bool TryGetCameraFollowConfig(out CameraFollowConfig config)
    {
        if (!Native.IsRegistered)
        {
            config = default;
            return false;
        }

        Span<float> f = stackalloc float[16];
        Span<int> flags = stackalloc int[2];
        if (Native.blunder_camera_get_follow(
                Id, f, flags, out string mode, out string primaryGroup, out string secondaryGroup) !=
            Native.Ok)
        {
            config = default;
            return false;
        }

        config = new CameraFollowConfig(
            flags[0] != 0,
            f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7],
            f[8], f[9], f[10], f[11], f[12], f[13],
            flags[1] != 0,
            f[14], f[15],
            mode, primaryGroup, secondaryGroup);
        return true;
    }

    public bool ShowLabel3D(
        string text, float heightOffset = 1.45f, float durationSeconds = 2.0f) =>
        Label3D.Show(this, text, heightOffset, durationSeconds);

    /// <summary>Entity name in the active scene.</summary>
    public string Name
    {
        get
        {
            if (Native.blunder_object_get_name(Id, out string name) != Native.Ok)
            {
                return "";
            }

            return name;
        }
    }

    /// <summary>
    /// Exact-name lookup in the active scene. Duplicate names resolve to the
    /// last entity. Tombstoned entities are omitted. Inactive entities are
    /// returned. A missing name returns null.
    /// </summary>
    public static ObjectHandle? Find(string name)
    {
        if (string.IsNullOrEmpty(name) ||
            Native.blunder_scene_find_object(name, out ulong id) != Native.Ok ||
            id == 0)
        {
            return null;
        }

        return GetOrCreate(id);
    }

    /// <summary>Direct entity parent, or null when this entity is a root.</summary>
    public ObjectHandle? Parent
    {
        get
        {
            if (Native.blunder_object_get_parent(Id, out ulong parentId) != Native.Ok ||
                parentId == 0)
            {
                return null;
            }

            return GetOrCreate(parentId);
        }
    }

    /// <summary>
    /// Direct entity children in entity-table order. Tombstones are omitted.
    /// </summary>
    public ObjectHandle[] Children
    {
        get
        {
            int count = Native.blunder_object_child_count(Id);
            if (count <= 0)
            {
                return [];
            }

            ObjectHandle[] children = new ObjectHandle[count];
            int written = 0;
            for (int i = 0; i < count; ++i)
            {
                if (Native.blunder_object_child_at(Id, i, out ulong childId) != Native.Ok ||
                    childId == 0)
                {
                    continue;
                }

                children[written++] = GetOrCreate(childId);
            }

            if (written == count)
            {
                return children;
            }

            Array.Resize(ref children, written);
            return children;
        }
    }

    /// <summary>Cached co-located AnimationPlayer façade for this Object.</summary>
    public AnimationPlayer EnsureAnimationPlayer() =>
        _animationPlayer ??= new AnimationPlayer(this);

    /// <summary>Cached co-located AnimationTree façade for this Object.</summary>
    public AnimationTree EnsureAnimationTree() =>
        _animationTree ??= new AnimationTree(this);

    /// <summary>
    /// Looks up the world-space pose of a named bone on this object's skeleton.
    /// </summary>
    public bool TryGetBoneWorldPose(string boneName, out Vec3 position, out Quat rotation)
    {
        if (Native.IsRegistered &&
            !string.IsNullOrEmpty(boneName) &&
            Native.blunder_object_get_bone_world_transform(
                Id, boneName,
                out float px, out float py, out float pz,
                out float rx, out float ry, out float rz, out float rw) == Native.Ok)
        {
            position = new Vec3(px, py, pz);
            rotation = new Quat(rx, ry, rz, rw);
            return true;
        }

        position = default;
        rotation = Quat.Identity;
        return false;
    }

    /// <summary>
    /// Looks up the world-space rest pose of a named bone on this object's skeleton.
    /// </summary>
    public bool TryGetBoneWorldRestPose(string boneName, out Vec3 position, out Quat rotation)
    {
        if (Native.IsRegistered &&
            !string.IsNullOrEmpty(boneName) &&
            Native.blunder_object_get_bone_world_rest_transform(
                Id, boneName,
                out float px, out float py, out float pz,
                out float rx, out float ry, out float rz, out float rw) == Native.Ok)
        {
            position = new Vec3(px, py, pz);
            rotation = new Quat(rx, ry, rz, rw);
            return true;
        }

        position = default;
        rotation = Quat.Identity;
        return false;
    }

    public CharacterController? CharacterController
    {
        get
        {
            if (Native.blunder_object_has_character_controller(Id, out int present) !=
                    Native.Ok ||
                present == 0)
            {
                return null;
            }

            return _characterController ??= new CharacterController(this);
        }
    }

    /// <summary>Follow rig on this camera. The rig is C#, not an engine Unique.</summary>
    public CameraFollow EnsureCameraFollow()
    {
        CameraRig.BindCamera(Id);
        return new CameraFollow(this);
    }

    public void AddGroup(string name) => Native.blunder_object_add_group(Id, name);

    public void RemoveGroup(string name) => Native.blunder_object_remove_group(Id, name);

    public bool IsInGroup(string name)
    {
        if (Native.blunder_object_is_in_group(Id, name, out int value) != Native.Ok)
        {
            return false;
        }

        return value != 0;
    }

    public string[] Groups
    {
        get
        {
            int count = Native.blunder_object_group_count(Id);
            if (count <= 0)
            {
                return [];
            }

            string[] names = new string[count];
            for (int i = 0; i < count; ++i)
            {
                if (Native.blunder_object_group_at(Id, i, out string name) != Native.Ok)
                {
                    names[i] = "";
                    continue;
                }

                names[i] = name;
            }

            return names;
        }
    }

    public static ObjectHandle[] FindObjectsInGroup(string name) =>
        Physics.FindObjectsInGroup(name);

    public static ObjectHandle? FindFirstInGroup(string name)
    {
        ObjectHandle[] found = FindObjectsInGroup(name);
        return found.Length == 0 ? null : found[0];
    }

    public int SkeletonModifierCount
    {
        get
        {
            if (Native.blunder_skeleton_modifier_count(Id, out int count) != Native.Ok)
            {
                return 0;
            }

            return count;
        }
    }

    public bool SetSkeletonModifierEnabled(int index, bool enabled) =>
        Native.blunder_skeleton_modifier_set_enabled(Id, index, enabled ? 1 : 0) ==
        Native.Ok;

    public bool IsSkeletonModifierEnabled(int index)
    {
        if (Native.blunder_skeleton_modifier_get_enabled(Id, index, out int enabled) !=
            Native.Ok)
        {
            return false;
        }

        return enabled != 0;
    }

    public bool MoveSkeletonModifier(int fromIndex, int toIndex) =>
        Native.blunder_skeleton_modifier_move(Id, fromIndex, toIndex) == Native.Ok;

    /// <summary>Lean PaperMouth drive façade at <paramref name="index"/>.</summary>
    public PaperMouth PaperMouthAt(int index) => new(this, index);

    /// <summary>Lean SkeletonAttachModifier drive façade at <paramref name="index"/>.</summary>
    public SkeletonAttachModifier AttachAt(int index) => new(this, index);

    /// <summary>Lean LookAt drive façade at <paramref name="index"/>.</summary>
    public LookAt LookAtAt(int index) => new(this, index);

    /// <summary>Lean SpringBone drive façade at <paramref name="index"/>.</summary>
    public SpringBone SpringBoneAt(int index) => new(this, index);

    /// <summary>Appends a SpringBone modifier and returns its façade.</summary>
    public SpringBone AddSpringBone()
    {
        if (Native.blunder_skeleton_modifier_add(Id, "SpringBone", out int index) !=
            Native.Ok)
        {
            throw new InvalidOperationException("skeleton_modifier_add SpringBone failed");
        }

        return SpringBoneAt(index);
    }
}
