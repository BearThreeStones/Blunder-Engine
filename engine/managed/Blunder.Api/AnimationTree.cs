namespace Blunder;

/// <summary>
/// Managed façade for an Object's co-located AnimationTree (C-ABI v19).
/// </summary>
public sealed class AnimationTree
{
    readonly ObjectHandle _owner;

    internal AnimationTree(ObjectHandle owner) => _owner = owner;

    public bool Active
    {
        get
        {
            if (Native.blunder_animation_tree_get_active(_owner.Id, out int value) !=
                Native.Ok)
            {
                return false;
            }

            return value != 0;
        }
        set => Native.blunder_animation_tree_set_active(_owner.Id, value ? 1 : 0);
    }

    public string AssetGuid
    {
        get
        {
            if (Native.blunder_animation_tree_get_asset_guid(_owner.Id, out string guid) !=
                Native.Ok)
            {
                return "";
            }

            return guid;
        }
        set => Native.blunder_animation_tree_set_asset_guid(_owner.Id, value ?? "");
    }

    public bool Travel(string stateName) =>
        Native.blunder_animation_tree_travel(_owner.Id, stateName) == Native.Ok;

    public bool Start(string stateName) =>
        Native.blunder_animation_tree_start(_owner.Id, stateName) == Native.Ok;

    public void SetBlendSpaceScalar(string nodeName, float scalar) =>
        Native.blunder_animation_tree_set_blend_space_scalar(_owner.Id, nodeName, scalar);

    public float GetBlendSpaceScalar(string nodeName)
    {
        if (Native.blunder_animation_tree_get_blend_space_scalar(
                _owner.Id, nodeName, out float value) != Native.Ok)
        {
            return 0f;
        }

        return value;
    }

    public void SetBlendSpace2DParam(string nodeName, float x, float y) =>
        Native.blunder_animation_tree_set_blend_space_2d_param(_owner.Id, nodeName, x, y);

    public (float X, float Y) GetBlendSpace2DParam(string nodeName)
    {
        if (Native.blunder_animation_tree_get_blend_space_2d_param(
                _owner.Id, nodeName, out float x, out float y) != Native.Ok)
        {
            return (0f, 0f);
        }

        return (x, y);
    }

    public bool RequestOneShot(string clipName) =>
        Native.blunder_animation_tree_request_one_shot(_owner.Id, clipName) == Native.Ok;

    /// <summary>
    /// Clip Play: replace the tree base with a Clip Binding logical name (hard cut, clock 0).
    /// </summary>
    public bool Play(string clipName) =>
        Native.blunder_animation_tree_play(_owner.Id, clipName) == Native.Ok;

    public void SetTreeParamBool(string name, bool value) =>
        Native.blunder_animation_tree_set_tree_param_bool(_owner.Id, name, value ? 1 : 0);

    public bool GetTreeParamBool(string name)
    {
        if (Native.blunder_animation_tree_get_tree_param_bool(
                _owner.Id, name, out int value) != Native.Ok)
        {
            return false;
        }

        return value != 0;
    }

    public void SetTreeParamFloat(string name, float value) =>
        Native.blunder_animation_tree_set_tree_param_float(_owner.Id, name, value);

    public float GetTreeParamFloat(string name)
    {
        if (Native.blunder_animation_tree_get_tree_param_float(
                _owner.Id, name, out float value) != Native.Ok)
        {
            return 0f;
        }

        return value;
    }

    public float Add2Weight
    {
        get
        {
            if (Native.blunder_animation_tree_get_add2_weight(_owner.Id, out float value) !=
                Native.Ok)
            {
                return 0f;
            }

            return value;
        }
        set => Native.blunder_animation_tree_set_add2_weight(_owner.Id, value);
    }

    public void SetTimeSeekRequest(float seconds) =>
        Native.blunder_animation_tree_set_time_seek_request(_owner.Id, seconds);

    public float GetTimeSeekRequest()
    {
        if (Native.blunder_animation_tree_get_time_seek_request(_owner.Id, out float value) !=
            Native.Ok)
        {
            return -1f;
        }

        return value;
    }

    public bool TimeSeekExplicitElapse
    {
        get
        {
            if (Native.blunder_animation_tree_get_time_seek_explicit_elapse(
                    _owner.Id, out int enabled) != Native.Ok)
            {
                return false;
            }

            return enabled != 0;
        }
        set => Native.blunder_animation_tree_set_time_seek_explicit_elapse(
            _owner.Id, value ? 1 : 0);
    }

    public bool SetBlend2Clips(string nodeName, string clipA, string clipB) =>
        Native.blunder_animation_tree_set_blend2_clips(_owner.Id, nodeName, clipA, clipB) ==
        Native.Ok;

    public void SetBlend2Amount(string nodeName, float amount) =>
        Native.blunder_animation_tree_set_blend2_amount(_owner.Id, nodeName, amount);

    public float GetBlend2Amount(string nodeName)
    {
        if (Native.blunder_animation_tree_get_blend2_amount(
                _owner.Id, nodeName, out float amount) != Native.Ok)
        {
            return 0f;
        }

        return amount;
    }

    public void SetBlend2BoneFilterEnabled(string nodeName, bool enabled) =>
        Native.blunder_animation_tree_set_blend2_bone_filter_enabled(
            _owner.Id, nodeName, enabled ? 1 : 0);

    public bool AddBlend2BoneFilterBone(string nodeName, string bone) =>
        Native.blunder_animation_tree_add_blend2_bone_filter_bone(_owner.Id, nodeName, bone) ==
        Native.Ok;

    public void ClearBlend2BoneFilter(string nodeName) =>
        Native.blunder_animation_tree_clear_blend2_bone_filter(_owner.Id, nodeName);

    public bool AddBlendSpacePoint(string nodeName, string clipName, float scalar) =>
        Native.blunder_animation_tree_add_blend_space_point(
            _owner.Id, nodeName, clipName, scalar) == Native.Ok;

    public bool AddBlendSpace2DPoint(string nodeName, string clipName, float x, float y) =>
        Native.blunder_animation_tree_add_blend_space_2d_point(
            _owner.Id, nodeName, clipName, x, y) == Native.Ok;

    public bool SetStateClip(string stateName, string clipName) =>
        Native.blunder_animation_tree_set_state_clip(_owner.Id, stateName, clipName) ==
        Native.Ok;

    public bool SetStateBlendSpace(string stateName, string nodeName) =>
        Native.blunder_animation_tree_set_state_blend_space(_owner.Id, stateName, nodeName) ==
        Native.Ok;

    public bool SetStateBlendSpace2D(string stateName, string nodeName) =>
        Native.blunder_animation_tree_set_state_blend_space_2d(
            _owner.Id, stateName, nodeName) == Native.Ok;

    public bool SetStateBlend2(string stateName, string nodeName) =>
        Native.blunder_animation_tree_set_state_blend2(_owner.Id, stateName, nodeName) ==
        Native.Ok;

    public string CurrentState
    {
        get
        {
            if (Native.blunder_animation_tree_get_current_state(_owner.Id, out string name) !=
                Native.Ok)
            {
                return "";
            }

            return name;
        }
    }
}
