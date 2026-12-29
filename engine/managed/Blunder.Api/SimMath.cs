namespace Blunder;

public static class SimMath
{
    public static float Len2(Vec2 v) => MathF.Sqrt((v.X * v.X) + (v.Y * v.Y));

    public static float Len3(Vec3 v) => MathF.Sqrt((v.X * v.X) + (v.Y * v.Y) + (v.Z * v.Z));

    public static Vec2 Norm2(Vec2 v)
    {
        float length = Len2(v);
        return length > 1e-5f ? new Vec2(v.X / length, v.Y / length) : new Vec2(1f, 0f);
    }

    public static Vec3 Norm3(Vec3 v)
    {
        float length = Len3(v);
        return length > 1e-8f ? new Vec3(v.X / length, v.Y / length, v.Z / length) : new Vec3(0f, 0f, 0f);
    }

    public static float Dot2(Vec2 a, Vec2 b) => (a.X * b.X) + (a.Y * b.Y);

    public static float Dot3(Vec3 a, Vec3 b) => (a.X * b.X) + (a.Y * b.Y) + (a.Z * b.Z);

    public static float Cross2(Vec2 a, Vec2 b) => (a.X * b.Y) - (a.Y * b.X);

    public static Vec3 Add(Vec3 a, Vec3 b) => new(a.X + b.X, a.Y + b.Y, a.Z + b.Z);

    public static Vec3 Sub(Vec3 a, Vec3 b) => new(a.X - b.X, a.Y - b.Y, a.Z - b.Z);

    public static Vec3 Scale(Vec3 v, float s) => new(v.X * s, v.Y * s, v.Z * s);

    public static Vec2 Add2(Vec2 a, Vec2 b) => new(a.X + b.X, a.Y + b.Y);

    public static Vec2 Sub2(Vec2 a, Vec2 b) => new(a.X - b.X, a.Y - b.Y);

    public static Vec2 Scale2(Vec2 v, float s) => new(v.X * s, v.Y * s);

    public static Vec3 Lerp(Vec3 a, Vec3 b, float t) => Add(a, Scale(Sub(b, a), t));

    public static float Clamp(float v, float lo, float hi) => MathF.Min(MathF.Max(v, lo), hi);

    public static float Remap(float value, float inA, float inB, float outA, float outB)
    {
        if (MathF.Abs(inB - inA) < 1e-8f)
        {
            return outA;
        }

        float t = Clamp((value - inA) / (inB - inA), 0f, 1f);
        return outA + ((outB - outA) * t);
    }

    public static Vec2 Ground(Vec3 p) => new(p.X, p.Y);

    public static Quat LookNegZ(Vec3 eye, Vec3 target)
    {
        Vec3 look = Norm3(Sub(target, eye));
        if (Len3(look) < 1e-8f)
        {
            return Quat.Identity;
        }

        Vec3 up = new(0f, 0f, 1f);
        if (MathF.Abs(Dot3(look, up)) > 0.95f)
        {
            up = new Vec3(1f, 0f, 0f);
        }

        Vec3 axisX = Norm3(Cross(look, up));
        Vec3 axisZ = Scale(look, -1f);
        Vec3 axisY = Cross(axisZ, axisX);
        return FromBasis(axisX, axisY, axisZ);
    }

    public static Vec3 Cross(Vec3 a, Vec3 b) =>
        new((a.Y * b.Z) - (a.Z * b.Y), (a.Z * b.X) - (a.X * b.Z), (a.X * b.Y) - (a.Y * b.X));

    static Quat FromBasis(Vec3 x, Vec3 y, Vec3 z)
    {
        float trace = x.X + y.Y + z.Z;
        float qx;
        float qy;
        float qz;
        float qw;
        if (trace > 0f)
        {
            float s = MathF.Sqrt(trace + 1f) * 2f;
            qw = 0.25f * s;
            qx = (y.Z - z.Y) / s;
            qy = (z.X - x.Z) / s;
            qz = (x.Y - y.X) / s;
        }
        else if (x.X > y.Y && x.X > z.Z)
        {
            float s = MathF.Sqrt(1f + x.X - y.Y - z.Z) * 2f;
            qw = (y.Z - z.Y) / s;
            qx = 0.25f * s;
            qy = (y.X + x.Y) / s;
            qz = (z.X + x.Z) / s;
        }
        else if (y.Y > z.Z)
        {
            float s = MathF.Sqrt(1f + y.Y - x.X - z.Z) * 2f;
            qw = (z.X - x.Z) / s;
            qx = (y.X + x.Y) / s;
            qy = 0.25f * s;
            qz = (z.Y + y.Z) / s;
        }
        else
        {
            float s = MathF.Sqrt(1f + z.Z - x.X - y.Y) * 2f;
            qw = (x.Y - y.X) / s;
            qx = (z.X + x.Z) / s;
            qy = (z.Y + y.Z) / s;
            qz = 0.25f * s;
        }

        return new Quat(qx, qy, qz, qw).Normalized;
    }
}
