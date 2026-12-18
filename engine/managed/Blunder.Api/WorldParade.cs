namespace Blunder;

/// <summary>
/// Birds, carp, collectibles, snowman, gate, and menu/ending shots.
/// The C# rules own item and gate state. This only keeps the Play-visible motion.
/// </summary>
public static class WorldParade
{
    enum BirdState { None, Idle, Flying, Waiting }

    struct Bird
    {
        public string Name;
        public int Type;
        public Vec3 Rest;
        public Quat RestRotation;
        public BirdState State;
        public float Timer;
        public float Idle;
        public bool Visible;
        public ulong Id;
    }

    struct Item
    {
        public string Name;
        public int ItemId;
        public Vec3 Rest;
        public Quat RestRotation;
        public int State;
        public ulong Id;
    }

    static bool s_ready;
    static bool s_statusDirty;
    static Bird[] s_birds = Array.Empty<Bird>();
    static Item[] s_items = Array.Empty<Item>();
    static ulong s_snowman;
    static ulong s_gate;
    static bool s_gateOpened;
    static bool s_hat;
    static bool s_nose;
    static bool s_cane;
    static bool s_arm;
    static ulong s_menu;
    static ulong s_ending;
    static readonly Vec3[] CarpRoots =
    {
        new(5.88821f, -58.857f, -0.412519f),
        new(-9.63195f, -51.8402f, -0.470141f),
    };
    static readonly ulong[] Carp = new ulong[2];
    static readonly float[] CarpProgress = { 0f, 4f };
    static Vec3[] s_path = Array.Empty<Vec3>();
    static float s_pathLength;

    public static bool ConsumeStatusDirty()
    {
        bool dirty = s_statusDirty;
        s_statusDirty = false;
        return dirty;
    }

    public static void Tick(float deltaTime, bool paused)
    {
        if (!Native.IsRegistered)
        {
            return;
        }

        ObjectHandle? actor = WalkMotion.FirstInGroup("Pinda") ?? WalkMotion.FirstInGroup("Chocomel");
        if (actor == null)
        {
            return;
        }

        Ensure();
        if (!paused)
        {
            TickBirds(actor.WorldPosition, deltaTime);
            TickCarp(deltaTime);
            TickItems(actor, deltaTime);
            TickGate(actor.WorldPosition);
        }

        DrawProxies();
        ApplyShots(deltaTime);
    }

    static void Ensure()
    {
        if (s_ready)
        {
            return;
        }

        s_birds = BuildBirds();
        foreach (ref Bird bird in s_birds.AsSpan())
        {
            bird.Id = Spawn(bird.Name, bird.Rest, bird.RestRotation, new Vec3(1f, 1f, 1f));
            if (bird.Id != 0)
            {
                ObjectHandle.GetOrCreate(bird.Id).AddGroup("Bird");
            }
        }

        s_items = new Item[]
        {
            ItemOf("PR-branch", 11, 4.5383f, -4.83713f, 0.061339f),
            ItemOf("PR-tennis_ball", 12, 50.605f, -11.0667f, 0.00171831f),
            ItemOf("PR-traffic_cone", 14, 5.6118f, -51.3314f, -0.031971f),
            ItemOf("PR-shovel", 13, -55.0897f, -41.6553f, 0.00752313f),
        };
        foreach (ref Item item in s_items.AsSpan())
        {
            item.Id = Spawn(item.Name, item.Rest, item.RestRotation, new Vec3(1f, 1f, 1f));
            if (item.Id != 0)
            {
                ObjectHandle.GetOrCreate(item.Id).AddGroup("Collectible");
            }
        }

        s_snowman = Spawn("PR-snowman", default, Quat.Identity, new Vec3(1f, 1f, 1f));
        s_gate = Spawn(
            "PR-fence_gate", new Vec3(40.46143f, -29.34391f, 0f),
            new Quat(0f, 0f, -0.4226183f, 0.9063078f), new Vec3(1f, 1f, 1f));
        s_menu = Spawn(
            "MenuCamera", new Vec3(-2.98379f, -11.7731f, 9.87295f),
            new Quat(-0.3246361f, 0f, 0f, 0.945839f), new Vec3(1f, 1f, 1f));
        s_ending = Spawn(
            "EndingCamera", new Vec3(0.283139f, -13.3033f, 10.6973f),
            new Quat(-0.3519645f, 0f, 0f, 0.9360133f), new Vec3(1f, 1f, 1f));
        BakePath();
        Carp[0] = Spawn("Carp", CarpRoots[0], Quat.Identity, new Vec3(1f, 1f, 1f));
        Carp[1] = Spawn("Carp2", CarpRoots[1], Quat.Identity, new Vec3(1f, 1f, 1f));
        s_ready = true;
    }

