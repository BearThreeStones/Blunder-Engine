namespace Blunder;

/// <summary>
/// Generic world polyline. The game sets the points, width, color, and
/// visibility. The engine draws it. This is not a path and not a path follower.
/// </summary>
public sealed class Line3D
{
    readonly ObjectHandle _owner;
    readonly int _slot;
    bool _visible = true;
    float _width = 0.05f;
    float _r = 1f;
    float _g = 1f;
    float _b = 1f;
    float _a = 1f;
    Vec3[] _points = [];

    Line3D(ObjectHandle owner, int slot)
    {
        _owner = owner;
        _slot = slot;
    }

    /// <summary>
    /// Ensures one polyline slot on <paramref name="owner"/>. A second slot is
    /// another line on the same object, not a different kind of node.
    /// </summary>
    public static Line3D Attach(ObjectHandle owner, int slot = 0)
    {
        Line3D line = new(owner, slot);
        line.Push(writePoints: false);
        return line;
    }

    public bool Visible
    {
        get => _visible;
        set
        {
            _visible = value;
            Push(writePoints: false);
        }
    }

    public float Width
    {
        get => _width;
        set
        {
            _width = value;
            Push(writePoints: false);
        }
    }

    public void SetColor(float r, float g, float b, float a = 1f)
    {
        _r = r;
        _g = g;
        _b = b;
        _a = a;
        Push(writePoints: false);
    }

    public void SetPoints(params Vec3[] points)
    {
        _points = points ?? [];
        Push(writePoints: true);
    }

    public unsafe void Update(
        bool visible,
        float width,
        float r,
        float g,
        float b,
        float a,
        ReadOnlySpan<Vec3> points)
    {
        _visible = visible;
        _width = width;
        _r = r;
        _g = g;
        _b = b;
        _a = a;

        int floatCount = points.Length * 3;
        Span<float> xyz = floatCount <= 192
            ? stackalloc float[floatCount]
            : new float[floatCount];
        for (int i = 0; i < points.Length; ++i)
        {
            xyz[i * 3] = points[i].X;
            xyz[i * 3 + 1] = points[i].Y;
            xyz[i * 3 + 2] = points[i].Z;
        }

        fixed (float* ptr = xyz)
        {
            Native.blunder_line3d_set(
                _owner.Id,
                _slot,
                _visible ? 1 : 0,
                _width,
                _r,
                _g,
                _b,
                _a,
                points.Length,
                points.Length == 0 ? null : ptr);
        }
    }

    /// <summary>Length of the current polyline, in meters.</summary>
    public float PathLength
    {
        get
        {
            if (Native.blunder_line3d_path_length(_owner.Id, _slot, out float length) !=
                Native.Ok)
            {
                return 0f;
            }

            return length;
        }
    }

    unsafe void Push(bool writePoints)
    {
        if (!writePoints)
        {
            Native.blunder_line3d_set(
                _owner.Id, _slot, _visible ? 1 : 0, _width, _r, _g, _b, _a, -1, null);
            return;
        }

        float[] xyz = new float[_points.Length * 3];
        for (int i = 0; i < _points.Length; ++i)
        {
            xyz[i * 3] = _points[i].X;
            xyz[i * 3 + 1] = _points[i].Y;
            xyz[i * 3 + 2] = _points[i].Z;
        }

        unsafe
        {
            fixed (float* ptr = xyz)
            {
                Native.blunder_line3d_set(
                    _owner.Id,
                    _slot,
                    _visible ? 1 : 0,
                    _width,
                    _r,
                    _g,
                    _b,
                    _a,
                    _points.Length,
                    _points.Length == 0 ? null : ptr);
            }
        }
    }
}
