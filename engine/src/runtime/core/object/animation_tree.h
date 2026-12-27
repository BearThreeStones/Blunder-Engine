#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>

#include "EASTL/hash_map.h"
#include "EASTL/hash_set.h"
#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/resource/asset/asset_descriptor.h"

#include "runtime/core/object/skeleton.h"
#include "runtime/core/object/skeleton_modifier.h"

namespace Blunder {

class AnimationPlayer;
class Skeleton;

struct BlendSpace1DPoint {
  eastl::string clip_name;
  float scalar{0.0f};
};

struct BlendSpace2DPoint {
  eastl::string clip_name;
  float x{0.0f};
  float y{0.0f};
};

struct BlendSpace2DParam {
  float x{0.0f};
  float y{0.0f};
};

enum class AnimationStatePlaybackKind {
  Clip,
  BlendSpace1D,
  BlendSpace2D,
  Blend2,
};

struct AnimationStateDefinition {
  AnimationStatePlaybackKind kind{AnimationStatePlaybackKind::Clip};
  eastl::string clip_name;
  eastl::string blend_space_node;
};

enum class TransitionConditionSource {
  TreeParam,
  BlendSpace1DScalar,
  BlendSpace2DX,
  BlendSpace2DY,
  Add2Weight,
};

enum class TransitionCompareOp {
  Eq,
  Ne,
  Lt,
  Le,
  Gt,
  Ge,
};

enum class TreeParamKind : uint8_t {
  Bool = 0,
  Float = 1,
  Int = 2,
  Trigger = 3,
};

struct StateMachineTransitionCondition {
  TransitionConditionSource source{TransitionConditionSource::TreeParam};
  eastl::string param_name;
  bool is_bool_predicate{false};
  bool is_int_predicate{false};
  TransitionCompareOp op{TransitionCompareOp::Eq};
  float float_operand{0.0f};
  bool bool_operand{true};
  int int_operand{0};
};

/// Authored StateMachine edge (Phase 7 + Slice 1).
/// Legacy flat single-condition fields remain for 100% backward compatibility.
/// When `conditions` is non-empty, all entries are ANDed together.
struct StateMachineTransition {
  eastl::string from_state;
  eastl::string to_state;
  TransitionConditionSource source{TransitionConditionSource::TreeParam};
  eastl::string param_name;
  bool is_bool_predicate{false};
  TransitionCompareOp op{TransitionCompareOp::Eq};
  float float_operand{0.0f};
  bool bool_operand{true};
  int priority{0};
  float fade_duration{0.0f};
  bool at_end{false};
  eastl::vector<StateMachineTransitionCondition> conditions;
};

struct BlendSpaceSampleWeight {
  size_t point_index{0};
  eastl::string clip_name;
  float weight{0.0f};
};

class BLUNDER_CORE_API AnimationTree {
 public:
  void bindAnimationPlayer(AnimationPlayer* player);
  bool hasAnimationPlayer() const { return m_animation_player != nullptr; }

  void bindSamplingSkeleton(Skeleton* skeleton);
  void bindSkeletonModifierChain(SkeletonModifierChainFn fn, void* userdata);
  /// Seconds passed to SpringBone during the current advance. Zero outside advance.
  float getSkeletonModifierDeltaTime() const {
    return m_skeleton_modifier_delta_seconds;
  }

  bool isActive() const { return m_active; }
  bool setActive(bool active);

  /// Minimal single-clip sample path (task 1.2); superseded by base BlendSpace1D when set.
  bool setSampleClipName(const eastl::string& name);
  const eastl::string& getSampleClipName() const { return m_sample_clip_name; }

  bool setAdd2ClipName(const eastl::string& name);
  const eastl::string& getAdd2ClipName() const { return m_add2_clip_name; }
  void setAdd2Weight(float weight);
  float getAdd2Weight() const { return m_add2_weight; }
  void setAdd2Time(float time) { m_add2_time = time; }
  float getAdd2Time() const { return m_add2_time; }

