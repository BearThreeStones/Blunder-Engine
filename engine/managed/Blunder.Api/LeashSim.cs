namespace Blunder;

/// <summary>
/// Gameplay rope. The visible ribbon is a generic <c>Line3D</c>. Rules stay here.
/// </summary>
public static class LeashSim
{
    public const float MaxLength = 6f;
    public const float LockingThreshold = 0.5f;
    static float s_configuredMaxLength = MaxLength;
    static float s_configuredLockingThreshold = LockingThreshold;
    static float s_ribbonWidth = 0.03f;
    static float s_colorR = 1f;
    static float s_colorG = 0.2082f;
    static float s_colorB = 0.132f;
    static string s_primaryGroup = "Player";
    static string s_handlerGroup = "Companion";
    static string s_pivotGroup = "LeashPivots";
    static bool s_configSynced;
    const float StaminaMax = 10f;
    const float PullThreshold = 0.8f;
    const float StaminaDrain = 0.5f;
    const float StaminaRecoverMove = 0.5f;
    const float StaminaRecoverStill = 1.5f;
    const float YankFall = 5.5f;
    const float SpringPower = 0.2f;
    const float LimitSlack = 0.25f;
    const float UnclearCross = 0.05f;
    const float StuckDot = -0.96f;
    const float AnchorResetDistance = 0.25f;
    const float Substep = 0.2f;
    const int MaxSubsteps = 20;
    const float VisualStep = 0.1f;
    const float CatchUp = 2.5f;
    const float CatchRamp = 0.5f;

    enum Side { Left, Right, Unclear }

    struct Relation
    {
        public ulong Pivot;
        public Side Side;
        public bool Inside;
    }

    static readonly List<Vec3> Points = new();
    static readonly List<ulong> Snapped = new();
    static readonly List<List<Relation>> Relations = new();
    static Vec3 s_prevHandler;
    static Vec3 s_prevDog;
    static bool s_ready;
    static float s_stamina = StaminaMax;
    static bool s_limit;
    static bool s_fallen;
    static ulong s_lineId;
    static bool s_fixedAnchor;
    static Vec3 s_fixedAnchorPos;

    public static bool IsFixedAnchor => s_fixedAnchor;
    public static Vec3 FixedAnchorPosition => s_fixedAnchorPos;

    /// <summary>
    /// Secures the leash handler end to a fixed world anchor (e.g. a post or
    /// prop ring) instead of a moving handler character.
    /// </summary>
    public static void SetFixedAnchor(bool secured, Vec3 anchorPosition)
    {
        bool stateChanged = s_fixedAnchor != secured;
        bool anchorMoved = secured &&
            SimMath.Len3(SimMath.Sub(s_fixedAnchorPos, anchorPosition)) > AnchorResetDistance;
        s_fixedAnchor = secured;
        s_fixedAnchorPos = anchorPosition;
        if (stateChanged || anchorMoved)
        {
            ResetTopology();
        }
    }

    public static void ClearFixedAnchor()
    {
        bool stateChanged = s_fixedAnchor;
        s_fixedAnchor = false;
        if (stateChanged)
        {
            ResetTopology();
        }
    }

    /// <summary>
    /// Clears wrapped rope points and per-segment pivot relations so stale
    /// topology does not survive anchor changes or session resets.
    /// </summary>
    public static void ResetTopology()
    {
        Points.Clear();
        Snapped.Clear();
        Relations.Clear();
        s_prevHandler = default;
        s_prevDog = default;
        s_ready = false;
        PathLength = 0f;
        PullFactor = 0f;
        Dragging = false;
    }

    public static void SetDefaultGroups(string primaryGroup, string handlerGroup)
    {
        if (!string.IsNullOrEmpty(primaryGroup))
        {
            s_primaryGroup = primaryGroup;
        }

        if (!string.IsNullOrEmpty(handlerGroup))
        {
            s_handlerGroup = handlerGroup;
        }
    }

