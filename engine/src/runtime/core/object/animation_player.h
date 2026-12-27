#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/hash_map.h"
#include "EASTL/string.h"
#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include "runtime/resource/asset/asset_descriptor.h"

#include "runtime/core/object/object_id.h"
#include "runtime/core/object/skeleton_modifier.h"

namespace Blunder {

class AnimationTree;
class Skeleton;
class AnimationPlayer;

using AnimationClipResolveFn = bool (*)(void* userdata, const eastl::string& guid,
                                        AnimationClipData& out_clip);
using PoseAppliedFn = void (*)(AnimationPlayer& player, void* userdata);
using FinishedFn = void (*)(AnimationPlayer& player, void* userdata);

class BLUNDER_CORE_API AnimationPlayer {
 public:
  AnimationPlayer() = default;
  ~AnimationPlayer() = default;
  AnimationPlayer(const AnimationPlayer&) = delete;
  AnimationPlayer& operator=(const AnimationPlayer&) = delete;
  AnimationPlayer(AnimationPlayer&&) = default;
  AnimationPlayer& operator=(AnimationPlayer&&) = default;

  struct ClipBinding final {
    eastl::string name;
    eastl::string guid;
  };

  size_t getClipMapEntryCount() const { return m_name_to_guid.size(); }

  using ClipBindingVisitorFn = void (*)(const eastl::string& name,
                                        const eastl::string& guid, void* userdata);
  void visitClipBindings(ClipBindingVisitorFn visitor, void* userdata) const;

  void setClipGuid(const eastl::string& name, const eastl::string& guid);
  bool getClipGuid(const eastl::string& name, eastl::string& out_guid) const;
  void clearClipGuid(const eastl::string& name);
  void clearAllClipGuids();
  eastl::vector<ClipBinding> getClipBindings() const;
  void setClipBindings(const eastl::vector<ClipBinding>& bindings);

  void setClipResolver(AnimationClipResolveFn resolver, void* userdata);
  void injectClipData(const eastl::string& guid, AnimationClipData clip);

  /// Pointer into heap-owned clip data. Survives inject of other clips.
  /// Invalidated if this guid is injected again or erased.
  const AnimationClipData* resolveClipForName(const eastl::string& name);

  bool play(const eastl::string& name);
  /// Play with optional crossfade. fade_seconds <= 0 is a hard cut (Phase 1).
  bool play(const eastl::string& name, float fade_seconds);
  /// Hard snap: clears crossfade and dual-slot blend, then plays \a name from the start.
  bool snapPlay(const eastl::string& name);
  /// Hard snap using already-resolved clip data (used by Sync Group Fire batch apply).
  void snapPlayWithClip(const eastl::string& name, const AnimationClipData& clip);
  void stop();

  bool isCrossfading() const { return m_crossfade_active; }

  /// Assign a mapped clip name to slot 0 or 1 (Phase 2 two-slot model).
  bool setSlot(int slot_index, const eastl::string& name);
  const eastl::string& getSlotClipName(int slot_index) const;

  void setBlendWeight(float weight);
  float getBlendWeight() const { return m_blend_weight; }

  void setTimeScale(float scale);
  float getTimeScale() const { return m_time_scale; }

  bool isPlaying() const { return m_playing; }
  void setLoop(bool loop) { m_loop = loop; }
  bool isLooping() const { return m_loop; }

  /// Seek the active clip to \a seconds (clamped). No-op if not playing.
  void seekPlayback(float seconds);

  const eastl::string& getCurrentClipName() const { return m_current_clip_name; }
  float getPlaybackPosition() const;
  float getClipLength() const {
    return m_tree_blocks_sampling ? m_tree_clip_length : m_clip_length;
  }

  void advance(float delta_seconds);

  void addPoseAppliedListener(PoseAppliedFn fn, void* userdata);
  void clearPoseAppliedListeners();

  /// Raised when a non-looping clip reaches its natural end (not on stop()).
  void addFinishedListener(FinishedFn fn, void* userdata);
  void clearFinishedListeners();

