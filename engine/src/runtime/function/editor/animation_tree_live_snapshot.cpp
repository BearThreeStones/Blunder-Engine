#include "runtime/function/editor/animation_tree_live_snapshot.h"

#include <algorithm>
#include <cmath>

#include "runtime/function/editor/animation_tree_canvas_document.h"

namespace Blunder {
namespace {

float clamp01(float value) {
  if (!std::isfinite(value) || value <= 0.0f) {
    return 0.0f;
  }
  if (value >= 1.0f) {
    return 1.0f;
  }
  return value;
}

AnimationTreeLiveParamKind mapParamKind(TreeParamKind kind) {
  switch (kind) {
    case TreeParamKind::Bool:
      return AnimationTreeLiveParamKind::Bool;
    case TreeParamKind::Int:
      return AnimationTreeLiveParamKind::Int;
    case TreeParamKind::Trigger:
      return AnimationTreeLiveParamKind::Trigger;
    case TreeParamKind::Float:
    default:
      return AnimationTreeLiveParamKind::Float;
  }
}

void copyWeights(const eastl::vector<BlendSpaceSampleWeight>& src,
                 eastl::vector<AnimationTreeLiveSampleWeight>& dst) {
  dst.reserve(src.size());
  for (const BlendSpaceSampleWeight& w : src) {
    AnimationTreeLiveSampleWeight entry;
    entry.point_index = w.point_index;
    entry.clip_name = w.clip_name;
    entry.weight = w.weight;
    dst.push_back(eastl::move(entry));
  }
}

}  // namespace

AnimationTreeLiveSnapshot collectAnimationTreeLiveSnapshot(
    const AnimationTree* tree, ObjectId entity_id,
    const eastl::string& entity_name) {
  AnimationTreeLiveSnapshot snap;
  snap.entity_id = entity_id;
  snap.entity_name = entity_name;
  if (tree == nullptr) {
    return snap;
  }

  snap.valid = true;
  snap.tree_active = tree->isActive();
  snap.asset_guid = tree->getAssetGuid();

  snap.active_state = tree->getCurrentStateName();
  if (!snap.active_state.empty()) {
    AnimationStateDefinition state_def;
    if (tree->getStateDefinition(snap.active_state, state_def)) {
      snap.active_state_kind = state_def.kind;
      snap.active_state_target =
          state_def.kind == AnimationStatePlaybackKind::Clip
              ? state_def.clip_name
              : state_def.blend_space_node;
    }
  }
  snap.state_time = tree->getSampleTime();
  snap.state_duration = tree->getCurrentStateDuration();
  snap.state_normalized_progress =
      snap.state_duration > 0.0f ? clamp01(snap.state_time / snap.state_duration)
                                 : 0.0f;

  snap.crossfade.in_crossfade = tree->isStateCrossfading();
  if (snap.crossfade.in_crossfade) {
    snap.crossfade.from_state = tree->getCrossfadeFromState();
    snap.crossfade.to_state = tree->getCrossfadeToState();
    snap.crossfade.fade_duration = tree->getCrossfadeDuration();
    snap.crossfade.fade_elapsed = tree->getCrossfadeElapsed();
    snap.crossfade.fade_progress = tree->getCrossfadeProgress();
    snap.crossfade.from_captured_pose = tree->isCrossfadeFromCapturedPose();
  }

  struct Bs1DCtx {
    const AnimationTree* tree;
    eastl::vector<AnimationTreeLiveBlendSpace1D>* out;
  } bs1d_ctx{tree, &snap.blend_spaces_1d};
  tree->visitBlendSpaces(
      [](const eastl::string& node_name,
         const eastl::vector<BlendSpace1DPoint>& /*points*/, float scalar,
         void* userdata) {
        auto* ctx = static_cast<Bs1DCtx*>(userdata);
        AnimationTreeLiveBlendSpace1D entry;
        entry.node_name = node_name;
        entry.cursor = scalar;
        copyWeights(ctx->tree->computeBlendSpace1DWeights(node_name),
                    entry.active_weights);
        ctx->out->push_back(eastl::move(entry));
      },
      &bs1d_ctx);
  std::sort(snap.blend_spaces_1d.begin(), snap.blend_spaces_1d.end(),
            [](const AnimationTreeLiveBlendSpace1D& a,
               const AnimationTreeLiveBlendSpace1D& b) {
              return a.node_name < b.node_name;
            });

  struct Bs2DCtx {
    const AnimationTree* tree;
    eastl::vector<AnimationTreeLiveBlendSpace2D>* out;
  } bs2d_ctx{tree, &snap.blend_spaces_2d};
  tree->visitBlendSpaces2D(
      [](const eastl::string& node_name,
         const eastl::vector<BlendSpace2DPoint>& /*points*/, float x, float y,
         void* userdata) {
        auto* ctx = static_cast<Bs2DCtx*>(userdata);
        AnimationTreeLiveBlendSpace2D entry;
        entry.node_name = node_name;
        entry.cursor_x = x;
        entry.cursor_y = y;
        copyWeights(ctx->tree->computeBlendSpace2DWeights(node_name),
                    entry.active_weights);
        ctx->out->push_back(eastl::move(entry));
      },
      &bs2d_ctx);
  std::sort(snap.blend_spaces_2d.begin(), snap.blend_spaces_2d.end(),
            [](const AnimationTreeLiveBlendSpace2D& a,
               const AnimationTreeLiveBlendSpace2D& b) {
              return a.node_name < b.node_name;
            });

  tree->visitBlend2Nodes(
      [](const eastl::string& node_name, const eastl::string& clip_a,
         const eastl::string& clip_b, float amount, void* userdata) {
        auto* out = static_cast<eastl::vector<AnimationTreeLiveBlend2>*>(userdata);
        AnimationTreeLiveBlend2 entry;
        entry.node_name = node_name;
        entry.clip_a = clip_a;
        entry.clip_b = clip_b;
        entry.amount = amount;
        out->push_back(eastl::move(entry));
      },
      &snap.blend2_nodes);
  std::sort(snap.blend2_nodes.begin(), snap.blend2_nodes.end(),
            [](const AnimationTreeLiveBlend2& a,
               const AnimationTreeLiveBlend2& b) {
              return a.node_name < b.node_name;
            });

  snap.oneshot.active = tree->isOneShotActive();
  snap.oneshot.clip_name = tree->getOneShotClipName();
  snap.oneshot.elapsed = tree->getOneShotTime();
  if (snap.oneshot.active && !snap.oneshot.clip_name.empty()) {
    if (const AnimationClipData* clip =
            tree->resolveClipForName(snap.oneshot.clip_name)) {
      snap.oneshot.duration = clip->duration;
    }
  }
  snap.oneshot.normalized_progress =
      (snap.oneshot.active && snap.oneshot.duration > 0.0f)
          ? clamp01(snap.oneshot.elapsed / snap.oneshot.duration)
          : 0.0f;

  snap.add2.clip_name = tree->getAdd2ClipName();
  snap.add2.weight = tree->getAdd2Weight();
  snap.add2.time = tree->getAdd2Time();
  snap.add2.bone_filter_enabled = tree->getAdd2BoneFilterEnabled();

  tree->visitTreeParams(
      [](const eastl::string& name, TreeParamKind kind, bool bool_val,
         float float_val, int int_val, void* userdata) {
        auto* out =
            static_cast<eastl::vector<AnimationTreeLiveParamEntry>*>(userdata);
        AnimationTreeLiveParamEntry entry;
        entry.name = name;
        entry.kind = mapParamKind(kind);
        entry.bool_value = bool_val;
        entry.float_value = float_val;
        entry.int_value = int_val;
        out->push_back(eastl::move(entry));
      },
      &snap.params);
  std::sort(snap.params.begin(), snap.params.end(),
            [](const AnimationTreeLiveParamEntry& a,
               const AnimationTreeLiveParamEntry& b) {
              return a.name < b.name;
            });

  return snap;
}

bool scrubAnimationTreeParamBool(AnimationTree* tree,
                                 const eastl::string& name, bool value) {
  if (tree == nullptr || name.empty()) {
    return false;
  }
  tree->setTreeParamBool(name, value);
  return true;
}

bool scrubAnimationTreeParamFloat(AnimationTree* tree,
                                  const eastl::string& name, float value) {
  if (tree == nullptr || name.empty()) {
    return false;
  }
  tree->setTreeParamFloat(name, value);
  return true;
}

bool scrubAnimationTreeParamInt(AnimationTree* tree, const eastl::string& name,
                                int value) {
  if (tree == nullptr || name.empty()) {
    return false;
  }
  tree->setTreeParamInt(name, value);
  return true;
}

bool triggerAnimationTreeParam(AnimationTree* tree, const eastl::string& name) {
  if (tree == nullptr || name.empty()) {
    return false;
  }
  tree->fireTreeParamTrigger(name);
  return true;
}

bool scrubAnimationTreeBlendSpace1D(AnimationTree* tree,
                                    const eastl::string& node_name,
                                    float scalar) {
  if (tree == nullptr || node_name.empty()) {
    return false;
  }
  tree->setBlendSpaceScalar(node_name, scalar);
  return true;
}

bool scrubAnimationTreeBlendSpace2D(AnimationTree* tree,
                                    const eastl::string& node_name, float x,
                                    float y) {
  if (tree == nullptr || node_name.empty()) {
    return false;
  }
  tree->setBlendSpace2DParam(node_name, x, y);
  return true;
}

bool scrubAnimationTreeBlend2Amount(AnimationTree* tree,
                                    const eastl::string& node_name,
                                    float amount) {
  if (tree == nullptr || node_name.empty()) {
    return false;
  }
  tree->setBlend2Amount(node_name, amount);
  return true;
}

bool scrubAnimationTreeAdd2Weight(AnimationTree* tree, float weight) {
  if (tree == nullptr) {
    return false;
  }
  tree->setAdd2Weight(weight);
  return true;
}

bool triggerAnimationTreeOneShot(AnimationTree* tree,
                                 const eastl::string& clip_name) {
  if (tree == nullptr) {
    return false;
  }
  return tree->requestOneShot(clip_name);
}

bool scrubAnimationTreeTravel(AnimationTree* tree,
                              const eastl::string& state_name,
                              float fade_duration) {
  if (tree == nullptr) {
    return false;
  }
  return tree->travel(state_name, fade_duration);
}

bool applyDocumentTopologyToLiveTree(const AnimationTreeCanvasDocument& doc,
                                     AnimationTree* tree) {
  if (!doc.isOpen() || tree == nullptr) {
    return false;
  }
  if (!tree->validateTopologyData(doc.topology())) {
    return false;
  }
  const bool was_active = tree->isActive();
  const eastl::string prev_state = tree->getCurrentStateName();
  const float prev_time = tree->getSampleTime();
  AnimationTreeTopologyData backup;
  tree->exportTopologyData(backup);
  const eastl::string prev_guid = tree->getAssetGuid();

  if (!tree->applyTopologyData(doc.topology())) {
    tree->applyTopologyData(backup);
    tree->setAssetGuid(prev_guid);
    AnimationStateDefinition restore_def;
    if (!prev_state.empty() &&
        tree->getStateDefinition(prev_state, restore_def)) {
      tree->travel(prev_state);
      tree->setSampleTime(prev_time);
    } else if (!tree->getStartState().empty()) {
      tree->startDefaultState();
    }
    tree->setActive(was_active);
    return false;
  }
  if (!doc.assetGuid().empty()) {
    tree->setAssetGuid(doc.assetGuid());
  }

  AnimationStateDefinition def;
  if (!prev_state.empty() && tree->getStateDefinition(prev_state, def)) {
    tree->travel(prev_state);
    tree->setSampleTime(prev_time);
  } else if (!tree->getStartState().empty()) {
    tree->startDefaultState();
  }

  if (was_active) {
    tree->setActive(true);
  }
  return true;
}

}  // namespace Blunder