    public static void SyncFromSceneComponent()
    {
        if (!Native.IsRegistered)
        {
            return;
        }

        ObjectHandle? leash = ObjectHandle.Find("Leash");
        if (leash == null)
        {
            return;
        }

        if (Native.blunder_leash_get_config(
                leash.Id, out float maxLen, out float lockThresh, out float width,
                out _, out float r, out float g, out float b, out bool enabled,
                out bool startSecured, out string primaryGroup, out string handlerGroup,
                out string pivotGroup, out string anchorEntity) != Native.Ok)
        {
            return;
        }

        if (!enabled)
        {
            return;
        }

        s_lineId = leash.Id;
        if (maxLen > 0.05f) s_configuredMaxLength = maxLen;
        if (lockThresh >= 0f) s_configuredLockingThreshold = lockThresh;
        if (width > 0.001f) s_ribbonWidth = width;
        s_colorR = r;
        s_colorG = g;
        s_colorB = b;
        if (!string.IsNullOrEmpty(primaryGroup)) s_primaryGroup = primaryGroup;
        if (!string.IsNullOrEmpty(handlerGroup)) s_handlerGroup = handlerGroup;
        if (!string.IsNullOrEmpty(pivotGroup)) s_pivotGroup = pivotGroup;

        if (!s_configSynced)
        {
            s_configSynced = true;
            if (startSecured && !string.IsNullOrEmpty(anchorEntity))
            {
                ObjectHandle? anchor = ObjectHandle.Find(anchorEntity);
                if (anchor != null)
                {
                    SetFixedAnchor(true, anchor.WorldPosition);
                }
            }
        }
    }

    public static void UpdateRibbonVisualOnly()
    {
        if (!Native.IsRegistered)
        {
            return;
        }

        ObjectHandle? dog = WalkMotion.FirstInGroup(s_primaryGroup);
        ObjectHandle? kid = WalkMotion.FirstInGroup(s_handlerGroup);
        if (dog == null || (!s_fixedAnchor && kid == null))
        {
            return;
        }

        Vec3 dogPos = dog.WorldPosition;
        Vec3 kidPos = s_fixedAnchor ? s_fixedAnchorPos : kid!.WorldPosition;
        List<(ulong Id, Vec3 Position)> pivots = CollectPivots();
        Wrap(kidPos, dogPos, pivots);
        WriteLine(BuildVisualWithEndpoints(dog, kid));
    }

    public static float ActiveMaxLength =>
        WalkDrive.HasSubmission ? WalkDrive.Current.LeashMax : s_configuredMaxLength;

    public static float PathLength { get; private set; }
    public static float Stamina => s_stamina;
    public static float PullFactor { get; private set; }
    public static bool Dragging { get; private set; }
    public static int SnappedPivots
    {
        get
        {
            int count = 0;
            foreach (ulong id in Snapped)
            {
                if (id != 0)
                {
                    ++count;
                }
            }

            return count;
        }
    }

    public static void Tick(float deltaTime)
    {
        if (!Native.IsRegistered)
        {
            return;
        }

        ObjectHandle? dog = WalkMotion.FirstInGroup(s_primaryGroup);
        ObjectHandle? kid = WalkMotion.FirstInGroup(s_handlerGroup);
        if (dog == null || (!s_fixedAnchor && kid == null))
        {
            return;
        }

        Vec3 dogPos = dog.WorldPosition;
        Vec3 kidPos = s_fixedAnchor ? s_fixedAnchorPos : kid!.WorldPosition;
        Vec3 dogMotion = s_ready ? SimMath.Sub(dogPos, s_prevDog) : default;
        List<(ulong Id, Vec3 Position)> pivots = CollectPivots();
        Wrap(kidPos, dogPos, pivots);
        List<Vec3> visual = BuildVisualWithEndpoints(dog, kid);
        WriteLine(visual);

        if (deltaTime <= 0f)
        {
            return;
        }

        if (s_fixedAnchor)
        {
            float fixedMax = ActiveMaxLength;
            for (int hold = 0; hold < 4 && PathLength > fixedMax + 1e-3f; ++hold)
            {
                HoldDog(dog, fixedMax);
                Wrap(kidPos, dog.WorldPosition, pivots);
                WriteLine(BuildVisualWithEndpoints(dog, kid));
            }

            return;
        }

        WalkTerrain terrain = WalkDrive.HasSubmission ? WalkTerrain.None : WalkMotion.Probe(kidPos);
        Vec3 commandMotion = dogMotion;
        if (dog.CharacterController != null)
        {
            Vec3 velocity = dog.CharacterController.Velocity;
            commandMotion = new Vec3(velocity.X * deltaTime, velocity.Y * deltaTime, 0f);
        }

        Vec3 handlerDelta = default;
        Vec3 dogDelta = default;
        Forces(
            kidPos, dogPos, dogMotion, commandMotion, deltaTime, terrain,
            ref handlerDelta, ref dogDelta);
        Apply(kid!, handlerDelta);
        Apply(dog, dogDelta);
        if (SimMath.Len3(handlerDelta) > 1e-6f || SimMath.Len3(dogDelta) > 1e-6f)
        {
            Wrap(kid!.WorldPosition, dog.WorldPosition, pivots);
            WriteLine(BuildVisualWithEndpoints(dog, kid));
        }

        float maxLength = ActiveMaxLength;
        for (int hold = 0; hold < 4 && PathLength > maxLength + 1e-3f; ++hold)
        {
            HoldDog(dog, maxLength);
            Wrap(kid!.WorldPosition, dog.WorldPosition, pivots);
            WriteLine(BuildVisualWithEndpoints(dog, kid));
        }
    }

