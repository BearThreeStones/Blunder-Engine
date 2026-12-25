namespace Blunder;

/// <summary>
/// Godot Pinda character_states used by the December FSM. Kid must not read
/// <see cref="Input.GetMove"/>.
/// </summary>
public enum PindaCharacterState
{
    Idle,
    Sliding,
    Seeking,
    CatchingUp,
    WalkingToChocomel,
    AtLeashEnd,
    Pulling,
    Stuck,
    GettingUp,
    Pushed,
    BreakDown,
    Interaction,
    Cinematic,
    Gate,
}

public enum PindaInteraction
{
    None,
    Pet,
    Hug,
    Snowman,
}

/// <summary>
/// Godot Pinda gameplay FSM: catch up, ice, stuck BlendSpace2D, pet, hug,
/// snowman, door, opening.
/// </summary>
public sealed class PindaGameplay
{
    public const string CatchingUp = "Seeking and Catching Up";
    public const string IceMovement = "Ice Movement";
    public const string Stuck = "Stuck";
    public const string PettingLoops = "Petting Loops";
    public const string LayDown = "Lay Down";
    public const string Snuggle = "Snuggle";
    public const string DecoratingSnowman = "Decorating Snowman";
    public const string UnlockGate = "Unlock Gate";
    public const string OpenGate = "Open Gate";
    public const string Opening = "Intro";
    public const string PettingBlend = "Petting Loops BlendSpace1D";

    public const string StuckSpace = "Stuck";
    public const string ClipStuckSnow = "LOOP-pinda-stuck_snow";
    public const string ClipFallen = "LOOP-pinda-fallen";
    public const string ClipFallenDragged = "LOOP-pinda-fallen_dragged";
    public const string ClipSnowDragged = "LOOP-pinda-snow_dragged";
    public const string ClipIceIdle = "LOOP-Pinda-idle_ice";
    public const string ClipWalk = "LOOP-pinda-walk";
    public const string ClipIdle = "LOOP-pinda-idle_neutral";
    public const string ClipPet01 = "SYNC-pinda-pet01";
    public const string ClipPet02 = "SYNC-pinda-pet02";
    public const string ClipPet03 = "SYNC-pinda-pet03";
    public const string ClipPet04 = "SYNC-pinda-pet04";
    public const string ClipPet05 = "SYNC-pinda-pet05";
    public const string ClipPet06 = "SYNC-pinda-pet06";
    public const string ClipSnuggle = "SYNC-pinda-snuggle";
    public const string ClipSnowman = "CINE-pinda-attach_branch";
    public const string ClipUnlock = "CINE-pinda-unlocking_gate";
    public const string ClipOpenGate = "CINE-pinda-celebrate_gate";
    public const string ClipOpening = "CINE-pinda-intro";

    public static string LatestState { get; private set; } = "CatchingUp";
    public static int LatestLoco { get; private set; }
    public static string LatestMessage { get; private set; } = "none";

    public static void SetLatestState(string state)
    {
        if (!string.IsNullOrEmpty(state))
        {
            LatestState = state;
        }
    }

    public PindaCharacterState CharacterState { get; private set; } =
        PindaCharacterState.CatchingUp;

    public PindaInteraction Interaction { get; private set; }
    public string AnimationState { get; private set; } = CatchingUp;

    public bool ApplyTree(AnimationTree tree)
    {
        tree.Active = true;
        TryBlendPoint(tree, "Locomotion", 0f, ClipIdle, "idle");
        TryBlendPoint(tree, "Locomotion", 1f, ClipWalk, "walk");
        bool catchUp = tree.SetStateBlendSpace(CatchingUp, "Locomotion");
        TryStateClip(tree, IceMovement, ClipIceIdle);
        TryBlend2DPoint(tree, StuckSpace, ClipStuckSnow, 0f, 0f);
        TryBlend2DPoint(tree, StuckSpace, ClipFallen, 1f, 0f);
        TryBlend2DPoint(tree, StuckSpace, ClipFallenDragged, 1f, 1f);
        TryBlend2DPoint(tree, StuckSpace, ClipSnowDragged, 0f, 1f);
        tree.SetStateBlendSpace2D(Stuck, StuckSpace);
        TryBlendPoint(tree, PettingBlend, 0f, ClipPet01);
        TryBlendPoint(tree, PettingBlend, 0.2f, ClipPet02);
        TryBlendPoint(tree, PettingBlend, 0.4f, ClipPet03);
        TryBlendPoint(tree, PettingBlend, 0.6f, ClipPet04);
        TryBlendPoint(tree, PettingBlend, 0.8f, ClipPet05);
        TryBlendPoint(tree, PettingBlend, 1f, ClipPet06);
        tree.SetStateBlendSpace(PettingLoops, PettingBlend);
        TryStateClip(tree, LayDown, ClipPet01);
        TryStateClip(tree, Snuggle, ClipSnuggle);
        TryStateClip(tree, DecoratingSnowman, ClipSnowman);
        TryStateClip(tree, UnlockGate, ClipUnlock);
        TryStateClip(tree, OpenGate, ClipOpenGate);
        TryStateClip(tree, Opening, ClipOpening);
        bool started = tree.Start(CatchingUp);
        CharacterState = PindaCharacterState.CatchingUp;
        AnimationState = CatchingUp;
        Publish();
        return started || catchUp;
    }