    static void TickBirds(Vec3 choc, float dt)
    {
        for (int i = 0; i < s_birds.Length; ++i)
        {
            Bird bird = s_birds[i];
            if (bird.Id == 0)
            {
                continue;
            }

            ObjectHandle host = ObjectHandle.GetOrCreate(bird.Id);
            bird.Timer -= dt;
            Vec3 pos = host.WorldPosition;
            float dist = SimMath.Len2(new Vec2(pos.X - choc.X, pos.Y - choc.Y));
            if (bird.State == BirdState.None && bird.Timer <= 0f)
            {
                bird.State = BirdState.Idle;
                bird.Visible = true;
                bird.Timer = 2f;
            }
            else if (bird.State == BirdState.Idle && dist < 4f)
            {
                bird.State = BirdState.Flying;
                bird.Timer = 1.2f;
                Vec3 away = new(pos.X - choc.X, pos.Y - choc.Y, 0f);
                if (SimMath.Len3(away) < 1e-4f)
                {
                    away = new Vec3(1f, 0f, 0f);
                }

                host.Rotation = Quat.AngleAxis(MathF.Atan2(away.Y, away.X), new Vec3(0f, 0f, 1f));
            }
            else if (bird.State == BirdState.Idle && bird.Timer <= 0f)
            {
                bird.Idle = (bird.Idle + 0.37f) % 1f;
                bird.Timer = 2f;
            }
            else if (bird.State == BirdState.Flying)
            {
                host.WorldPosition = SimMath.Add(pos, new Vec3(0f, 0f, 1.6f * dt));
                if (bird.Timer <= 0f)
                {
                    bird.State = BirdState.Waiting;
                    bird.Visible = false;
                    bird.Timer = 30f;
                }
            }
            else if (bird.State == BirdState.Waiting)
            {
                if (dist < 15f)
                {
                    bird.Timer = 30f;
                }

                if (bird.Timer <= 0f)
                {
                    bird.State = BirdState.Idle;
                    bird.Visible = true;
                    bird.Timer = 2f;
                    host.WorldPosition = bird.Rest;
                    host.Rotation = bird.RestRotation;
                }
            }

            s_birds[i] = bird;
        }
    }

    static void TickCarp(float dt)
    {
        if (s_path.Length < 2 || s_pathLength <= 1e-4f)
        {
            return;
        }

        for (int i = 0; i < Carp.Length; ++i)
        {
            if (Carp[i] == 0)
            {
                continue;
            }

            CarpProgress[i] += -0.2f * dt;
            Vec3 local = Sample(CarpProgress[i]);
            ObjectHandle carp = ObjectHandle.GetOrCreate(Carp[i]);
            carp.WorldPosition = SimMath.Add(CarpRoots[i], local);
        }
    }