    static void HoldDog(ObjectHandle dog, float maxLength)
    {
        if (Points.Count < 2 || PathLength <= maxLength + 1e-3f)
        {
            return;
        }

        float excess = PathLength - maxLength;
        Vec3 anchor = Points[^2];
        Vec3 dogPos = dog.WorldPosition;
        Vec3 toAnchor = new(anchor.X - dogPos.X, anchor.Y - dogPos.Y, 0f);
        float reach = SimMath.Len3(toAnchor);
        if (reach < 1e-5f)
        {
            return;
        }

        Apply(dog, SimMath.Scale(toAnchor, MathF.Min(excess, reach) / reach));
    }

    static void Apply(ObjectHandle actor, Vec3 delta)
    {
        if (SimMath.Len3(delta) <= 1e-6f)
        {
            return;
        }

        if (actor.CharacterController != null &&
            Native.blunder_character_controller_move_displacement(
                actor.Id, delta.X, delta.Y, delta.Z) == Native.Ok)
        {
            return;
        }

        actor.WorldPosition = SimMath.Add(actor.WorldPosition, delta);
    }

    static List<(ulong Id, Vec3 Position)> CollectPivots()
    {
        List<(ulong, Vec3)> pivots = new();
        foreach (ObjectHandle pivot in ObjectHandle.FindObjectsInGroup(s_pivotGroup))
        {
            pivots.Add((pivot.Id, pivot.WorldPosition));
        }

        return pivots;
    }

    static void Reset(Vec3 handler, Vec3 dog)
    {
        Points.Clear();
        Points.Add(handler);
        Points.Add(dog);
        Snapped.Clear();
        Snapped.Add(0);
        Relations.Clear();
        Relations.Add(new List<Relation>());
    }

    internal static void Wrap(Vec3 handler, Vec3 dog, List<(ulong Id, Vec3 Position)> pivots)
    {
        if (!s_ready || Points.Count < 2)
        {
            Reset(handler, dog);
            s_prevHandler = handler;
            s_prevDog = dog;
            s_ready = true;
            PathLength = Polyline(Points);
            return;
        }

        float jump = MathF.Max(
            SimMath.Len3(SimMath.Sub(s_prevHandler, handler)),
            SimMath.Len3(SimMath.Sub(s_prevDog, dog)));
        if (jump <= 1e-8f)
        {
            Points[0] = handler;
            Points[^1] = dog;
            PathLength = Polyline(Points);
            return;
        }

        int steps = Math.Min((int)(1f + (jump / Substep)), MaxSubsteps);
        for (int step = 0; step < steps; ++step)
        {
            float t = (step + 1f) / steps;
            Points[0] = SimMath.Lerp(s_prevHandler, handler, t);
            Points[^1] = SimMath.Lerp(s_prevDog, dog, t);
            Snap(pivots);
            RecalcSnapping();
        }

        Points[0] = handler;
        Points[^1] = dog;
        s_prevHandler = handler;
        s_prevDog = dog;
        PathLength = Polyline(Points);
    }

