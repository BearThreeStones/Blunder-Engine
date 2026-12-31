namespace Blunder;

/// <summary>Generic tether/ribbon component configuration read from a scene entity.</summary>
public readonly record struct TetherConfig(
    bool Enabled,
    bool StartSecured,
    float MaxLength,
    float LockingThreshold,
    float RibbonWidth,
    float FixedHeight,
    Vec3 Color,
    string PrimaryGroup,
    string HandlerGroup,
    string PivotGroup,
    string AnchorEntity);