  /// Add2 bone filter: enabled allow-list. Bones outside it skip the additive.
  void setAdd2BoneFilterEnabled(bool enabled);
  bool getAdd2BoneFilterEnabled() const { return m_add2_bone_filter_enabled; }
  bool addAdd2BoneFilterBone(const eastl::string& bone);
  bool removeAdd2BoneFilterBone(const eastl::string& bone);
  void clearAdd2BoneFilter();
  bool add2BoneFilterContains(const eastl::string& bone) const;

  void setSampleTime(float time) { m_sample_time = time; }
  float getSampleTime() const { return m_sample_time; }

  /// BlendSpace1D: discrete clip points along one scalar per node logical name.
  bool addBlendSpacePoint(const eastl::string& node_name,
                          const eastl::string& clip_name, float scalar);
  void clearBlendSpacePoints(const eastl::string& node_name);
  void setBlendSpaceScalar(const eastl::string& node_name, float scalar);
  float getBlendSpaceScalar(const eastl::string& node_name) const;

  bool setBaseBlendSpaceNode(const eastl::string& node_name);
  const eastl::string& getBaseBlendSpaceNode() const {
    return m_base_blend_space_node;
  }
  void clearBaseBlendSpaceNode() { m_base_blend_space_node.clear(); }

  /// BlendSpace2D: clip points on a 2D parameter plane; triangulation + barycentric.
  bool addBlendSpace2DPoint(const eastl::string& node_name,
                            const eastl::string& clip_name, float x, float y);
  void clearBlendSpace2DPoints(const eastl::string& node_name);
  void setBlendSpace2DParam(const eastl::string& node_name, float x, float y);
  BlendSpace2DParam getBlendSpace2DParam(const eastl::string& node_name) const;

  bool setBaseBlendSpace2DNode(const eastl::string& node_name);
  const eastl::string& getBaseBlendSpace2DNode() const {
    return m_base_blend_space_2d_node;
  }
  void clearBaseBlendSpace2DNode() { m_base_blend_space_2d_node.clear(); }

  /// Blend2: lerp clip A (amount 0) toward clip B (amount 1) on the base clock.
  bool setBlend2Clips(const eastl::string& node_name,
                      const eastl::string& clip_a, const eastl::string& clip_b);
  void setBlend2Amount(const eastl::string& node_name, float amount);
  float getBlend2Amount(const eastl::string& node_name) const;
  const eastl::string& getBlend2ClipA(const eastl::string& node_name) const;
  const eastl::string& getBlend2ClipB(const eastl::string& node_name) const;

  bool setBaseBlend2Node(const eastl::string& node_name);
  const eastl::string& getBaseBlend2Node() const { return m_base_blend2_node; }
  void clearBaseBlend2Node() { m_base_blend2_node.clear(); }

  /// Blend2 bone filter: enabled allow-list. Other bones stay on clip A.
  void setBlend2BoneFilterEnabled(const eastl::string& node_name, bool enabled);
  bool getBlend2BoneFilterEnabled(const eastl::string& node_name) const;
  bool addBlend2BoneFilterBone(const eastl::string& node_name,
                               const eastl::string& bone);
  bool removeBlend2BoneFilterBone(const eastl::string& node_name,
                                  const eastl::string& bone);
  void clearBlend2BoneFilter(const eastl::string& node_name);
  bool blend2BoneFilterContains(const eastl::string& node_name,
                                const eastl::string& bone) const;

  /// TimeSeek: a request >= 0 seeks the dominant base clock on the next
  /// advance (that step's delta is not applied) or explicit sample, then
  /// returns to -1. Pose refreshes from other APIs (seekRuler, start/travel,
  /// requestOneShot, clipPlay, parameter edits) do not consume the request.
  /// explicit_elapse also dispatches method keys crossed by a forward seek.
  void setTimeSeekRequest(float seconds);
  float getTimeSeekRequest() const { return m_time_seek_request; }
  void setTimeSeekExplicitElapse(bool enabled) {
    m_time_seek_explicit_elapse = enabled;
  }
  bool getTimeSeekExplicitElapse() const {
    return m_time_seek_explicit_elapse;
  }