    static void RecalcSnapping()
    {
        List<int>? deletePoints = null;
        for (int segmentIndex = 1; segmentIndex < Snapped.Count; ++segmentIndex)
        {
            ulong pivot = Snapped[segmentIndex];
            if (pivot == 0)
            {
                continue;
            }

            Side side = Side.Unclear;
            if (segmentIndex < Relations.Count)
            {
                int relIndex = IndexOf(Relations[segmentIndex], pivot);
                if (relIndex >= 0)
                {
                    side = Relations[segmentIndex][relIndex].Side;
                }
            }

            if (ShouldUnsnap(side, segmentIndex))
            {
                deletePoints ??= new List<int>();
                deletePoints.Add(segmentIndex);
            }
        }

        if (deletePoints != null)
        {
            RemovePoints(deletePoints);
        }
    }

    static bool ShouldUnsnap(Side side, int segmentIndex)
    {
        if (segmentIndex <= 0 || segmentIndex + 1 >= Points.Count)
        {
            return false;
        }

        Vec2 first = SimMath.Sub2(SimMath.Ground(Points[segmentIndex]), SimMath.Ground(Points[segmentIndex - 1]));
        Vec2 second = SimMath.Sub2(SimMath.Ground(Points[segmentIndex + 1]), SimMath.Ground(Points[segmentIndex]));
        float firstLen = SimMath.Len2(first);
        float secondLen = SimMath.Len2(second);
        if (firstLen <= 1e-6f || secondLen <= 1e-6f)
        {
            return true;
        }

        Vec2 firstN = SimMath.Scale2(first, 1f / firstLen);
        Vec2 secondN = SimMath.Scale2(second, 1f / secondLen);
        if (SimMath.Dot2(firstN, secondN) < StuckDot)
        {
            return true;
        }

        float cross = SimMath.Cross2(first, second);
        return (side == Side.Left && cross > 0f) || (side == Side.Right && cross < 0f);
    }

    static void RemovePoints(List<int> indices)
    {
        indices.Sort();
        indices.Reverse();
        foreach (int p in indices)
        {
            if (p <= 0 || p >= Points.Count - 1 || p >= Snapped.Count || p >= Relations.Count)
            {
                continue;
            }

            Points.RemoveAt(p);
            ulong unsnappedPivot = Snapped[p];
            Snapped.RemoveAt(p);
            List<Relation> deletedRelations = Relations[p];
            Relations.RemoveAt(p);

            List<Relation> merged = Relations[p - 1];
            foreach (Relation rel in deletedRelations)
            {
                int existing = IndexOf(merged, rel.Pivot);
                if (rel.Pivot == unsnappedPivot)
                {
                    if (existing >= 0)
                    {
                        merged[existing] = rel;
                    }
                    else
                    {
                        merged.Add(rel);
                    }
                }
                else if (existing < 0)
                {
                    merged.Add(rel);
                }
            }
        }
    }

    static void Snap(List<(ulong Id, Vec3 Position)> pivots)
    {
        if (Points.Count < 2)
        {
            return;
        }

        PreserveWrapPoints(pivots);
        int last = Points.Count - 2;
        int[] ends = last == 0 ? new[] { 0 } : new[] { 0, last };
        List<(Vec3 Position, int Segment, ulong Pivot)> pending = new();
        foreach ((ulong id, Vec3 position) in pivots)
        {
            foreach (int segment in ends)
            {
                if (segment >= Snapped.Count || segment + 1 >= Points.Count)
                {
                    continue;
                }

                if (Snapped[segment] == id || (segment + 1 < Snapped.Count && Snapped[segment + 1] == id))
                {
                    continue;
                }

                Relation next = Relate(position, Points[segment], Points[segment + 1]);
                while (Relations.Count <= segment)
                {
                    Relations.Add(new List<Relation>());
                }

                int previous = IndexOf(Relations[segment], id);
                if (next.Side == Side.Unclear && previous >= 0)
                {
                    next.Side = Relations[segment][previous].Side;
                }

                if (previous < 0)
                {
                    next.Pivot = id;
                    Relations[segment].Add(next);
                    previous = Relations[segment].Count - 1;
                }

                if (previous >= 0 &&
                    CanSnap(next, Relations[segment][previous].Side, segment, position))
                {
                    pending.Add((position, segment, id));
                }
                else if (previous >= 0)
                {
                    Relation stored = Relations[segment][previous];
                    stored.Side = next.Side;
                    stored.Inside = next.Inside;
                    Relations[segment][previous] = stored;
                }
            }
        }

        pending.Sort((a, b) =>
        {
            if (a.Segment != b.Segment)
            {
                return b.Segment.CompareTo(a.Segment);
            }

            float da = SimMath.Len3(SimMath.Sub(a.Position, Points[a.Segment]));
            float db = SimMath.Len3(SimMath.Sub(b.Position, Points[b.Segment]));
            return db.CompareTo(da);
        });
        foreach ((Vec3 position, int segment, ulong pivot) in pending)
        {
            int at = segment + 1;
            if (at > Points.Count || segment >= Relations.Count || segment >= Snapped.Count)
            {
                continue;
            }

            Vec3 placed = new(
                position.X, position.Y, 0.5f * (Points[segment].Z + Points[segment + 1].Z));
            Points.Insert(at, placed);
            Relations.Insert(at, new List<Relation>(Relations[segment]));
            Snapped.Insert(at, pivot);
        }
    }

