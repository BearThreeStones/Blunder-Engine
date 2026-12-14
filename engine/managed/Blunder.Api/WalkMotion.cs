namespace Blunder;

public enum WalkTerrain
{
    None = 0,
    Snow = 1,
    Ice = 2,
}

/// <summary>
/// Dog walk speeds that used to live on the engine. Straight 5.5, full turn 0.75,
/// pull 3, push 2. Kid walk 3 / snow 2 / ice 0.
/// </summary>
public static class WalkMotion
{
    public const float DogSpeed = 5.5f;
    public const float DogSpeedPulling = 3f;
    public const float DogSpeedPushing = 2f;
    public const float DogAccel = 4.8f;
    public const float DogAccelIce = 1f;
    public const float TurnAngle = 1.2f;
    public const float TurnFull = 0.75f;
    public const float RotationStep = 1.5f;
    public const float RotationAccel = 15f;
    public const float WalkMatch = 0.85f;
    public const float RunFactor = 14f / 20f;
    public const float TrotFactor = 5f / 20f;
    public const float MoveGate = 0.2f;
    public const float PushReach = 1f;
    public const float PushDot = 0.8f;
    public const float KidNotWalking = 2.1f;
    public const float KidWalkGround = 3f;
    public const float KidWalkSnow = 2f;
    public const float KidWalkIce = 0f;
    public const float KidPullGround = 4f;
    public const float KidPullSnow = 1.5f;
    public const float KidPullIce = 10f;

    static Vec2 s_plan;
    static Vec2 s_heading = new(1f, 0f);

    public static float KidWalkSpeed(WalkTerrain terrain) =>
        terrain switch
        {
            WalkTerrain.Snow => KidWalkSnow,
            WalkTerrain.Ice => KidWalkIce,
            _ => KidWalkGround,
        };

    public static float KidPullCap(WalkTerrain terrain) =>
        terrain switch
        {
            WalkTerrain.Snow => KidPullSnow,
            WalkTerrain.Ice => KidPullIce,
            _ => KidPullGround,
        };

    public static float SpeedCap(
        float leashLength, float leashMax, float locking, float kidDistance,
        Vec2 stick, Vec2 toKid, float kidSpeed)
    {
        float stickLen = SimMath.Len2(stick);
        bool moving = stickLen * DogSpeed >= MoveGate;
        float toward = 0f;
        if (kidDistance > 1e-4f && stickLen > 1e-4f)
        {
            toward = SimMath.Dot2(
                SimMath.Scale2(toKid, 1f / kidDistance), SimMath.Scale2(stick, 1f / stickLen));
        }

        if (moving && kidDistance < PushReach && toward > PushDot)
        {
            return DogSpeedPushing;
        }

        if (moving && leashLength > leashMax - locking && kidSpeed <= KidNotWalking)
        {
            return DogSpeedPulling;
        }

        return DogSpeed;
    }

    public static void Tick(float deltaTime)
    {
        if (!Native.IsRegistered || deltaTime <= 0f)
        {
            return;
        }

        float dt = MathF.Min(deltaTime, 0.05f);
        ObjectHandle? dog = FirstInGroup("Chocomel");
        CharacterController? controller = dog?.CharacterController;
        if (dog == null || controller == null)
        {
            return;
        }

        Vec2 stick;
        try
        {
            stick = Input.GetMove();
        }
        catch (InvalidOperationException)
        {
            return;
        }
        WalkTerrain terrain = Probe(dog.WorldPosition);
        ObjectHandle? kid = FirstInGroup("Pinda");
        float kidDistance = 1e9f;
        Vec2 toKid = default;
        float kidSpeed = 0f;
        if (kid != null)
        {
            Vec3 kidPos = kid.WorldPosition;
            Vec3 dogPos = dog.WorldPosition;
            toKid = new Vec2(kidPos.X - dogPos.X, kidPos.Y - dogPos.Y);
            kidDistance = SimMath.Len2(toKid);
            CharacterController? kidController = kid.CharacterController;
            if (kidController != null)
            {
                Vec3 velocity = kidController.Velocity;
                kidSpeed = SimMath.Len2(new Vec2(velocity.X, velocity.Y));
            }
        }

        float cap = SpeedCap(
            LeashSim.PathLength, LeashSim.MaxLength, LeashSim.LockingThreshold,
            kidDistance, stick, toKid, kidSpeed);
        Step(stick, cap, dt, terrain, out Vec2 moved, out float speed, out float gait, out float walkScale);
        float vz = controller.Velocity.Z;
        if (controller.IsOnFloor)
        {
            if (vz < 0f)
            {
                vz = 0f;
            }
        }
        else
        {
            vz -= 9.81f * dt;
        }

        controller.Velocity = new Vec3(moved.X, moved.Y, vz);
        Vec3 delta = new(moved.X * dt, moved.Y * dt, vz * dt);
        if (Native.blunder_character_controller_move_displacement(
                dog.Id, delta.X, delta.Y, delta.Z) != Native.Ok)
        {
            Vec3 world = dog.WorldPosition;
            dog.WorldPosition = SimMath.Add(world, delta);
        }

        ApplyGait(dog, speed, cap, gait, walkScale);
    }