    static bool TryStateClip(AnimationTree tree, string state, params string[] clips)
    {
        for (int i = 0; i < clips.Length; ++i)
        {
            if (tree.SetStateClip(state, clips[i]))
            {
                return true;
            }
        }

        return false;
    }

    static bool TryBlendPoint(
        AnimationTree tree, string node, float scalar, params string[] clips)
    {
        for (int i = 0; i < clips.Length; ++i)
        {
            if (tree.AddBlendSpacePoint(node, clips[i], scalar))
            {
                return true;
            }
        }

        return false;
    }

    static bool TryBlend2DPoint(
        AnimationTree tree, string node, string clip, float x, float y) =>
        tree.AddBlendSpace2DPoint(node, clip, x, y);

    public bool Travel(AnimationTree tree, PindaCharacterState state)
    {
        string anim = AnimFor(state, PindaInteraction.None);
        if (!tree.Travel(anim) && !tree.Start(anim))
        {
            return false;
        }

        CharacterState = state;
        Interaction = PindaInteraction.None;
        AnimationState = anim;
        if (state == PindaCharacterState.Stuck)
        {
            tree.SetBlendSpace2DParam(StuckSpace, 0f, 0f);
        }

        Publish();
        return true;
    }

    public bool BeginInteraction(AnimationTree tree, PindaInteraction interaction)
    {
        string anim = AnimFor(PindaCharacterState.Interaction, interaction);
        if (!tree.Travel(anim) && !tree.Start(anim))
        {
            return false;
        }

        CharacterState = PindaCharacterState.Interaction;
        Interaction = interaction;
        AnimationState = anim;
        Publish();
        return true;
    }

    public void SetStuckBlend(AnimationTree tree, float fallen, float dragged)
    {
        tree.SetBlendSpace2DParam(
            StuckSpace, Math.Clamp(fallen, 0f, 1f), Math.Clamp(dragged, 0f, 1f));
    }

    public bool TravelOpenGate(AnimationTree tree)
    {
        if (!tree.Travel(OpenGate) && !tree.Start(OpenGate))
        {
            return false;
        }

        CharacterState = PindaCharacterState.Gate;
        Interaction = PindaInteraction.None;
        AnimationState = OpenGate;
        Publish();
        return true;
    }

    public void OnDogLocomotion(AnimationTree tree, bool walking)
    {
        LatestMessage = walking ? "PindaWalk" : "PindaIdle";
        if (CharacterState is PindaCharacterState.Cinematic
            or PindaCharacterState.Gate
            or PindaCharacterState.Interaction
            or PindaCharacterState.Stuck
            or PindaCharacterState.Sliding)
        {
            Publish();
            return;
        }

        if (walking && CharacterState != PindaCharacterState.CatchingUp)
        {
            Travel(tree, PindaCharacterState.CatchingUp);
        }

        tree.SetBlendSpaceScalar("Locomotion", walking ? 1f : 0f);
        LatestLoco = walking ? 1 : 0;
        Publish();
    }

    void Publish()
    {
        LatestState = CharacterState == PindaCharacterState.Interaction
            ? "Interaction/" + Interaction
            : CharacterState.ToString();
    }

    static string AnimFor(PindaCharacterState state, PindaInteraction interaction) =>
        state switch
        {
            PindaCharacterState.Sliding => IceMovement,
            PindaCharacterState.Stuck => Stuck,
            PindaCharacterState.Gate => UnlockGate,
            PindaCharacterState.Cinematic => Opening,
            PindaCharacterState.Interaction => interaction switch
            {
                PindaInteraction.Pet => PettingLoops,
                PindaInteraction.Hug => Snuggle,
                PindaInteraction.Snowman => DecoratingSnowman,
                _ => LayDown,
            },
            _ => CatchingUp,
        };
}