    static void PreserveWrapPoints(List<(ulong Id, Vec3 Position)> pivots)
    {
        if (Points.Count < 2)
        {
            return;
        }

        float endZ = 0.5f * (Points[0].Z + Points[^1].Z);
        for (int i = 1; i + 1 < Points.Count && i < Snapped.Count; ++i)
        {
            ulong id = Snapped[i];
            if (id == 0)
            {
                continue;
            }

            float x = Points[i].X;
            float y = Points[i].Y;
            foreach ((ulong pivotId, Vec3 position) in pivots)
            {
                if (pivotId != id)
                {
                    continue;
                }

                x = position.X;
                y = position.Y;
                break;
            }

            Points[i] = new Vec3(x, y, endZ);
        }
    }

    static bool CanSnap(Relation next, Side previousSide, int segment, Vec3 pivot)
    {
        if (!next.Inside || previousSide == Side.Unclear || next.Side == Side.Unclear ||
            next.Side == previousSide || segment + 1 >= Points.Count)
        {
            return false;
        }

        Vec2 start = SimMath.Ground(Points[segment]);
        Vec2 end = SimMath.Ground(Points[segment + 1]);
        Vec2 groundPivot = SimMath.Ground(pivot);
        float previous = SimMath.Len2(SimMath.Sub2(start, end));
        float wrapped = 0.5f * (
            SimMath.Len2(SimMath.Sub2(start, groundPivot)) +
            SimMath.Len2(SimMath.Sub2(end, groundPivot)));
        return wrapped <= previous;
    }

    static Relation Relate(Vec3 point, Vec3 start, Vec3 end)
    {
        Vec2 segment = SimMath.Sub2(SimMath.Ground(end), SimMath.Ground(start));
        Vec2 fromStart = SimMath.Sub2(SimMath.Ground(point), SimMath.Ground(start));
        Vec2 fromEnd = SimMath.Sub2(SimMath.Ground(point), SimMath.Ground(end));
        float segLen = SimMath.Len2(segment);
        Relation relation = default;
        relation.Side = Side.Unclear;
        if (segLen < 1e-6f || SimMath.Len2(fromStart) < 1e-6f || SimMath.Len2(fromEnd) < 1e-6f)
        {
            return relation;
        }

        Vec2 segN = SimMath.Scale2(segment, 1f / segLen);
        Vec2 startN = SimMath.Scale2(fromStart, 1f / SimMath.Len2(fromStart));
        Vec2 endN = SimMath.Scale2(fromEnd, 1f / SimMath.Len2(fromEnd));
        float side = SimMath.Cross2(segN, startN);
        relation.Side = MathF.Abs(side) < UnclearCross ? Side.Unclear : side > 0f ? Side.Right : Side.Left;
        relation.Inside = SimMath.Dot2(segN, startN) > 0f && SimMath.Dot2(segN, endN) < 0f;
        return relation;
    }

    static int IndexOf(List<Relation> list, ulong pivot)
    {
        for (int i = 0; i < list.Count; ++i)
        {
            if (list[i].Pivot == pivot)
            {
                return i;
            }
        }

        return -1;
    }

