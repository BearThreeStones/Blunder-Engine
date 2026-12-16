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
        new("P-ear-1-L", "P-ear-1-L", 0.2f, 0.2f, new Vec3(0f, 0f, -9.8f)),
        new("P-ear-1-R", "P-ear-1-R", 0.2f, 0.2f, new Vec3(0f, 0f, -9.8f)),
        new("P-mustache-1-L", "P-mustache-4-L", 0.2f, 0.2f, new Vec3(0f, 0f, -9.8f)),
        new("P-mustache-1-R", "P-mustache-4-R", 0.2f, 0.2f, new Vec3(0f, 0f, -9.8f)),
        new("P-nape_1-L", "P-nape_2-L", 0.2f, 0.2f, new Vec3(0f, 0f, -9.8f)),
        new("P-nape_1-R", "P-nape_2-R", 0.2f, 0.2f, new Vec3(0f, 0f, -9.8f)),
        new("beard-1", "beard-3-L", 0.2f, 0.2f, new Vec3(0f, 0f, -9.8f)),
        new("beard-1", "beard-3-R", 0.2f, 0.2f, new Vec3(0f, 0f, -9.8f)),
    ];

    public static SpringBone[] Apply(ObjectHandle host, ReadOnlySpan<Chain> chains)
    {
        SpringBone[] springs = new SpringBone[chains.Length];
        for (int i = 0; i < chains.Length; ++i)
        {
            Chain chain = chains[i];
            SpringBone spring = host.AddSpringBone();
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