    static void TickItems(ObjectHandle actor, float dt)
    {
        _ = dt;
        for (int i = 0; i < s_items.Length; ++i)
        {
            Item restored = s_items[i];
            int persisted = PersistedState(restored.ItemId);
            if (restored.State == 0 && persisted != 0)
            {
                restored.State = persisted;
                if (persisted == 2)
                {
                    NotePlaced(restored.ItemId);
                }

                s_items[i] = restored;
            }
        }

        int held = -1;
        for (int i = 0; i < s_items.Length; ++i)
        {
            if (s_items[i].State == 1)
            {
                held = i;
            }
        }

        Vec3 actorPos = actor.WorldPosition;
        for (int i = 0; i < s_items.Length; ++i)
        {
            Item item = s_items[i];
            if (item.Id == 0)
            {
                continue;
            }

            ObjectHandle host = ObjectHandle.GetOrCreate(item.Id);
            if (item.State == 0)
            {
                float d = SimMath.Len2(new Vec2(item.Rest.X - actorPos.X, item.Rest.Y - actorPos.Y));
                if (d < 1.4f && held < 0)
                {
                    item.State = 1;
                    held = i;
                    PublishItem(item.ItemId, 1);
                    Native.blunder_label3d_show(actor.Id, "TREAT", 1.45f, 2f);
                }
            }

            if (item.State == 1)
            {
                host.WorldPosition = SimMath.Add(actorPos, new Vec3(0f, 0f, 1.1f));
            }
            else if (item.State == 0)
            {
                host.WorldPosition = item.Rest;
            }

            s_items[i] = item;
        }

        if (s_snowman == 0 || held < 0)
        {
            return;
        }

        Vec3 snow = ObjectHandle.GetOrCreate(s_snowman).WorldPosition;
        float snowDist = SimMath.Len2(new Vec2(snow.X - actorPos.X, snow.Y - actorPos.Y));
        if (snowDist >= 2.2f)
        {
            return;
        }

        Item placed = s_items[held];
        placed.State = 2;
        PublishItem(placed.ItemId, 2);
        NotePlaced(placed.ItemId);
        Vec3 place = snow;
        if (placed.ItemId == 14) place = SimMath.Add(place, new Vec3(0f, 0f, 1.5f));
        else if (placed.ItemId == 12) place = SimMath.Add(place, new Vec3(0f, 0f, 1.1f));
        else if (placed.ItemId == 13) place = SimMath.Add(place, new Vec3(0.35f, 0f, 0.7f));
        else place = SimMath.Add(place, new Vec3(-0.35f, 0f, 0.7f));
        ObjectHandle.GetOrCreate(placed.Id).WorldPosition = place;
        s_items[held] = placed;
        if (s_hat && s_nose && s_cane && s_arm)
        {
            Native.blunder_game_shell_command(1, 0f);
            Native.blunder_label3d_show(s_snowman, "FIREWORKS", 1.8f, 4f);
        }
    }

    static void TickGate(Vec3 actor)
    {
        if (GameStatus.GateOpened)
        {
            s_gateOpened = true;
        }

        if (s_gate == 0 || s_gateOpened)
        {
            return;
        }

        Vec3 gate = ObjectHandle.GetOrCreate(s_gate).WorldPosition;
        float d = SimMath.Len2(new Vec2(gate.X - actor.X, gate.Y - actor.Y));
        if (d < 3f)
        {
            s_gateOpened = true;
            if (!GameStatus.GateOpened)
            {
                GameStatus.GateOpened = true;
                s_statusDirty = true;
            }
        }
    }

    static int PersistedState(int itemId)
    {
        ItemState state = GameStatus.GetItem((InteractableId)itemId);
        return state == ItemState.Held ? 1 : state == ItemState.Placed ? 2 : 0;
    }

    static void PublishItem(int itemId, int state)
    {
        ItemState next = state == 1
            ? ItemState.Held
            : state == 2 ? ItemState.Placed : ItemState.None;
        if (GameStatus.GetItem((InteractableId)itemId) == next)
        {
            return;
        }

        GameStatus.SetItemState((InteractableId)itemId, next);
        s_statusDirty = true;
    }

    static void NotePlaced(int itemId)
    {
        if (itemId == 14)
        {
            s_hat = true;
        }
        else if (itemId == 12)
        {
            s_nose = true;
        }
        else if (itemId == 13)
        {
            s_cane = true;
        }
        else if (itemId == 11)
        {
            s_arm = true;
        }
    }

    static void DrawProxies()
    {
        foreach (Bird bird in s_birds)
        {
            if (!bird.Visible || bird.Id == 0)
            {
                continue;
            }

            Vec3 color = bird.Type == 1
                ? new Vec3(0.85f, 0.55f, 0.2f)
                : bird.Type == 2 ? new Vec3(0.35f, 0.55f, 0.9f) : new Vec3(0.45f, 0.75f, 0.35f);
            Draw.WireBox(ObjectHandle.GetOrCreate(bird.Id).WorldPosition, new Vec3(0.18f, 0.18f, 0.12f), color);
        }

        foreach (Item item in s_items)
        {
            if (item.Id == 0)
            {
                continue;
            }

            Vec3 color = item.State == 1 ? new Vec3(1f, 0.9f, 0.2f) : new Vec3(0.7f, 0.55f, 0.3f);
            Draw.WireBox(ObjectHandle.GetOrCreate(item.Id).WorldPosition, new Vec3(0.25f, 0.25f, 0.25f), color);
        }
    }