  /// StateMachine: named states with single-clip or BlendSpace1D/2D/Blend2 playback.
  bool setStateClip(const eastl::string& state_name,
                    const eastl::string& clip_name);
  bool setStateBlendSpace(const eastl::string& state_name,
                          const eastl::string& blend_space_node);
  bool setStateBlendSpace2D(const eastl::string& state_name,
                            const eastl::string& blend_space_node);
  bool setStateBlend2(const eastl::string& state_name,
                      const eastl::string& blend2_node);
  bool travel(const eastl::string& state_name);
  bool travel(const eastl::string& state_name, float fade_duration);
  bool start(const eastl::string& state_name);
  bool setStartState(const eastl::string& state_name);
  const eastl::string& getStartState() const { return m_start_state_name; }
  bool startDefaultState();
  const eastl::string& getCurrentStateName() const {
    return m_current_state_name;
  }
  bool getStateDefinition(const eastl::string& state_name,
                          AnimationStateDefinition& out_def) const;

  bool isStateCrossfading() const { return m_crossfade.active; }
  const eastl::string& getCrossfadeFromState() const {
    return m_crossfade.from_state_name;
  }
  const eastl::string& getCrossfadeToState() const {
    return m_crossfade.to_state_name;
  }
  float getCrossfadeDuration() const { return m_crossfade.duration; }
  float getCrossfadeElapsed() const { return m_crossfade.elapsed; }
  float getCrossfadeProgress() const;
  bool isCrossfadeFromCapturedPose() const {
    return m_crossfade.active && m_crossfade.use_captured_pose;
  }
  float getOneShotTime() const { return m_oneshot_time; }
  float getCurrentStateDuration() const { return getBaseLayerClipLength(); }

  /// Independent tree parameters (Phase 7 + Slice 1) for transition conditions.
  void setTreeParamBool(const eastl::string& name, bool value);
  bool getTreeParamBool(const eastl::string& name) const;
  void setTreeParamFloat(const eastl::string& name, float value);
  float getTreeParamFloat(const eastl::string& name) const;
  void setTreeParamInt(const eastl::string& name, int value);
  int getTreeParamInt(const eastl::string& name) const;
  void setTreeParamTrigger(const eastl::string& name, bool fired = true);
  void fireTreeParamTrigger(const eastl::string& name);
  void resetTreeParamTrigger(const eastl::string& name);
  bool getTreeParamTrigger(const eastl::string& name) const;

  using TreeParamVisitor = void (*)(const eastl::string& name,
                                    TreeParamKind kind, bool bool_val,
                                    float float_val, int int_val,
                                    void* userdata);
  void visitTreeParams(TreeParamVisitor visitor, void* userdata) const;

  using Blend2Visitor = void (*)(const eastl::string& node_name,
                                 const eastl::string& clip_a,
                                 const eastl::string& clip_b, float amount,
                                 void* userdata);
  void visitBlend2Nodes(Blend2Visitor visitor, void* userdata) const;

  eastl::vector<BlendSpaceSampleWeight> computeBlendSpace1DWeights(
      const eastl::string& node_name) const;
  eastl::vector<BlendSpaceSampleWeight> computeBlendSpace2DWeights(
      const eastl::string& node_name) const;

  bool addTransition(const StateMachineTransition& transition);
  void clearTransitions();
  using TransitionVisitor = void (*)(const StateMachineTransition& transition,
                                     void* userdata);
  void visitTransitions(TransitionVisitor visitor, void* userdata) const;

  void setCanvasNodePosition(const eastl::string& node_id, float x, float y);
  bool getCanvasNodePosition(const eastl::string& node_id, float& out_x,
                             float& out_y) const;
  using CanvasLayoutVisitor = void (*)(const eastl::string& node_id, float x,
                                       float y, void* userdata);
  void visitCanvasLayout(CanvasLayoutVisitor visitor, void* userdata) const;

  /// OneShot: insert a clip over the base graph, then return when finished.
  bool requestOneShot(const eastl::string& clip_name);
  bool isOneShotActive() const { return m_oneshot_active; }
  const eastl::string& getOneShotClipName() const { return m_oneshot_clip_name; }
  void clearOneShot();

  /// Clip Play: replace the tree base with a Clip Binding clip (hard cut).
  bool clipPlay(const eastl::string& clip_name);
  void clearClipPlay();
  bool isClipPlayOverride() const { return m_clip_play_active; }
  const eastl::string& getClipPlayClipName() const {
    return m_clip_play_clip_name;
  }
  float getClipPlayTime() const { return m_clip_play_time; }

