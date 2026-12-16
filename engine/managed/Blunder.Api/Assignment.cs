namespace Blunder;

/// <summary>
/// Godot Assignment autoload: mark snow/ground meshes for particle collision.
/// GPUParticles themselves are January; this only tags the group.
/// </summary>
public static class Assignment
{
    public const string SnowParticleCollisionGroup = "SnowParticleCollision";

    public static bool IsSnowVisual(ObjectHandle obj) =>
        obj.IsInGroup("TerrainSnow");

    public static void MarkSnowVisualLayer(ObjectHandle obj)
    {
        if (IsSnowVisual(obj) && !obj.IsInGroup(SnowParticleCollisionGroup))
        {
            obj.AddGroup(SnowParticleCollisionGroup);
        }
    }

    public static void MarkSceneSnowVisuals()
    {
        ObjectHandle[] snow = ObjectHandle.FindObjectsInGroup("TerrainSnow");
        for (int i = 0; i < snow.Length; ++i)
        {
            MarkSnowVisualLayer(snow[i]);
        }
    }
}
