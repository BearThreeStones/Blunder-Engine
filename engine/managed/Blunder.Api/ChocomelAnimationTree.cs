namespace Blunder;

/// <summary>
/// Godot Chocomel AnimationTree: Idle nest, walk/trot/run, Dig, Sleep, Pet,
/// Lick, Snuggle, Pull, Push, TimeSeek, Blend2, bone filter. Clip names match
/// Godot. Idle nest is a flat SM (engine has no nested SM node).
/// </summary>
public static class ChocomelAnimationTree
{
    public const string Idle = "Idle";
    public const string IdleAnim = "idle anim";
    public const string SittingDown = "sitting down anim";
    public const string Sitting = "sitting anim";
    public const string Moving = "Moving";
    public const string Digging = "Digging";
    public const string Sleeping = "Sleeping";
    public const string WakeUp = "Wake Up";
    public const string PettingLoops = "Petting Loops";
    public const string LickingPinda = "Licking Pinda";
    public const string Snuggle = "Snuggle";
    public const string Pulling = "Pulling";
    public const string Pushing = "Pushing";
    public const string PushingPinda = "Pushing Pinda";
    public const string MovementSpeed = "movement_speed";
    public const string IsRight = "is_right";
    public const string PettingBlend = "Petting Loops BlendSpace1D";
    public const string BarkBlending = "Bark Blending";

    public const string ClipIdle = "LOOP-chocomel-idle";
    public const string ClipIdleSitting = "LOOP-chocomel-idle_sitting";
    public const string ClipSittingDown = "ACTN-chocomel-sitting_down";
    public const string ClipWalk = "LOOP-chocomel-walk";
    public const string ClipTrot = "LOOP-chocomel-trot";
    public const string ClipRun = "LOOP-chocomel-run";
    public const string ClipDig = "LOOP-chocomel-dig";
    public const string ClipSleep = "LOOP-chocomel-sleeping";
    public const string ClipWake = "ACTN-chocomel-wake_up";
    public const string ClipLick = "SYNC-chocomel-licking";
    public const string ClipSnuggle = "SYNC-chocomel-snuggle";
    public const string ClipPull = "LOOP-chocomel-pulling";
    public const string ClipPush = "LOOP-chocomel-pushing";
    public const string ClipPushPinda = "SYNC-chocomel-push_slowly";
    public const string ClipTurnLeft = "POSE-chocomel-turn_left";
    public const string ClipTurnRight = "POSE-chocomel-turn_right";
    public const string ClipBark = "ACTN-chocomel-bark";
    public const string ClipPet01 = "SYNC-chocomel-pet01";
    public const string ClipPet02 = "SYNC-chocomel-pet02";
    public const string ClipPet03 = "SYNC-chocomel-pet03";
    public const string ClipPet04 = "SYNC-chocomel-pet04";
    public const string ClipPet05 = "SYNC-chocomel-pet05";
    public const string ClipPet06 = "SYNC-chocomel-pet06";

    static readonly string[] BarkFilterBones =
    [
        "P-ear-1-L",
        "P-ear-1-R",
        "P-mustache-1-L",
        "P-mustache-1-R",
        "P-mustache-2-L",
        "P-mustache-2-R",
        "P-mustache-3-L",
        "P-mustache-3-R",
        "P-mustache-4-L",
        "P-mustache-4-R",
        "P-nape_1-L",
        "P-nape_1-R",
        "P-nape_2-L",
        "P-nape_2-R",
        "T-nape_1-R",
        "T-nape_2-R",
        "beard-1",
        "beard-2-L",
        "beard-2-R",
        "beard-3-L",
        "beard-3-R",
        "beard-4-L",
        "beard-4-R",
    ];

    public static bool Apply(AnimationTree tree)
    {
        tree.Active = true;
        bool idle = TryStateClip(tree, Idle, ClipIdle, "idle");
        TryStateClip(tree, IdleAnim, ClipIdle, "idle");
        TryStateClip(tree, SittingDown, ClipSittingDown);
        TryStateClip(tree, Sitting, ClipIdleSitting);
        bool walk = TryBlendPoint(tree, MovementSpeed, 0f, ClipWalk, "walk");
        TryBlendPoint(tree, MovementSpeed, 0.5f, ClipTrot);
        TryBlendPoint(tree, MovementSpeed, 1f, ClipRun);
        bool moving = tree.SetStateBlendSpace(Moving, MovementSpeed);
        TryStateClip(tree, Digging, ClipDig);
        TryStateClip(tree, Sleeping, ClipSleep);
        TryStateClip(tree, WakeUp, ClipWake);
        TryBlendPoint(tree, PettingBlend, 0f, ClipPet01);
        TryBlendPoint(tree, PettingBlend, 0.2f, ClipPet02);
        TryBlendPoint(tree, PettingBlend, 0.4f, ClipPet03);
        TryBlendPoint(tree, PettingBlend, 0.6f, ClipPet04);
        TryBlendPoint(tree, PettingBlend, 0.8f, ClipPet05);
        TryBlendPoint(tree, PettingBlend, 1f, ClipPet06);
        tree.SetStateBlendSpace(PettingLoops, PettingBlend);
        TryStateClip(tree, LickingPinda, ClipLick);
        TryStateClip(tree, Snuggle, ClipSnuggle);
        TryStateClip(tree, Pulling, ClipPull);
        TryStateClip(tree, Pushing, ClipPush);
        TryStateClip(tree, PushingPinda, ClipPushPinda);
        tree.SetBlend2Clips(IsRight, ClipTurnLeft, ClipTurnRight);
        bool hasBarkBlend =
            TryBlend2(tree, BarkBlending, ClipIdle, ClipBark, "idle", ClipBark) ||
            TryBlend2(tree, BarkBlending, ClipIdle, ClipIdle, "idle", "idle");
        if (hasBarkBlend)
        {
            tree.SetBlend2BoneFilterEnabled(BarkBlending, true);
            for (int i = 0; i < BarkFilterBones.Length; ++i)
            {
                tree.AddBlend2BoneFilterBone(BarkBlending, BarkFilterBones[i]);
            }
        }

        tree.SetTimeSeekRequest(-1f);
        tree.TimeSeekExplicitElapse = false;
        bool started = tree.Start(Idle);
        return started || idle || moving || walk;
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

    static bool TryBlend2(
        AnimationTree tree, string node, string clipA, string clipB, string fallbackA,
        string fallbackB)
    {
        if (tree.SetBlend2Clips(node, clipA, clipB))
        {
            return true;
        }

        return tree.SetBlend2Clips(node, fallbackA, fallbackB);
    }

    public static void SetMoveBlend(AnimationTree tree, float speed01)
    {
        tree.SetBlendSpaceScalar(MovementSpeed, Math.Clamp(speed01, 0f, 1f));
    }

    public static void SetTurnBlend(AnimationTree tree, float rightAmount)
    {
        tree.SetBlend2Amount(IsRight, Math.Clamp(rightAmount, 0f, 1f));
    }

    public static void SetBarkBlend(AnimationTree tree, float amount)
    {
        tree.SetBlend2Amount(BarkBlending, Math.Clamp(amount, 0f, 1f));
    }
}
