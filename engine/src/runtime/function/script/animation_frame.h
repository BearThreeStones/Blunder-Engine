#pragma once

#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/function/script/play_tick_gate.h"

namespace Blunder {

/// Play Mode frame: Behaviour Ready/Tick → animation advance/sample → PoseApplied.
inline void tickObjectAnimationPlayFrame(Object* object, float delta_time,
                                          bool play_paused,
                                          bool advance_visual_animations = false) {
  if (object == nullptr) {
    return;
  }
  dispatchObjectLifecycle(object, delta_time, play_paused);
  if (play_paused && !advance_visual_animations) {
    return;
  }
  struct AdvanceScope {
    AdvanceScope() { BehaviourFrameTrace::current().in_advance = true; }
    ~AdvanceScope() { BehaviourFrameTrace::current().in_advance = false; }
  };

  AnimationTree* tree = object->getAnimationTree();
  if (tree != nullptr && tree->isActive()) {
    const auto anim_t0 = std::chrono::steady_clock::now();
    {
      AdvanceScope scope;
      tree->advance(delta_time);
    }
    BehaviourFrameTrace::current().anim_ms +=
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - anim_t0)
            .count();
    return;
  }
  AnimationPlayer* player = object->getAnimationPlayer();
  if (player == nullptr) {
    return;
  }
  const auto anim_t0 = std::chrono::steady_clock::now();
  {
    AdvanceScope scope;
    player->advance(delta_time);
  }
  BehaviourFrameTrace::current().anim_ms +=
      std::chrono::duration<double, std::milli>(
          std::chrono::steady_clock::now() - anim_t0)
          .count();
}

/// Edit preview: advance/sample only (no Behaviour Tick).
inline void tickObjectAnimationPreviewFrame(Object* object, float delta_time) {
  if (object == nullptr) {
    return;
  }
  AnimationTree* tree = object->getAnimationTree();
  if (tree != nullptr && tree->isActive()) {
    tree->advance(delta_time);
    return;
  }
  AnimationPlayer* player = object->getAnimationPlayer();
  if (player == nullptr) {
    return;
  }
  player->advance(delta_time);
}

}  // namespace Blunder
