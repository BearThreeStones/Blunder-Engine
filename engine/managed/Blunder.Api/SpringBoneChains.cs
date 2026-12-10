namespace Blunder;

/// <summary>
/// Godot PR-logo SpringBoneSimulator3D chains and CloudRig physical bones
/// (ears / mustache / nape / beard) as SpringBone Unique.
/// </summary>
public static class SpringBoneChains
{
    public readonly struct Chain
    {
        public Chain(string root, string end, float stiffness, float drag, Vec3 gravity)
        {
            Root = root;
            End = end;
            Stiffness = stiffness;
            Drag = drag;
            Gravity = gravity;
        }

        public string Root { get; }
        public string End { get; }
        public float Stiffness { get; }
        public float Drag { get; }
        public Vec3 Gravity { get; }
    }

    public static readonly Chain[] Logo =
    [
        new("letter_D", "GEO-logo-letter_W", 1f, 0f, new Vec3(0f, 0f, -0.1f)),
        new("letter_O", "GEO-logo-letter_A", 1f, 0f, new Vec3(-0.0032f, 0f, -0.1f)),
        new("letter_G", "GEO-logo-letter_K", 1f, 0f, new Vec3(0.006f, 0f, -0.1f)),
        new("letter_L", "GEO-logo-letter_L", 1f, 0f, new Vec3(0f, 0f, -0.1f)),
    ];

    public static readonly Chain[] CloudRig =
    [
        // Chocomel glTF bone hierarchy:
        //   P-ear-1-L/R -> ear-1-L/R -> ear-2-L/R -> ear-3-L/R
        //   P-mustache-1..4-L/R -> mustache-1..4-L/R (siblings under snout)
        //   P-nape_1..2-L/R -> nape_1..2-L/R (siblings under nape)
        //   beard-1, beard-2-L/R, beard-3-L/R, beard-4-L/R (siblings under jaw)
        new("P-ear-1-L", "ear-3-L", 0.35f, 0.3f, new Vec3(0f, 0f, -2.5f)),
        new("P-ear-1-R", "ear-3-R", 0.35f, 0.3f, new Vec3(0f, 0f, -2.5f)),
        new("P-mustache-1-L", "mustache-1-L", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-mustache-2-L", "mustache-2-L", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-mustache-3-L", "mustache-3-L", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-mustache-4-L", "mustache-4-L", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-mustache-1-R", "mustache-1-R", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-mustache-2-R", "mustache-2-R", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-mustache-3-R", "mustache-3-R", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-mustache-4-R", "mustache-4-R", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-nape_1-L", "nape_1-L", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-nape_2-L", "nape_2-L", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-nape_1-R", "nape_1-R", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("P-nape_2-R", "nape_2-R", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("beard-1", "beard-1", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("beard-2-L", "beard-2-L", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("beard-2-R", "beard-2-R", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("beard-3-L", "beard-3-L", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("beard-3-R", "beard-3-R", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("beard-4-L", "beard-4-L", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
        new("beard-4-R", "beard-4-R", 0.4f, 0.3f, new Vec3(0f, 0f, -2.0f)),
    ];

    public static SpringBone[] Apply(ObjectHandle host, ReadOnlySpan<Chain> chains)
    {
        SpringBone[] springs = new SpringBone[chains.Length];
        int existingCount = host.SkeletonModifierCount;
        for (int i = 0; i < chains.Length; ++i)
        {
            Chain chain = chains[i];
            SpringBone? spring = null;
            for (int m = 0; m < existingCount; ++m)
            {
                SpringBone candidate = host.SpringBoneAt(m);
                if (candidate.RootBoneName == chain.Root &&
                    candidate.EndBoneName == chain.End)
                {
                    spring = candidate;
                    break;
                }
            }

            spring ??= host.AddSpringBone();
            spring.RootBoneName = chain.Root;
            spring.EndBoneName = chain.End;
            spring.Stiffness = chain.Stiffness;
            spring.Drag = chain.Drag;
            spring.Gravity = chain.Gravity;
            springs[i] = spring;
        }

        return springs;
    }

    public static SpringBone[] ApplyLogo(ObjectHandle host) => Apply(host, Logo);

    public static SpringBone[] ApplyCloudRig(ObjectHandle host) => Apply(host, CloudRig);
}