    static void ApplyShots(float dt)
    {
        if (Native.blunder_game_shell_get_state(out int screen, out int ending, out float blend) != Native.Ok)
        {
            return;
        }

        ulong shot = 0;
        if (screen == 0)
        {
            shot = s_menu;
            blend = 1f;
        }
        else if (ending != 0)
        {
            Native.blunder_game_shell_command(0, dt);
            Native.blunder_game_shell_get_state(out _, out _, out blend);
            shot = s_ending;
        }

        if (shot == 0 || CameraRig.CameraId == 0)
        {
            return;
        }

        ObjectHandle camera = ObjectHandle.GetOrCreate(CameraRig.CameraId);
        ObjectHandle pose = ObjectHandle.GetOrCreate(shot);
        float t = SimMath.Clamp(blend, 0f, 1f);
        camera.Position = SimMath.Lerp(camera.Position, pose.Position, t);
        camera.Rotation = pose.Rotation;
        Native.blunder_camera_set_view(camera.Id, 25f, 0.1f, 100f, 0, 0f, 2f, 0f);
    }

    static ulong Spawn(string name, Vec3 position, Quat rotation, Vec3 scale)
    {
        ObjectHandle? existing = ObjectHandle.Find(name);
        if (existing != null)
        {
            return existing.Id;
        }

        if (Native.blunder_scene_create_object(
                name, position.X, position.Y, position.Z, rotation.X, rotation.Y, rotation.Z,
                rotation.W, scale.X, scale.Y, scale.Z, out ulong id) != Native.Ok)
        {
            return 0;
        }

        return id;
    }

    static Item ItemOf(string name, int id, float x, float y, float z) =>
        new()
        {
            Name = name,
            ItemId = id,
            Rest = new Vec3(x, y, z),
            RestRotation = Quat.Identity,
        };

    static void BakePath()
    {
        (Vec3 P, Vec3 In, Vec3 Out)[] curve =
        {
            (new(0f, 0f, 0f), new(2.07864f, -0.446915f, 0f), new(-2.07864f, 0.446915f, 0f)),
            (new(-2f, 6f, 0f), new(-3.57685f, -3.40837f, 0.11084f), new(3.57685f, 3.40837f, -0.11084f)),
            (new(10.5603f, 5.05067f, -0.000983238f), new(-3.4663f, -1.38939f, -0.000237465f), new(3.4663f, 1.38939f, 0.000237465f)),
            (new(7.58647f, 9.07838f, 0f), new(2.1728f, 0.0428791f, 0f), new(-2.1728f, -0.0428791f, 0f)),
            (new(3.10245f, 6.87525f, -0.000976562f), new(1.42218f, 2.37738f, 0f), new(-1.42218f, -2.37738f, 0f)),
            (new(3.88002f, 2.57267f, 0.0209961f), new(0f, 2f, 0f), new(0f, -2f, 0f)),
        };
        List<Vec3> samples = new();
        for (int i = 0; i < curve.Length; ++i)
        {
            var a = curve[i];
            var b = curve[(i + 1) % curve.Length];
            Vec3 p0 = a.P;
            Vec3 p1 = SimMath.Add(a.P, a.Out);
            Vec3 p2 = SimMath.Add(b.P, b.In);
            Vec3 p3 = b.P;
            for (int s = 0; s < 16; ++s)
            {
                if (i > 0 && s == 0)
                {
                    continue;
                }

                float t = s / 16f;
                float u = 1f - t;
                Vec3 p = SimMath.Add(
                    SimMath.Add(SimMath.Scale(p0, u * u * u), SimMath.Scale(p1, 3f * u * u * t)),
                    SimMath.Add(SimMath.Scale(p2, 3f * u * t * t), SimMath.Scale(p3, t * t * t)));
                if (samples.Count > 0)
                {
                    s_pathLength += SimMath.Len3(SimMath.Sub(p, samples[^1]));
                }

                samples.Add(p);
            }
        }

        if (samples.Count >= 2)
        {
            s_pathLength += SimMath.Len3(SimMath.Sub(samples[0], samples[^1]));
        }

        s_path = samples.ToArray();
    }

    static Vec3 Sample(float progress)
    {
        if (s_path.Length == 0)
        {
            return default;
        }

        float d = progress % s_pathLength;
        if (d < 0f)
        {
            d += s_pathLength;
        }

        float acc = 0f;
        for (int i = 0; i < s_path.Length; ++i)
        {
            Vec3 a = s_path[i];
            Vec3 b = s_path[(i + 1) % s_path.Length];
            float seg = SimMath.Len3(SimMath.Sub(b, a));
            if (acc + seg >= d || i + 1 == s_path.Length)
            {
                float t = seg > 1e-5f ? (d - acc) / seg : 0f;
                return SimMath.Lerp(a, b, SimMath.Clamp(t, 0f, 1f));
            }

            acc += seg;
        }

        return s_path[^1];
    }

