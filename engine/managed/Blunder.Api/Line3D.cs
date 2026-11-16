namespace Blunder;

/// <summary>
/// Godot leash Line3D pair on one object. The simulation line stays hidden.
/// The visible line is the sagged rope. The script sets length, sag, and the
/// two ends. The engine wraps, solves, and draws.
/// </summary>
public sealed class Line3D
{
    readonly ObjectHandle _owner;
    readonly bool _simulation;
    float _length = -1f;
    float _sag = -1f;
    Vec3 _a;
    Vec3 _b;
    bool _ends;

    Line3D(ObjectHandle owner, bool simulation)
    {
        _owner = owner;
        _simulation = simulation;
    }

    /// <summary>
    /// Ensures the rope Unique on <paramref name="owner"/>.
    /// <paramref name="simulation"/> is the hidden Line3D. The other attach is
    /// the visible line. Both share one solved rope.
    /// </summary>
    public static Line3D Attach(ObjectHandle owner, bool simulation)
    {
        Native.blunder_line3d_set(
            owner.Id, simulation ? 1 : 0, -1f, -1f, 0f, 0f, 0f, 0f, 0f, 0f, 0);
        return new Line3D(owner, simulation);
    }

    /// <summary>Simulation Line3D stays hidden. The visual line is shown.</summary>
    public bool Visible => !_simulation;

    public void SetLength(float length)
    {
        _length = length;
        Push();
    }

    public void SetSag(float sagGoneMeters)
    {
        _sag = sagGoneMeters;
        Push();
    }

    public void SetEnds(Vec3 handler, Vec3 dog)
    {
        _a = handler;
        _b = dog;
        _ends = true;
        Push();
    }

    public float PathLength
    {
        get
        {
            if (Native.blunder_line3d_path_length(_owner.Id, out float length) != Native.Ok)
            {
                return 0f;
            }

            return length;
        }
    }

    void Push() =>
        Native.blunder_line3d_set(
            _owner.Id,
            _simulation ? 1 : 0,
            _length,
            _sag,
            _a.X,
            _a.Y,
            _a.Z,
            _b.X,
            _b.Y,
            _b.Z,
            _ends ? 1 : 0);
}