    public static WalkTerrain Probe(Vec3 position)
    {
        Vec3 origin = new(position.X, position.Y, position.Z + 3f);
        if (!Physics.Raycast(origin, new Vec3(0f, 0f, -1f), 5f, 0xFFFFFFFFu, true, out PhysicsHit hit) ||
            !hit.IsArea)
        {
            return WalkTerrain.None;
        }

        bool snow = false;
        foreach (string group in hit.Groups)
        {
            if (group == "TerrainIce")
            {
                return WalkTerrain.Ice;
            }

            if (group == "TerrainSnow")
            {
                snow = true;
            }
        }

        return snow ? WalkTerrain.Snow : WalkTerrain.None;
    }

    static void Step(
        Vec2 stick, float cap, float dt, WalkTerrain terrain, out Vec2 moved, out float speed,
        out float gait, out float walkScale)
    {
        float stickLen = SimMath.Len2(stick);
        Vec2 stickDir = stickLen > 1e-5f ? SimMath.Scale2(stick, 1f / stickLen) : s_heading;
        float angle = 0f;
        if (SimMath.Len2(s_plan) < MoveGate && stickLen > 1e-5f)
        {
            s_heading = stickDir;
        }
        else if (stickLen > 1e-5f)
        {
            angle = MathF.Atan2(
                (s_heading.X * stickDir.Y) - (s_heading.Y * stickDir.X), SimMath.Dot2(s_heading, stickDir));
            float clamped = SimMath.Clamp(angle, -RotationStep, RotationStep);
            Vec2 aimed = Rotate(s_heading, clamped);
            float alpha = MathF.Min(RotationAccel * MathF.Max(dt, 0f), 1f);
            Vec2 mixed = SimMath.Add2(s_heading, SimMath.Scale2(SimMath.Sub2(aimed, s_heading), alpha));
            if (SimMath.Len2(mixed) > 1e-5f)
            {
                s_heading = SimMath.Norm2(mixed);
            }
        }

        float turn = 1f + ((TurnFull - 1f) * SimMath.Clamp(MathF.Abs(angle) / TurnAngle, 0f, 1f));
        Vec2 target = SimMath.Scale2(stickDir, stickLen * cap);
        s_plan = Integrate(s_plan, target, terrain, dt);
        float planLen = SimMath.Len2(s_plan);
        speed = planLen * turn;
        moved = planLen > 1e-5f ? SimMath.Scale2(s_plan, speed / planLen) : default;
        bool moving = speed >= MoveGate;
        bool plain = MathF.Abs(cap - DogSpeed) < 1e-3f;
        gait = 0f;
        if (moving)
        {
            float factor = cap <= 1e-5f ? 0f : SimMath.Clamp(speed / cap, 0f, 1f);
            gait = factor >= RunFactor ? 1f : factor >= TrotFactor ? 0.5f : 0f;
        }

        walkScale = moving && plain && gait <= 0f && speed > 1e-4f ? speed / WalkMatch : 1f;
    }

    static Vec2 Integrate(Vec2 current, Vec2 target, WalkTerrain terrain, float dt)
    {
        if (dt <= 0f)
        {
            return current;
        }

        if (terrain == WalkTerrain.Ice)
        {
            float ice = MathF.Min(DogAccelIce * dt, 1f);
            return SimMath.Add2(current, SimMath.Scale2(SimMath.Sub2(target, current), ice));
        }

        float prev = SimMath.Len2(current);
        float next = SimMath.Len2(target);
        float alpha = MathF.Min(DogAccel * dt, 1f);
        float length = prev + ((next - prev) * alpha);
        if (next > 1e-5f)
        {
            return SimMath.Scale2(target, length / next);
        }

        if (prev > 1e-5f)
        {
            return SimMath.Scale2(current, length / prev);
        }

        return default;
    }

    static Vec2 Rotate(Vec2 value, float radians)
    {
        float c = MathF.Cos(radians);
        float s = MathF.Sin(radians);
        return new Vec2((c * value.X) - (s * value.Y), (s * value.X) + (c * value.Y));
    }

    static void ApplyGait(ObjectHandle dog, float speed, float cap, float gait, float walkScale)
    {
        string state = "Idle";
        if (speed >= MoveGate)
        {
            state = MathF.Abs(cap - DogSpeedPushing) < 1e-3f
                ? "Pushing Pinda"
                : MathF.Abs(cap - DogSpeedPulling) < 1e-3f ? "Pulling" : "Moving";
        }

        bool Present(ObjectHandle host)
        {
            AnimationTree tree = host.EnsureAnimationTree();
            if (!tree.Travel(state) && tree.CurrentState.Length == 0)
            {
                return false;
            }

            host.EnsureAnimationPlayer().TimeScale = walkScale;
            tree.SetBlendSpaceScalar("movement_speed", gait);
            if (tree.CurrentState != state)
            {
                tree.Travel(state);
            }

            return true;
        }

        if (Present(dog))
        {
            return;
        }

        foreach (ObjectHandle child in dog.Children)
        {
            if (Present(child))
            {
                break;
            }
        }
    }

    public static ObjectHandle? FirstInGroup(string group)
    {
        ObjectHandle[] found = ObjectHandle.FindObjectsInGroup(group);
        return found.Length == 0 ? null : found[0];
    }
}
