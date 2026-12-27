namespace Blunder;

/// <summary>
/// Generic runtime helpers to attach and drive scene <c>GpuParticleComponent</c>,
/// <c>GpuParticleCollisionBoxComponent</c>, and <c>MultiMeshComponent</c> pools
/// without hardcoding entity names in the engine.
/// </summary>
public static class Particles
{
    public static bool ConfigureEmitter(
        ObjectHandle target,
        int amount,
        float lifetime,
        float baseSize = 0.1f,
        float minSpeed = 1.0f,
        float maxSpeed = 5.0f,
        float gravityZ = -9.8f)
    {
        if (!Native.IsRegistered || target == null || !target.IsValid)
        {
            return false;
        }

        return Native.blunder_gpu_particle_configure(
            target.Id, amount, lifetime, baseSize, minSpeed, maxSpeed, gravityZ) == Native.Ok;
    }

    public static bool SetEmitting(ObjectHandle target, bool emitting, float amountRatio)
    {
        if (!Native.IsRegistered || target == null || !target.IsValid)
        {
            return false;
        }

        return Native.blunder_gpu_particle_set_emitting(target.Id, emitting, amountRatio) == Native.Ok;
    }

    public static bool SetCollisionBox(
        ObjectHandle target,
        Vec3 halfExtents,
        Vec3 offset = default)
    {
        if (!Native.IsRegistered || target == null || !target.IsValid)
        {
            return false;
        }

        return Native.blunder_gpu_particle_set_collision_box(
            target.Id,
            halfExtents.X,
            halfExtents.Y,
            halfExtents.Z,
            offset.X,
            offset.Y,
            offset.Z) == Native.Ok;
    }

    public static bool ConfigureMultiMesh(
        ObjectHandle target,
        int capacity,
        float lifeDuration = 12.0f,
        float yOffset = 0.05f)
    {
        if (!Native.IsRegistered || target == null || !target.IsValid)
        {
            return false;
        }

        return Native.blunder_multimesh_configure(
            target.Id, capacity, lifeDuration, yOffset) == Native.Ok;
    }

    public static bool StampMultiMesh(
        ObjectHandle target,
        Vec3 position,
        float size,
        float minSpacing = 0.0f)
    {
        if (!Native.IsRegistered || target == null || !target.IsValid)
        {
            return false;
        }

        return Native.blunder_multimesh_stamp(
            target.Id, position.X, position.Y, position.Z, size, minSpacing) == Native.Ok;
    }
}