  /// Co-located Skeleton only (set by Object). When bound, play/advance sample poses.
  void bindSamplingSkeleton(Skeleton* skeleton);
  void bindSkeletonModifierChain(SkeletonModifierChainFn fn, void* userdata);
  /// Seconds passed to SpringBone during the current advance. Zero outside advance.
  float getSkeletonModifierDeltaTime() const {
    return m_skeleton_modifier_delta_seconds;
  }
  void sampleOntoSkeleton(Skeleton& skeleton);

  /// Co-located AnimationTree (set by Object / tree bind). Non-owning.
  void bindAnimationTree(AnimationTree* tree);
  AnimationTree* getAnimationTree() { return m_bound_tree; }
  const AnimationTree* getAnimationTree() const { return m_bound_tree; }

  void bindOwnerObject(ObjectId owner_id) { m_owner_object_id = owner_id; }
  ObjectId getOwnerObjectId() const { return m_owner_object_id; }

  /// When an active AnimationTree owns sampling, Player SHALL NOT write bones.
  void setTreeBlocksSampling(bool blocks);
  bool isTreeBlockingSampling() const { return m_tree_blocks_sampling; }

  /// Active-tree dominant-clip clock mirrored for PlaybackPosition / ClipLength.
  void syncTreePlaybackClock(float position, float clip_length);
  void notifyPoseAppliedFromTree();

  /// Re-apply current playback state to the bound skeleton (e.g. tree deactivated).
  void resampleBoundSkeleton();

 private:
  void notifyPoseApplied();
  void notifyFinished();
  void applyModifiersThenNotifyPoseApplied(Skeleton& skeleton);

  struct PoseAppliedListener {
    PoseAppliedFn fn{nullptr};
    void* userdata{nullptr};
  };

  struct FinishedListener {
    FinishedFn fn{nullptr};
    void* userdata{nullptr};
  };

  const AnimationClipData* resolveClip(const eastl::string& guid);
  const AnimationClipData* resolveDominantClip() const;
  void dispatchDominantMethodKeysCrossed(float prev_time, float new_time);
  void resetMethodDispatchClock(float clock = 0.0f);
  const AnimationClipData* resolveSlotClip(int slot_index) const;
  bool hasActiveSlot() const;
  void advanceSlot(int slot_index, float delta_seconds);
  void beginClip(const eastl::string& name, const AnimationClipData& clip);
  void sampleBoundSkeleton();
  void clearCrossfade();
  void advanceCrossfade(float delta_seconds);
  bool beginCrossfade(const eastl::string& name, float fade_seconds);
  int getDominantSlotIndex() const;
  static float clamp01(float value);
  static float lerp(float a, float b, float t);

  static constexpr int k_slot_count = 2;

  eastl::hash_map<eastl::string, eastl::string> m_name_to_guid;
  eastl::hash_map<eastl::string, eastl::unique_ptr<AnimationClipData>>
      m_injected_clips;
  AnimationClipResolveFn m_resolver{nullptr};
  void* m_resolver_userdata{nullptr};

  eastl::string m_current_clip_name;
  AnimationClipData m_current_clip;
  bool m_has_current_clip{false};
  Skeleton* m_sampling_skeleton{nullptr};
  SkeletonModifierChainFn m_skeleton_modifier_chain_fn{nullptr};
  void* m_skeleton_modifier_chain_userdata{nullptr};
  AnimationTree* m_bound_tree{nullptr};
  ObjectId m_owner_object_id{k_invalid_object_id};
  float m_method_prev_clock{0.0f};
  float m_position{0.0f};
  float m_clip_length{0.0f};
  bool m_playing{false};
  bool m_loop{false};
  eastl::string m_slot_clip_names[k_slot_count];
  float m_slot_positions[k_slot_count]{0.0f, 0.0f};
  float m_blend_weight{0.0f};
  float m_time_scale{1.0f};
  bool m_crossfade_active{false};
  float m_crossfade_elapsed{0.0f};
  float m_crossfade_duration{0.0f};
  float m_crossfade_start_weight{0.0f};
  float m_crossfade_target_weight{0.0f};
  eastl::vector<PoseAppliedListener> m_pose_applied_listeners;
  eastl::vector<FinishedListener> m_finished_listeners;
  bool m_tree_blocks_sampling{false};
  float m_tree_playback_position{0.0f};
  float m_tree_clip_length{0.0f};
  float m_skeleton_modifier_delta_seconds{0.0f};
};

}  // namespace Blunder
