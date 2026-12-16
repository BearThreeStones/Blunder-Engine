namespace Blunder;

/// <summary>
/// Gameplay rope. The visible ribbon is a generic <c>Line3D</c>. Rules stay here.
/// </summary>
public static class LeashSim
{
    public const float MaxLength = 6f;
    public const float LockingThreshold = 0.5f;
    const float RibbonWidth = 0.03f;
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
    const float Substep = 0.2f;
    const int MaxSubsteps = 20;
    const float VisualStep = 0.1f;
    const float CatchUp = 2.5f;
    const float CatchRamp = 0.5f;
    const float ColorR = 1f;
    const float ColorG = 0.341333f;
    const float ColorB = 0.24f;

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

    public static float ActiveMaxLength =>
        WalkDrive.HasSubmission ? WalkDrive.Current.LeashMax : MaxLength;

    public static float PathLength { get; private set; }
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

        ObjectHandle? dog = WalkMotion.FirstInGroup("Chocomel");
        ObjectHandle? kid = WalkMotion.FirstInGroup("Pinda");
        if (dog == null || kid == null)
        {
            return;
        }

        Vec3 dogPos = dog.WorldPosition;
        Vec3 kidPos = kid.WorldPosition;
        Vec3 dogMotion = s_ready ? SimMath.Sub(dogPos, s_prevDog) : default;
        List<(ulong Id, Vec3 Position)> pivots = CollectPivots();
        Wrap(kidPos, dogPos, pivots);
        List<Vec3> visual = BuildVisual();
        WriteLine(visual);

        if (deltaTime <= 0f)
        {
            return;
        }

        WalkTerrain terrain = WalkDrive.HasSubmission ? WalkTerrain.None : WalkMotion.Probe(kidPos);
        Vec3 handlerDelta = default;
        Vec3 dogDelta = default;
        Forces(kidPos, dogPos, dogMotion, deltaTime, terrain, ref handlerDelta, ref dogDelta);
        Apply(kid, handlerDelta);
        Apply(dog, dogDelta);
        if (SimMath.Len3(handlerDelta) > 1e-6f || SimMath.Len3(dogDelta) > 1e-6f)
        {
            Wrap(kid.WorldPosition, dog.WorldPosition, pivots);
            WriteLine(BuildVisual());
        }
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
        foreach (ObjectHandle pivot in ObjectHandle.FindObjectsInGroup("LeashPivots"))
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

    static void Wrap(Vec3 handler, Vec3 dog, List<(ulong Id, Vec3 Position)> pivots)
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
        }

        Points[0] = handler;
        Points[^1] = dog;
        s_prevHandler = handler;
        s_prevDog = dog;
        PathLength = Polyline(Points);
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
        Vec3 handler, Vec3 dog, Vec3 dogMotion, float dt, WalkTerrain terrain,
        ref Vec3 handlerDelta, ref Vec3 dogDelta)
    {
        if (Points.Count < 2)
        {
            return;
        }

        Vec3 nearest = Points.Count <= 2 ? new Vec3(dog.X, dog.Y, 0f) : new Vec3(Points[1].X, Points[1].Y, 0f);
        Vec3 dir = new(nearest.X - handler.X, nearest.Y - handler.Y, 0f);
        float dirLen = SimMath.Len3(dir);
        if (dirLen > 1e-5f)
        {
            dir = SimMath.Scale(dir, 1f / dirLen);
        }
        else
        {
            dir = default;
        }

        bool hasSubmission = WalkDrive.HasSubmission;
        WalkDriveValues drive = WalkDrive.Current;
        float maxLength = hasSubmission ? drive.LeashMax : MaxLength;
        float yankFall = hasSubmission ? drive.YankFall : YankFall;
        float springPower = hasSubmission ? drive.SpringPower : SpringPower;
        float catchUp = hasSubmission ? drive.CatchUpDistance : CatchUp;
        float catchRamp = hasSubmission ? drive.CatchUpRamp : CatchRamp;
        float kidWalk = hasSubmission ? drive.KidWalk : WalkMotion.KidWalkSpeed(terrain);
        float kidPullCap = hasSubmission ? drive.KidPullCap : WalkMotion.KidPullCap(terrain);

        float along = dirLen > 1e-5f
            ? SimMath.Dot3(new Vec3(dogMotion.X, dogMotion.Y, 0f), dir) / dt
            : 0f;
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
        if (hasStamina && dirLen > 1e-5f)
        {
            float slow = catchRamp > 1e-5f
                ? SimMath.Clamp((dirLen - catchUp) / catchRamp, 0f, 1f)
                : (dirLen > catchUp ? 1f : 0f);
            float extra = MathF.Max(dirLen - catchUp, 0f);
            float walk = MathF.Min(kidWalk * slow * dt, extra);
            handlerDelta = SimMath.Add(handlerDelta, SimMath.Scale(dir, walk));
            if (PullFactor > 0f)
            {
                float pull = MathF.Min(MathF.Max(along, 0f) * PullFactor, kidPullCap);
                handlerDelta = SimMath.Add(handlerDelta, SimMath.Scale(dir, pull * dt));
            }
        }

        float overshoot = PathLength - maxLength;
        if (Dragging && overshoot > 0f && dirLen > 1e-5f)
        {
            handlerDelta = SimMath.Add(handlerDelta, SimMath.Scale(dir, overshoot));
        }

        if (Points.Count >= 2)
        {
            Vec3 anchor = Points[^2];
            Vec3 toAnchor = new(anchor.X - dog.X, anchor.Y - dog.Y, 0f);
            float anchorLen = SimMath.Len3(toAnchor);
            Vec3 motion = new(dogMotion.X, dogMotion.Y, 0f);
            if (anchorLen > 1e-5f && SimMath.Dot3(motion, toAnchor) < 0f)
            {
                float band = maxLength - LockingThreshold;
                float span = MathF.Max(LockingThreshold, 1e-4f);
                float slowdown = SimMath.Clamp((PathLength - band) / span, 0f, 1f);
                float excess = MathF.Max(PathLength - band, 0f);
                dogDelta = SimMath.Add(
                    dogDelta, SimMath.Scale(toAnchor, slowdown * excess * springPower / anchorLen));
            }
        }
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
                s_lineId, 0, 1, RibbonWidth, ColorR, ColorG, ColorB, 1f, visual.Count, ptr);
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
