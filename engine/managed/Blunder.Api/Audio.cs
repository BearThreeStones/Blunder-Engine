namespace Blunder;

public readonly record struct AudioBusVolumes(
    float Master,
    float Music,
    float Ambience,
    float Sfx,
    float Ui);

public readonly record struct DogWalkAudioStats(
    int PlacedSources,
    int MusicLayers,
    int MusicZones,
    int ActiveZone,
    int PlayingCount);

public readonly record struct WorldParticleStats(
    int SnowAlive,
    int FootprintsActive,
    int CollisionBoxes);

/// <summary>
/// Managed bridge to native AudioSystem bus volumes and DogWalk audio / particle stats.
/// Safe to call when Native ABI is unregistered (unit tests can install a bus volume sink).
/// </summary>
public static class Audio
{
    static Action<AudioBusVolumes>? s_busVolumeSink;
    static AudioBusVolumes s_lastPushed = new(1f, 1f, 1f, 1f, 1f);

    public static AudioBusVolumes LastPushedBusVolumes => s_lastPushed;

    /// <summary>Optional test seam invoked whenever bus volumes are pushed.</summary>
    public static void SetBusVolumeSinkForTests(Action<AudioBusVolumes>? sink) =>
        s_busVolumeSink = sink;

    public static bool SetBusVolumes(
        float master, float music, float ambience, float sfx, float ui)
    {
        AudioBusVolumes clamped = new(
            Math.Clamp(master, 0f, 1f),
            Math.Clamp(music, 0f, 1f),
            Math.Clamp(ambience, 0f, 1f),
            Math.Clamp(sfx, 0f, 1f),
            Math.Clamp(ui, 0f, 1f));
        s_lastPushed = clamped;
        s_busVolumeSink?.Invoke(clamped);
        if (!Native.IsRegistered)
        {
            return false;
        }

        return Native.blunder_audio_set_bus_volumes(
            clamped.Master, clamped.Music, clamped.Ambience, clamped.Sfx, clamped.Ui) == Native.Ok;
    }

    public static bool TryGetBusVolumes(out AudioBusVolumes volumes)
    {
        if (!Native.IsRegistered)
        {
            volumes = s_lastPushed;
            return false;
        }

        if (Native.blunder_audio_get_bus_volumes(
                out float master,
                out float music,
                out float ambience,
                out float sfx,
                out float ui) != Native.Ok)
        {
            volumes = s_lastPushed;
            return false;
        }

        volumes = new AudioBusVolumes(master, music, ambience, sfx, ui);
        return true;
    }

    public static bool TryGetDogWalkStats(out DogWalkAudioStats stats)
    {
        if (!Native.IsRegistered ||
            Native.blunder_audio_get_dogwalk_stats(
                out int placed,
                out int layers,
                out int zones,
                out int activeZone,
                out int playing) != Native.Ok)
        {
            stats = default;
            return false;
        }

        stats = new DogWalkAudioStats(placed, layers, zones, activeZone, playing);
        return true;
    }

    public static bool TryGetParticleStats(out WorldParticleStats stats)
    {
        if (!Native.IsRegistered ||
            Native.blunder_particles_get_stats(
                out int snowAlive,
                out int footprintsActive,
                out int collisionBoxes) != Native.Ok)
        {
            stats = default;
            return false;
        }

        stats = new WorldParticleStats(snowAlive, footprintsActive, collisionBoxes);
        return true;
    }
}