  /// Edit Animation Window ruler: insert clip while OneShot occupies, else base dominant.
  float rulerPosition() const;
  float rulerLength() const;
  eastl::string rulerClipName() const;
  void seekRuler(float seconds);
  /// Authored OneShot clip slot (scene embed); does not start playback.
  bool setOneShotSlotClip(const eastl::string& clip_name);
  const eastl::string& getOneShotSlotClip() const { return m_oneshot_slot_clip; }

  /// AnimationTree Asset GUID reference (empty = embed-only Phase 4 path).
  void setAssetGuid(const eastl::string& guid) { m_asset_guid = guid; }
  const eastl::string& getAssetGuid() const { return m_asset_guid; }

  void clearAuthoredTopology();
  bool validateTopologyData(const AnimationTreeTopologyData& topology) const;
  bool applyTopologyData(const AnimationTreeTopologyData& topology);
  void exportTopologyData(AnimationTreeTopologyData& out_topology) const;
  void applyInstanceOverrides(const AnimationTreeInstanceOverrides& overrides);

  using BlendSpaceVisitor = void (*)(const eastl::string& node_name,
                                     const eastl::vector<BlendSpace1DPoint>& points,
                                     float scalar, void* userdata);
  void visitBlendSpaces(BlendSpaceVisitor visitor, void* userdata) const;

  using BlendSpace2DVisitor = void (*)(
      const eastl::string& node_name,
      const eastl::vector<BlendSpace2DPoint>& points, float x, float y,
      void* userdata);
  void visitBlendSpaces2D(BlendSpace2DVisitor visitor, void* userdata) const;

  using StateVisitor = void (*)(const eastl::string& state_name,
                                AnimationStatePlaybackKind kind,
                                const eastl::string& clip_name,
                                const eastl::string& blend_space_node,
                                void* userdata);
  void visitStates(StateVisitor visitor, void* userdata) const;

  void advance(float delta_seconds);

  void sampleOntoSkeleton(Skeleton& skeleton);
  void sampleBoundSkeleton();

  /// Resolve a clip logical name to its GUID via the co-located AnimationPlayer map.
  bool resolveClipGuid(const eastl::string& name, eastl::string& out_guid) const;

  /// Pointer into the player's stored clip. Do not keep across inject/erase.
  const AnimationClipData* resolveClipForName(const eastl::string& name) const;

 private:
  void syncPlayerSamplingBlock();
  void syncPlayerPlaybackClock();
  void notifyPlayerPoseApplied();
  float getDominantBasePlaybackPosition() const;
  float getDominantBaseClipLength() const;
  /// Clip length of the StateMachine / BlendSpace base layer (not OneShot / Clip Play).
  float getBaseLayerClipLength() const;
  float getStateClipLength(const AnimationStateDefinition& state) const;
  const AnimationClipData* resolveDominantBaseClip() const;
  const AnimationClipData* resolveBaseLayerDominantClip() const;
  void dispatchDominantMethodKeysCrossed(float prev_time, float new_time);
  void resetMethodDispatchClock(float clock = 0.0f);
  void sampleBaseOntoSkeleton(Skeleton& skeleton);
  void sampleStateMachineBaseOntoSkeleton(Skeleton& skeleton);
  void sampleStateOntoSkeleton(Skeleton& skeleton,
                               const AnimationStateDefinition& state,
                               float sample_time);
  bool applyStatePlayback(const AnimationStateDefinition& state);
  bool beginStateTransition(const eastl::string& state_name,
                            float fade_duration, bool reset_target_time);
  void clearCrossfade();
  bool isCurrentStateAtEnd() const;
  bool evaluateTransitions();
  bool evaluateTransitionCondition(const StateMachineTransition& edge) const;
  bool evaluateSingleCondition(
      const StateMachineTransitionCondition& cond) const;
  bool resolveConditionFloat(const StateMachineTransitionCondition& cond,
                             float& out_value) const;
  bool sampleBlendSpace1DOntoSkeletonAt(Skeleton& skeleton,
                                        const eastl::string& node_name,
                                        float scalar, float sample_time);
  bool sampleBlendSpace2DOntoSkeletonAt(Skeleton& skeleton,
                                        const eastl::string& node_name, float x,
                                        float y, float sample_time);
  const AnimationClipData* resolveDominantBlendSpace2DClip(
      const eastl::string& node_name, float x, float y) const;
  bool consumeTimeSeek();
  void samplePoseOntoSkeleton(Skeleton& skeleton);
  void refreshBoundSkeleton();
  bool sampleBlend2OntoSkeletonAt(Skeleton& skeleton,
                                  const eastl::string& node_name,
                                  float sample_time);
  const AnimationClipData* resolveDominantBlend2Clip(
      const eastl::string& node_name) const;