    static Bird[] BuildBirds() => new Bird[]
    {
        BirdAt("bird_42", 1, 5.95449f, 3.0935f, 1.12779f),
        BirdAt("bird_02", 2, 5.37397f, 4.14034f, 1.12368f),
        BirdAt("bird_03", 3, 46.8805f, -6.48984f, 0.0403282f),
        BirdAt("bird_04", 3, 47.927f, -7.73416f, 0.0347065f),
        BirdAt("bird_01", 1, 48.8959f, -0.684735f, 0.0235421f),
        BirdAt("bird_05", 2, 34.6887f, 5.09787f, 0.0275121f),
        BirdAt("bird_07", 2, 52.3428f, -13.5212f, 0.0195026f),
        BirdAt("bird_08", 2, 54.8644f, -12.5792f, 0.0133803f),
        BirdAt("bird_09", 1, 58.1598f, -16.7914f, 0.0276783f),
        BirdAt("bird_10", 1, 49.7216f, -17.6117f, 0.0174873f),
        BirdAt("bird_11", 1, 62.8644f, -28.7052f, 4.78805f),
        BirdAt("bird_06", 3, 4.50827f, 2.25655f, 0.0151281f),
        BirdAt("bird_12", 1, -7.25125f, -8.31692f, 0.0406492f),
        BirdAt("bird_13", 1, -7.7967f, -6.55096f, 0.0174875f),
        BirdAt("bird_14", 2, -13.7326f, -11.2455f, 0.0133801f),
        BirdAt("bird_15", 3, 6.98502f, -2.76751f, 0.0552543f),
        BirdAt("bird_16", 3, -15.8753f, -1.27345f, 0.125504f),
        BirdAt("bird_17", 3, -14.838f, 0.324103f, 0.143178f),
        BirdAt("bird_18", 2, 2.51436f, -36.0915f, 0.0155253f),
        BirdAt("bird_19", 1, 13.6797f, -27.2703f, 0.43984f),
        BirdAt("bird_20", 2, 53.1717f, -25.5515f, 2.43743f),
        BirdAt("bird_21", 2, -23.9227f, -54.5934f, 0.0644646f),
        BirdAt("bird_22", 3, -13.9897f, -56.2005f, 0.0558373f),
        BirdAt("bird_23", 3, -16.9054f, -56.9061f, 0.111835f),
        BirdAt("bird_24", 1, -25.8737f, -44.7265f, 0.0275152f),
        BirdAt("bird_25", 2, -21.976f, -47.1986f, 0.138199f),
        BirdAt("bird_26", 2, -54.8215f, -10.0771f, 0.120839f),
        BirdAt("bird_27", 3, -48.822f, -13.3056f, 0.18778f),
        BirdAt("bird_28", 1, 29.2435f, -24.236f, 0.0174878f),
        BirdAt("bird_29", 1, 32.5153f, -23.5027f, 0.117606f),
        BirdAt("bird_30", 3, 23.4831f, -58.759f, 0.0316465f),
        BirdAt("bird_31", 3, 25.2234f, -58.8851f, 0.0280012f),
        BirdAt("bird_32", 2, 23.3032f, -61.9639f, 0.0271144f),
        BirdAt("bird_33", 1, 28.1076f, -54.9911f, 0.0195988f),
        BirdAt("bird_34", 1, -37.7753f, -61.9436f, -0.0442712f),
        BirdAt("bird_35", 2, -34.1151f, -64.2298f, -0.0737801f),
        BirdAt("bird_36", 2, -32.4585f, -65.8347f, -0.0522306f),
        BirdAt("bird_37", 3, -60.0966f, -66.9684f, 2.64209f),
        BirdAt("bird_38", 1, -71.7505f, -32.1082f, -0.212137f),
        BirdAt("bird_39", 3, -70.0253f, -29.1963f, 1.87039f),
        BirdAt("bird_40", 1, -46.3247f, -27.2206f, 0.011653f),
    };

    static Bird BirdAt(string name, int type, float x, float y, float z) =>
        new()
        {
            Name = name,
            Type = type,
            Rest = new Vec3(x, y, z),
            RestRotation = Quat.Identity,
            Timer = (Hash(name) % 80) / 100f,
            Visible = true,
        };

    static uint Hash(string name)
    {
        uint h = 2166136261u;
        foreach (char c in name)
        {
            h ^= c;
            h *= 16777619u;
        }

        return h;
    }
}
