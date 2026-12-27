#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object_id.h"

namespace Blunder {

class AnimationTreeCanvasDocument;

enum class AnimationTreeLiveParamKind : uint8_t {
  Bool = 0,
  Float = 1,
  Int = 2,
  Trigger = 3,
};

struct AnimationTreeLiveParamEntry {
  eastl::string name;
  AnimationTreeLiveParamKind kind{AnimationTreeLiveParamKind::Float};
  bool bool_value{false};
  float float_value{0.0f};
  int int_value{0};
};

struct AnimationTreeLiveSampleWeight {
  size_t point_index{0};
  eastl::string clip_name;
  float weight{0.0f};
};

struct AnimationTreeLiveBlendSpace1D {
  eastl::string node_name;
  float cursor{0.0f};
  eastl::vector<AnimationTreeLiveSampleWeight> active_weights;
};

struct AnimationTreeLiveBlendSpace2D {
  eastl::string node_name;
  float cursor_x{0.0f};
  float cursor_y{0.0f};
  eastl::vector<AnimationTreeLiveSampleWeight> active_weights;
};

struct AnimationTreeLiveBlend2 {
  eastl::string node_name;
  eastl::string clip_a;
  eastl::string clip_b;
  float amount{0.0f};
};

struct AnimationTreeLiveCrossfade {
  bool in_crossfade{false};
  eastl::string from_state;
  eastl::string to_state;
  float fade_duration{0.0f};
  float fade_elapsed{0.0f};
  float fade_progress{0.0f};  // clamped [0, 1]
  bool from_captured_pose{false};
};

struct AnimationTreeLiveOneShot {
  bool active{false};
  eastl::string clip_name;
  float elapsed{0.0f};
  float duration{0.0f};
  float normalized_progress{0.0f};  // clamped [0, 1]
};

struct AnimationTreeLiveAdd2 {
  eastl::string clip_name;
  float weight{0.0f};
  float time{0.0f};
  bool bone_filter_enabled{false};
};

/// Device-free, Slint-free snapshot of a live AnimationTree for debugging and
/// inspector projection.
struct AnimationTreeLiveSnapshot {
  bool valid{false};
  bool tree_active{false};
  ObjectId entity_id{k_invalid_object_id};
  eastl::string entity_name;
  eastl::string asset_guid;

  eastl::string active_state;
  AnimationStatePlaybackKind active_state_kind{AnimationStatePlaybackKind::Clip};
  eastl::string active_state_target;
  float state_time{0.0f};
  float state_duration{0.0f};
  float state_normalized_progress{0.0f};  // clamped [0, 1]

  AnimationTreeLiveCrossfade crossfade;
  eastl::vector<AnimationTreeLiveBlendSpace1D> blend_spaces_1d;
  eastl::vector<AnimationTreeLiveBlendSpace2D> blend_spaces_2d;
  eastl::vector<AnimationTreeLiveBlend2> blend2_nodes;
  AnimationTreeLiveOneShot oneshot;
  AnimationTreeLiveAdd2 add2;
  eastl::vector<AnimationTreeLiveParamEntry> params;
};

/// Collects a deterministic live snapshot from `tree`.
/// When `tree == nullptr`, returns a clean offline snapshot (`valid == false`).
BLUNDER_CORE_API AnimationTreeLiveSnapshot collectAnimationTreeLiveSnapshot(
    const AnimationTree* tree,
    ObjectId entity_id = k_invalid_object_id,
    const eastl::string& entity_name = {});

/// Live parameter write / scrub helpers. All return false safely when
/// `tree == nullptr` (allowing Slice 2 to fall back cleanly to offline editing).
BLUNDER_CORE_API bool scrubAnimationTreeParamBool(AnimationTree* tree,
                                 const eastl::string& name, bool value);
BLUNDER_CORE_API bool scrubAnimationTreeParamFloat(AnimationTree* tree,
                                  const eastl::string& name, float value);
BLUNDER_CORE_API bool scrubAnimationTreeParamInt(AnimationTree* tree, const eastl::string& name,
                                int value);
BLUNDER_CORE_API bool triggerAnimationTreeParam(AnimationTree* tree, const eastl::string& name);
BLUNDER_CORE_API bool scrubAnimationTreeBlendSpace1D(AnimationTree* tree,
                                    const eastl::string& node_name,
                                    float scalar);
BLUNDER_CORE_API bool scrubAnimationTreeBlendSpace2D(AnimationTree* tree,
                                    const eastl::string& node_name, float x,
                                    float y);
BLUNDER_CORE_API bool scrubAnimationTreeBlend2Amount(AnimationTree* tree,
                                    const eastl::string& node_name,
                                    float amount);
BLUNDER_CORE_API bool scrubAnimationTreeAdd2Weight(AnimationTree* tree, float weight);
BLUNDER_CORE_API bool triggerAnimationTreeOneShot(AnimationTree* tree,
                                 const eastl::string& clip_name);
BLUNDER_CORE_API bool scrubAnimationTreeTravel(AnimationTree* tree,
                              const eastl::string& state_name,
                              float fade_duration = 0.0f);

/// Re-applies an open canvas document's topology onto a bound live AnimationTree,
/// preserving active flag and re-entering the current state (or start_state) if valid.
BLUNDER_CORE_API bool applyDocumentTopologyToLiveTree(const AnimationTreeCanvasDocument& doc,
                                     AnimationTree* tree);

}  // namespace Blunder