    static List<Vec3> BuildVisualWithEndpoints(ObjectHandle dog, ObjectHandle? kid)
    {
        List<Vec3> dense = BuildVisual();
        if (dense.Count < 2)
        {
            return dense;
        }

        // Resolve anatomical bone endpoints (falling back cleanly to world positions).
        Vec3 startPos = dense[0];
        if (s_fixedAnchor)
        {
            startPos = s_fixedAnchorPos;
            if (startPos.Z < 0.05f)
            {
                startPos = new Vec3(startPos.X, startPos.Y, startPos.Z + 0.17f);
            }
        }
        else if (kid != null)
        {
            if (kid.TryGetBoneWorldPose("leash_handle", out Vec3 handPos, out _))
            {
                startPos = handPos;
            }
            else
            {
                startPos = new Vec3(startPos.X, startPos.Y, startPos.Z + 0.55f);
            }
        }

        Vec3 endPos = dense[^1];
        if (dog.TryGetBoneWorldPose("collar_pivot", out Vec3 collarPos, out _))
        {
            endPos = collarPos;
        }
        else
        {
            endPos = new Vec3(endPos.X, endPos.Y, endPos.Z + 0.32f);
        }

        dense[0] = startPos;
        dense[^1] = endPos;

        float totalLen = Polyline(dense);
        float maxLen = MathF.Max(ActiveMaxLength, 0.5f);
        float ratio = Math.Clamp(totalLen / (maxLen * 0.85f), 0f, 1f);
        float sagFactor = 2.5f + ((0.001f - 2.5f) * ratio);
        float baseZ = MathF.Min(startPos.Z, endPos.Z) - 0.15f;
        float floorZ = MathF.Max(baseZ, 0.05f);

        // Interpolate Z between endpoints and apply Godot parabolic catenary droop.
        float accum = 0f;
        for (int i = 1; i + 1 < dense.Count; ++i)
        {
            Vec3 prev = dense[i - 1];
            Vec3 cur = dense[i];
            accum += SimMath.Len2(SimMath.Sub2(SimMath.Ground(cur), SimMath.Ground(prev)));
            float t = totalLen > 1e-4f ? Math.Clamp(accum / totalLen, 0f, 1f) : 0.5f;
            float linearZ = startPos.Z + ((endPos.Z - startPos.Z) * t);
            float droop = 4f * t * (1f - t) * sagFactor * 0.18f;
            float saggedZ = MathF.Max(linearZ - droop, floorZ);
            dense[i] = new Vec3(cur.X, cur.Y, saggedZ);
        }

        return dense;
    }

    static List<Vec3> BuildVisual()
    {
        List<Vec3> dense = new();
        if (Points.Count < 2)
        {
            return dense;
        }

        dense.Add(Points[0]);
        for (int i = 0; i + 1 < Points.Count; ++i)
        {
            Vec3 a = Points[i];
            Vec3 b = Points[i + 1];
            float d = SimMath.Len2(SimMath.Sub2(SimMath.Ground(b), SimMath.Ground(a)));
            int n = Math.Max((int)(d / VisualStep), 1);
            for (int j = 1; j <= n; ++j)
            {
                dense.Add(SimMath.Lerp(a, b, j / (float)n));
            }
        }

        return dense;
    }