  AnimationPlayer* m_animation_player{nullptr};
  Skeleton* m_sampling_skeleton{nullptr};
  SkeletonModifierChainFn m_skeleton_modifier_chain_fn{nullptr};
  void* m_skeleton_modifier_chain_userdata{nullptr};
  bool m_active{false};
  eastl::string m_sample_clip_name;
  float m_sample_time{0.0f};
  eastl::string m_add2_clip_name;
  float m_add2_weight{0.0f};
  float m_add2_time{0.0f};
  bool m_add2_bone_filter_enabled{false};
  eastl::hash_set<eastl::string> m_add2_bone_filter;
  struct Blend2Node {
    eastl::string clip_a;
    eastl::string clip_b;
    float amount{0.0f};
    bool bone_filter_enabled{false};
    eastl::hash_set<eastl::string> bone_filter;
  };
  eastl::hash_map<eastl::string, Blend2Node> m_blend2_nodes;
  eastl::string m_base_blend2_node;
  float m_time_seek_request{-1.0f};
  bool m_time_seek_explicit_elapse{false};
  struct BlendSpace1DRange {
    float min_scalar{0.0f};
    float max_scalar{1.0f};
  };
  struct BlendSpace2DRange {
    float min_x{-1.0f};
    float max_x{1.0f};
    float min_y{-1.0f};
    float max_y{1.0f};
  };
  eastl::hash_map<eastl::string, eastl::vector<BlendSpace1DPoint>> m_blend_spaces;
  eastl::hash_map<eastl::string, float> m_blend_space_scalars;
  eastl::hash_map<eastl::string, BlendSpace1DRange> m_blend_space_1d_ranges;
  eastl::string m_base_blend_space_node;
  eastl::hash_map<eastl::string, eastl::vector<BlendSpace2DPoint>>
      m_blend_spaces_2d;
  eastl::hash_map<eastl::string, BlendSpace2DParam> m_blend_space_2d_params;
  eastl::hash_map<eastl::string, BlendSpace2DRange> m_blend_space_2d_ranges;
  eastl::string m_base_blend_space_2d_node;
  eastl::hash_map<eastl::string, AnimationStateDefinition> m_states;
  eastl::string m_current_state_name;
  eastl::string m_start_state_name;
  struct StateCrossfade {
    bool active{false};
    eastl::string from_state_name;
    AnimationStateDefinition from_state_def;
    float from_sample_time{0.0f};
    bool use_captured_pose{false};
    eastl::vector<BoneTransform> captured_from_pose;
    eastl::string to_state_name;
    float duration{0.0f};
    float elapsed{0.0f};
  };
  StateCrossfade m_crossfade;
  bool m_loop_end_crossed_this_step{false};
  struct TreeParam {
    TreeParamKind kind{TreeParamKind::Float};
    bool bool_value{false};
    float float_value{0.0f};
    int int_value{0};
  };
  eastl::hash_map<eastl::string, TreeParam> m_tree_params;
  eastl::vector<StateMachineTransition> m_transitions;
  eastl::hash_map<eastl::string, BlendSpace2DParam> m_canvas_layout;
  bool m_oneshot_active{false};
  eastl::string m_oneshot_clip_name;
  float m_oneshot_time{0.0f};
  eastl::string m_oneshot_slot_clip;
  bool m_clip_play_active{false};
  eastl::string m_clip_play_clip_name;
  float m_clip_play_time{0.0f};
  float m_method_prev_clock{0.0f};
  eastl::string m_asset_guid;
  float m_skeleton_modifier_delta_seconds{0.0f};
};

}  // namespace Blunder
