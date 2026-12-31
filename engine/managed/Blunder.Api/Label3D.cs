namespace Blunder;

/// <summary>Generic world-space 3D label helpers.</summary>
public static class Label3D
{
    public static bool Show(
        ObjectHandle target,
        string text,
        float heightOffset = 1.45f,
        float durationSeconds = 2.0f) =>
        target != null &&
        target.Id != 0 &&
        Native.IsRegistered &&
        Native.blunder_label3d_show(
            target.Id, text ?? string.Empty, heightOffset, durationSeconds) == Native.Ok;

    public static bool Show(
        string entityName,
        string text,
        float durationSeconds = 2.0f) =>
        !string.IsNullOrWhiteSpace(entityName) &&
        Native.IsRegistered &&
        Native.blunder_world_content_show_label(
            entityName, text ?? string.Empty, durationSeconds) == Native.Ok;
}