    static void Forces(
        Vec3 handler, Vec3 dog, Vec3 dogMotion, Vec3 commandMotion, float dt, WalkTerrain terrain,
        ref Vec3 handlerDelta, ref Vec3 dogDelta)
    {
        if (Points.Count < 2 || dt <= 0f)
        {
            return;
        }

        Vec3 nearest = Points.Count <= 2 ? new Vec3(dog.X, dog.Y, 0f) : new Vec3(Points[1].X, Points[1].Y, 0f);
        Vec3 aim = new(nearest.X - handler.X, nearest.Y - handler.Y, 0f);
        float dirLen = SimMath.Len3(aim);
        Vec3 toDog = new(dog.X - handler.X, dog.Y - handler.Y, 0f);
        float toDogLen = SimMath.Len3(toDog);
        // A pivot on the kid makes the first segment ~0 while the rest of the rope is long.
        if (dirLen < 0.05f && toDogLen > 0.05f)
        {
            aim = toDog;
            dirLen = toDogLen;
        }

        Vec3 dir = dirLen > 1e-5f ? SimMath.Scale(aim, 1f / dirLen) : default;
        bool hasSubmission = WalkDrive.HasSubmission;
        WalkDriveValues drive = WalkDrive.Current;
        float maxLength = hasSubmission ? drive.LeashMax : MaxLength;
        float yankFall = hasSubmission ? drive.YankFall : YankFall;
        float springPower = hasSubmission ? drive.SpringPower : SpringPower;
        float catchUp = hasSubmission ? drive.CatchUpDistance : CatchUp;
        float catchRamp = hasSubmission ? drive.CatchUpRamp : CatchRamp;
        float kidWalk = hasSubmission ? drive.KidWalk : WalkMotion.KidWalkSpeed(terrain);
        float kidPullCap = hasSubmission ? drive.KidPullCap : WalkMotion.KidPullCap(terrain);
        float slideCap = hasSubmission ? drive.SlideCap : 0f;
        float pullBackPast = hasSubmission ? drive.PullBackPast : 0f;

        Vec3 flatMotion = new(dogMotion.X, dogMotion.Y, 0f);
        Vec3 flatCommand = new(commandMotion.X, commandMotion.Y, 0f);
        float along = dirLen > 1e-5f ? SimMath.Dot3(flatMotion, dir) / dt : 0f;
        float commandAlong = dirLen > 1e-5f ? SimMath.Dot3(flatCommand, dir) / dt : 0f;
        float dragging = MathF.Max(maxLength - LockingThreshold, 0.05f);
        bool was = s_limit;
        s_limit = PathLength >= dragging - LimitSlack;
        bool just = s_limit && !was;
        float factor = dragging > 1e-4f
            ? (PathLength / dragging - PullThreshold) / (1f - PullThreshold)
            : 0f;
        PullFactor = SimMath.Clamp(factor, 0f, 1f);
        bool externalStamina = hasSubmission && drive.UseStamina != 0;
        if (externalStamina)
        {
            s_stamina = Math.Clamp(drive.Stamina, 0f, StaminaMax);
            s_fallen = drive.Fallen != 0;
        }

        if (just && along >= yankFall)
        {
            s_fallen = true;
        }

        if (!externalStamina)
        {
            if (PullFactor >= 1f)
            {
                s_stamina = MathF.Max(s_stamina - (StaminaDrain * dt), 0f);
            }
            else if (PullFactor <= 0f)
            {
                float recover = SimMath.Len2(SimMath.Ground(SimMath.Sub(s_prevHandler, Points[0]))) > 0.05f
                    ? StaminaRecoverMove
                    : StaminaRecoverStill;
                s_stamina = MathF.Min(s_stamina + (recover * dt), StaminaMax);
                if (s_stamina > 0f)
                {
                    s_fallen = false;
                }
            }
        }

        Dragging = (s_fallen || s_stamina <= 0f) && PathLength > maxLength;
        bool hasStamina = !s_fallen && s_stamina > 0f;
        // A wrap is longer than the first segment. A straight rope uses the live gap.
        // Pull follows the commanded step so a straight run is not braked by a
        // velocity the leash already shortened.
        float ropeSpan = Points.Count > 2 ? MathF.Max(dirLen, PathLength) : dirLen;
        float kidSpeed = 0f;
        if (hasStamina && dirLen > 1e-5f && catchRamp > 1e-4f)
        {
            float slow = SimMath.Clamp((ropeSpan - catchUp) / catchRamp, 0f, 1f);
            kidSpeed = kidWalk * slow;
        }

        if (hasStamina && PullFactor > 0f && dirLen > 1e-5f)
        {
            float pullSpeed = MathF.Min(MathF.Max(commandAlong, 0f) * PullFactor, MathF.Max(kidPullCap, 0f));
            kidSpeed = MathF.Max(kidSpeed, pullSpeed);
        }

        if (kidSpeed > 0f && dirLen > 1e-5f)
        {
            handlerDelta = SimMath.Add(handlerDelta, SimMath.Scale(dir, MathF.Min(kidSpeed * dt, ropeSpan)));
        }

        float overshoot = PathLength - maxLength;
        if (Dragging && overshoot > 0f && dirLen > 1e-5f)
        {
            // The whole overshoot in one frame sent the kid to 20 m/s.
            float step = MathF.Min(overshoot, MathF.Max(kidPullCap, 1f) * dt);
            handlerDelta = SimMath.Add(handlerDelta, SimMath.Scale(dir, step));
        }

        if (slideCap > 0f)
        {
            float len = SimMath.Len2(new Vec2(handlerDelta.X, handlerDelta.Y));
            float cap = slideCap * dt;
            if (len > cap && len > 1e-6f)
            {
                handlerDelta = SimMath.Scale(handlerDelta, cap / len);
            }
        }

        if (pullBackPast > 0f && PathLength > pullBackPast && dirLen > 1e-5f)
        {
            handlerDelta = SimMath.Add(handlerDelta, SimMath.Scale(dir, PathLength - pullBackPast));
        }

        if (Points.Count >= 2)
        {
            Vec3 anchor = Points[^2];
            Vec3 toAnchor = new(anchor.X - dog.X, anchor.Y - dog.Y, 0f);
            float anchorLen = SimMath.Len3(toAnchor);
            if (anchorLen > 1e-5f)
            {
                float band = maxLength - LockingThreshold;
                float span = MathF.Max(LockingThreshold, 1e-4f);
                float slowdown = SimMath.Clamp((PathLength - band) / span, 0f, 1f);
                float excess = MathF.Max(PathLength - band, 0f);
                if (SpringDog(SimMath.Dot3(flatMotion, toAnchor), dt, PathLength, maxLength, excess))
                {
                    float springScale = Math.Clamp(dt * 60f, 0f, 4f);
                    dogDelta = SimMath.Add(
                        dogDelta,
                        SimMath.Scale(toAnchor, slowdown * excess * springPower * springScale / anchorLen));
                }
            }
        }
    }

    /// <summary>
    /// A straight run inside the max must not be braked. spring_power is tuned at 60 Hz.
    /// </summary>
    internal static bool SpringDog(float closing, float dt, float pathLength, float maxLength, float excess)
    {
        float gate = 0.15f * MathF.Max(dt, 1e-3f);
        bool away = closing < -gate;
        bool towardAnchor = closing > gate;
        if (away && pathLength > maxLength + 0.35f)
        {
            return true;
        }

        return towardAnchor && excess > 0f;
    }

    public static bool FrameStepHoldsStraightRun()
    {
        float dt = 1f / 30f;
        if (SpringDog(-0.001f, dt, 4f, 6f, 0f))
        {
            return false;
        }

        if (!SpringDog(-1f, dt, 7f, 6f, 1.5f))
        {
            return false;
        }

        if (!SpringDog(1f, dt, 5.8f, 6f, 0.3f))
        {
            return false;
        }

        float scale = Math.Clamp(dt * 60f, 0f, 4f);
        return scale > 1.9f && scale < 2.1f;
    }

    static float Polyline(List<Vec3> points)
    {
        float length = 0f;
        for (int i = 1; i < points.Count; ++i)
        {
            length += SimMath.Len3(SimMath.Sub(points[i], points[i - 1]));
        }

        return length;
    }

    static unsafe void WriteLine(List<Vec3> visual)
    {
        if (visual.Count < 2)
        {
            return;
        }

        if (s_lineId == 0)
        {
            ObjectHandle? existing = ObjectHandle.Find("Leash");
            if (existing != null)
            {
                s_lineId = existing.Id;
            }
            else if (Native.blunder_scene_create_object(
                         "Leash", 0f, 0f, 0.5f, 0f, 0f, 0f, 1f, 1f, 1f, 1f, out ulong created) ==
                     Native.Ok)
            {
                s_lineId = created;
            }
        }

        if (s_lineId == 0)
        {
            return;
        }

        float[] xyz = new float[visual.Count * 3];
        for (int i = 0; i < visual.Count; ++i)
        {
            xyz[i * 3] = visual[i].X;
            xyz[(i * 3) + 1] = visual[i].Y;
            xyz[(i * 3) + 2] = visual[i].Z;
        }

        fixed (float* ptr = xyz)
        {
            Native.blunder_line3d_set(
                s_lineId, 0, 1, s_ribbonWidth, s_colorR, s_colorG, s_colorB, 1f, visual.Count, ptr);
        }
    }

    public static bool StaminaBridgeHolds()
    {
        if (!Pulls(false, 1f) || Pulls(true, 5f) || Pulls(false, 0f))
        {
            return false;
        }

        if (!Drags(true, 1f, 7f, 6f) || !Drags(false, 0f, 7f, 6f) || Drags(false, 5f, 7f, 6f))
        {
            return false;
        }

        return true;
    }

    static bool Pulls(bool fallen, float stamina) => !fallen && stamina > 0f;

    static bool Drags(bool fallen, float stamina, float path, float max) =>
        (fallen || stamina <= 0f) && path > max;
}
