#include "runtime/core/object/animation_sampler.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/animation_tree_asset.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/core/reflection/message_dispatch.h"
#include "runtime/resource/asset/asset_yaml.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_near(const char* label, float actual, float expected,
                 float eps = 1.0e-3f) {
  if (std::fabs(actual - expected) > eps) {
    std::fprintf(stderr, "FAIL %s: actual=%.6f expected=%.6f\n", label, actual,
                 expected);
    ++g_failures;
  }
}

using namespace Blunder;

AnimationClipData makeTranslationClip(const char* name, float duration,
                                      const Vec3& value,
                                      const Quat& rot = glm::identity<Quat>(),
                                      const Vec3& scale = Vec3(1.0f)) {
  AnimationClipData clip;
  clip.name = name;
  clip.duration = duration;

  AnimationTrack t_track;
  t_track.bone = "Root";
  t_track.channel = AnimationChannel::Translation;
  t_track.interpolation = AnimationInterpolation::Linear;
  AnimationKeyframe tk0;
  tk0.time = 0.0f;
  tk0.value = {value.x, value.y, value.z};
  AnimationKeyframe tk1;
  tk1.time = duration > 0.0f ? duration : 0.0f;
  tk1.value = {value.x, value.y, value.z};
  t_track.keys.push_back(tk0);
  if (duration > 0.0f) {
    t_track.keys.push_back(tk1);
  }
  clip.tracks.push_back(t_track);

  AnimationTrack r_track;
  r_track.bone = "Root";
  r_track.channel = AnimationChannel::Rotation;
  r_track.interpolation = AnimationInterpolation::Linear;
  AnimationKeyframe rk0;
  rk0.time = 0.0f;
  rk0.value = {rot.x, rot.y, rot.z, rot.w};
  AnimationKeyframe rk1;
  rk1.time = duration > 0.0f ? duration : 0.0f;
  rk1.value = {rot.x, rot.y, rot.z, rot.w};
  r_track.keys.push_back(rk0);
  if (duration > 0.0f) {
    r_track.keys.push_back(rk1);
  }
  clip.tracks.push_back(r_track);

  AnimationTrack s_track;
  s_track.bone = "Root";
  s_track.channel = AnimationChannel::Scale;
  s_track.interpolation = AnimationInterpolation::Linear;
  AnimationKeyframe sk0;
  sk0.time = 0.0f;
  sk0.value = {scale.x, scale.y, scale.z};
  AnimationKeyframe sk1;
  sk1.time = duration > 0.0f ? duration : 0.0f;
  sk1.value = {scale.x, scale.y, scale.z};
  s_track.keys.push_back(sk0);
  if (duration > 0.0f) {
    s_track.keys.push_back(sk1);
  }
  clip.tracks.push_back(s_track);

  return clip;
}

struct Rig {
  ObjectId id{k_invalid_object_id};
  Skeleton* skeleton{nullptr};
  AnimationPlayer* player{nullptr};
  AnimationTree* tree{nullptr};

  Rig() {
    ObjectDB::clear();
    id = ObjectDB::create();
    Object* obj = ObjectDB::get(id);
    skeleton = obj->ensureSkeleton();
    player = obj->ensureAnimationPlayer();
    tree = obj->ensureAnimationTree();
    skeleton->addBone("Root", -1);
    skeleton->setBoneInverseBind(0, Mat4(1.0f));
    skeleton->resetPoseToRest();
    tree->bindAnimationPlayer(player);
    tree->bindSamplingSkeleton(skeleton);
    player->setLoop(false);
  }

  ~Rig() {
    ObjectDB::destroy(id);
    ObjectDB::clear();
  }

  void addClip(const char* name, const char* guid,
               const AnimationClipData& clip) {
    player->setClipGuid(name, guid);
    player->injectClipData(guid, clip);
  }
};

void test_crossfade_clip_to_clip_translation_scale_and_shortest_arc_slerp() {
  Rig rig;
  const Quat q_a = glm::angleAxis(glm::radians(0.0f), Vec3(0.0f, 0.0f, 1.0f));
  // Antipodal-hemisphere representation of 20 deg rotation (dot < 0 with q_a).
  Quat q_b = glm::angleAxis(glm::radians(20.0f), Vec3(0.0f, 0.0f, 1.0f));
  if (glm::dot(q_a, q_b) > 0.0f) {
    q_b = -q_b;
  }

  rig.addClip("a", "00000000-0000-0000-0000-000000000001",
              makeTranslationClip("a", 1.0f, Vec3(0.0f, 0.0f, 0.0f), q_a,
                                  Vec3(1.0f, 1.0f, 1.0f)));
  rig.addClip("b", "00000000-0000-0000-0000-000000000002",
              makeTranslationClip("b", 1.0f, Vec3(10.0f, 4.0f, 2.0f), q_b,
                                  Vec3(3.0f, 3.0f, 3.0f)));

  expect_true("state A", rig.tree->setStateClip("A", "a"));
  expect_true("state B", rig.tree->setStateClip("B", "b"));
  expect_true("active", rig.tree->setActive(true));
  expect_true("start A", rig.tree->start("A"));
  expect_true("travel B fade 1.0", rig.tree->travel("B", 1.0f));
  expect_true("crossfading", rig.tree->isStateCrossfading());
  expect_true("from A", rig.tree->getCrossfadeFromState() == "A");
  expect_true("to B", rig.tree->getCrossfadeToState() == "B");

  rig.tree->advance(0.5f);
  expect_true("still crossfading", rig.tree->isStateCrossfading());
  expect_near("progress 0.5", rig.tree->getCrossfadeProgress(), 0.5f);

  const BoneTransform mid = rig.skeleton->getBonePoseLocal(0);
  expect_near("mid tx", mid.translation.x, 5.0f);
  expect_near("mid ty", mid.translation.y, 2.0f);
  expect_near("mid tz", mid.translation.z, 1.0f);
  expect_near("mid sx", mid.scale.x, 2.0f);
  const Quat expected_mid =
      glm::angleAxis(glm::radians(10.0f), Vec3(0.0f, 0.0f, 1.0f));
  const float rot_dot = std::fabs(glm::dot(mid.rotation, expected_mid));
  expect_near("shortest-arc slerp dot", rot_dot, 1.0f, 1.0e-3f);

  rig.tree->advance(0.5f);
  expect_true("crossfade done", !rig.tree->isStateCrossfading());
  const BoneTransform end_pose = rig.skeleton->getBonePoseLocal(0);
  expect_near("end tx", end_pose.translation.x, 10.0f);
  expect_near("end sx", end_pose.scale.x, 3.0f);
}

void test_crossfade_across_blendspace1d_blendspace2d_and_blend2_states() {
  Rig rig;
  rig.addClip("c0", "00000000-0000-0000-0000-000000000010",
              makeTranslationClip("c0", 1.0f, Vec3(0.0f, 0.0f, 0.0f)));
  rig.addClip("c10", "00000000-0000-0000-0000-000000000011",
              makeTranslationClip("c10", 1.0f, Vec3(10.0f, 0.0f, 0.0f)));
  rig.addClip("c20", "00000000-0000-0000-0000-000000000012",
              makeTranslationClip("c20", 1.0f, Vec3(20.0f, 0.0f, 0.0f)));
  rig.addClip("add_y", "00000000-0000-0000-0000-000000000013",
              makeTranslationClip("add_y", 1.0f, Vec3(0.0f, 5.0f, 0.0f)));

  expect_true("bs1d p0", rig.tree->addBlendSpacePoint("BS1D", "c0", 0.0f));
  expect_true("bs1d p1", rig.tree->addBlendSpacePoint("BS1D", "c10", 1.0f));
  rig.tree->setBlendSpaceScalar("BS1D", 0.5f);  // x = 5

  expect_true("bs2d p0", rig.tree->addBlendSpace2DPoint("BS2D", "c10", 0.0f, 0.0f));
  expect_true("bs2d p1", rig.tree->addBlendSpace2DPoint("BS2D", "c20", 1.0f, 0.0f));
  rig.tree->setBlendSpace2DParam("BS2D", 0.5f, 0.0f);  // x = 15

  expect_true("blend2", rig.tree->setBlend2Clips("B2", "c0", "c20"));
  rig.tree->setBlend2Amount("B2", 0.25f);  // x = 5

  expect_true("add2 clip", rig.tree->setAdd2ClipName("add_y"));
  rig.tree->setAdd2Weight(1.0f);

  expect_true("S1", rig.tree->setStateBlendSpace("S1", "BS1D"));
  expect_true("S2", rig.tree->setStateBlendSpace2D("S2", "BS2D"));
  expect_true("S3", rig.tree->setStateBlend2("S3", "B2"));
  expect_true("active", rig.tree->setActive(true));
  expect_true("start S1", rig.tree->start("S1"));
  expect_true("travel S2", rig.tree->travel("S2", 1.0f));
  rig.tree->advance(0.5f);
  // Midpoint of BS1D (x=5) and BS2D (x=15) = 10; Add2 adds y=5.
  expect_near("BS1D->BS2D x", rig.skeleton->getBonePoseLocal(0).translation.x,
              10.0f);
  expect_near("Add2 stacked y", rig.skeleton->getBonePoseLocal(0).translation.y,
              5.0f);

  rig.tree->advance(0.5f);
  expect_true("travel S3", rig.tree->travel("S3", 1.0f));
  rig.tree->advance(0.5f);
  // Midpoint of BS2D (x=15) and B2 (x=5) = 10; Add2 still y=5.
  expect_near("BS2D->B2 x", rig.skeleton->getBonePoseLocal(0).translation.x,
              10.0f);
  expect_near("Add2 still y", rig.skeleton->getBonePoseLocal(0).translation.y,
              5.0f);
}

void test_crossfade_zero_duration_hard_cut_and_single_step_overshoot() {
  Rig rig;
  rig.addClip("a", "00000000-0000-0000-0000-000000000020",
              makeTranslationClip("a", 1.0f, Vec3(0.0f, 0.0f, 0.0f)));
  rig.addClip("b", "00000000-0000-0000-0000-000000000021",
              makeTranslationClip("b", 1.0f, Vec3(8.0f, 0.0f, 0.0f)));
  expect_true("A", rig.tree->setStateClip("A", "a"));
  expect_true("B", rig.tree->setStateClip("B", "b"));
  expect_true("active", rig.tree->setActive(true));
  expect_true("start A", rig.tree->start("A"));

  // Hard cut
  expect_true("travel hard", rig.tree->travel("B", 0.0f));
  expect_true("not crossfading", !rig.tree->isStateCrossfading());
  expect_near("hard cut x", rig.skeleton->getBonePoseLocal(0).translation.x, 8.0f);

  // Overshoot finishes cleanly in one step
  expect_true("travel A fade 0.2", rig.tree->travel("A", 0.2f));
  expect_true("cf active", rig.tree->isStateCrossfading());
  rig.tree->advance(1.5f);
  expect_true("cf cleared", !rig.tree->isStateCrossfading());
  expect_near("overshoot x", rig.skeleton->getBonePoseLocal(0).translation.x,
              0.0f);
}

void test_interrupt_and_blend_captures_pose_without_pop() {
  Rig rig;
  rig.addClip("a", "00000000-0000-0000-0000-000000000030",
              makeTranslationClip("a", 2.0f, Vec3(0.0f, 0.0f, 0.0f)));
  rig.addClip("b", "00000000-0000-0000-0000-000000000031",
              makeTranslationClip("b", 2.0f, Vec3(10.0f, 0.0f, 0.0f)));
  rig.addClip("c", "00000000-0000-0000-0000-000000000032",
              makeTranslationClip("c", 2.0f, Vec3(25.0f, 0.0f, 0.0f)));
  rig.addClip("d", "00000000-0000-0000-0000-000000000033",
              makeTranslationClip("d", 2.0f, Vec3(45.0f, 0.0f, 0.0f)));

  expect_true("A", rig.tree->setStateClip("A", "a"));
  expect_true("B", rig.tree->setStateClip("B", "b"));
  expect_true("C", rig.tree->setStateClip("C", "c"));
  expect_true("D", rig.tree->setStateClip("D", "d"));
  expect_true("active", rig.tree->setActive(true));
  expect_true("start A", rig.tree->start("A"));

  // A -> B interrupted at midpoint (x = 5).
  expect_true("A->B", rig.tree->travel("B", 1.0f));
  rig.tree->advance(0.5f);
  const float before_interrupt_x =
      rig.skeleton->getBonePoseLocal(0).translation.x;
  expect_near("before interrupt x=5", before_interrupt_x, 5.0f);

  expect_true("B->C interrupt", rig.tree->travel("C", 1.0f));
  expect_true("captured pose", rig.tree->isCrossfadeFromCapturedPose());
  expect_near("no pop at t=0", rig.skeleton->getBonePoseLocal(0).translation.x,
              5.0f);

  // Midpoint between captured 5 and C(25) = 15.
  rig.tree->advance(0.5f);
  expect_near("B->C mid x=15", rig.skeleton->getBonePoseLocal(0).translation.x,
              15.0f);

  // Triple interrupt C->D at x=15.
  expect_true("C->D interrupt", rig.tree->travel("D", 1.0f));
  expect_true("captured pose again", rig.tree->isCrossfadeFromCapturedPose());
  expect_near("no pop C->D", rig.skeleton->getBonePoseLocal(0).translation.x,
              15.0f);

  rig.tree->advance(1.0f);
  expect_true("settled D", !rig.tree->isStateCrossfading());
  expect_near("final x=45", rig.skeleton->getBonePoseLocal(0).translation.x,
              45.0f);
}

void test_multi_condition_and_list_mixed_sources_and_priority() {
  Rig rig;
  rig.addClip("a", "00000000-0000-0000-0000-000000000040",
              makeTranslationClip("a", 1.0f, Vec3(0.0f)));
  rig.addClip("b", "00000000-0000-0000-0000-000000000041",
              makeTranslationClip("b", 1.0f, Vec3(1.0f)));
  rig.addClip("c", "00000000-0000-0000-0000-000000000042",
              makeTranslationClip("c", 1.0f, Vec3(2.0f)));
  expect_true("A", rig.tree->setStateClip("A", "a"));
  expect_true("B", rig.tree->setStateClip("B", "b"));
  expect_true("C", rig.tree->setStateClip("C", "c"));

  // Lower priority edge: 2 conditions
  StateMachineTransition edge_b;
  edge_b.from_state = "A";
  edge_b.to_state = "B";
  edge_b.priority = 1;
  {
    StateMachineTransitionCondition c1;
    c1.source = TransitionConditionSource::TreeParam;
    c1.param_name = "grounded";
    c1.is_bool_predicate = true;
    c1.bool_operand = true;
    StateMachineTransitionCondition c2;
    c2.source = TransitionConditionSource::BlendSpace1DScalar;
    c2.param_name = "Loco";
    c2.op = TransitionCompareOp::Gt;
    c2.float_operand = 0.5f;
    edge_b.conditions.push_back(c1);
    edge_b.conditions.push_back(c2);
  }
  expect_true("add edge B", rig.tree->addTransition(edge_b));

  // Higher priority edge: 3 conditions including Add2Weight
  StateMachineTransition edge_c;
  edge_c.from_state = "A";
  edge_c.to_state = "C";
  edge_c.priority = 10;
  {
    StateMachineTransitionCondition c1;
    c1.source = TransitionConditionSource::TreeParam;
    c1.param_name = "grounded";
    c1.is_bool_predicate = true;
    c1.bool_operand = true;
    StateMachineTransitionCondition c2;
    c2.source = TransitionConditionSource::TreeParam;
    c2.param_name = "combo";
    c2.is_int_predicate = true;
    c2.op = TransitionCompareOp::Ge;
    c2.int_operand = 2;
    StateMachineTransitionCondition c3;
    c3.source = TransitionConditionSource::Add2Weight;
    c3.op = TransitionCompareOp::Gt;
    c3.float_operand = 0.25f;
    edge_c.conditions.push_back(c1);
    edge_c.conditions.push_back(c2);
    edge_c.conditions.push_back(c3);
  }
  expect_true("add edge C", rig.tree->addTransition(edge_c));

  rig.tree->setActive(true);
  rig.tree->start("A");
  rig.tree->setTreeParamBool("grounded", true);
  rig.tree->setBlendSpaceScalar("Loco", 0.2f);
  rig.tree->advance(0.1f);
  expect_true("partial truth stays A", rig.tree->getCurrentStateName() == "A");

  rig.tree->setBlendSpaceScalar("Loco", 0.8f);
  rig.tree->setTreeParamInt("combo", 2);
  rig.tree->setAdd2Weight(0.5f);
  rig.tree->advance(0.1f);
  expect_true("higher priority C wins", rig.tree->getCurrentStateName() == "C");
}

void test_int_param_comparisons_and_trigger_auto_consume() {
  Rig rig;
  rig.addClip("a", "00000000-0000-0000-0000-000000000050",
              makeTranslationClip("a", 1.0f, Vec3(0.0f)));
  rig.addClip("b", "00000000-0000-0000-0000-000000000051",
              makeTranslationClip("b", 1.0f, Vec3(1.0f)));
  rig.addClip("c", "00000000-0000-0000-0000-000000000052",
              makeTranslationClip("c", 1.0f, Vec3(2.0f)));
  expect_true("A", rig.tree->setStateClip("A", "a"));
  expect_true("B", rig.tree->setStateClip("B", "b"));
  expect_true("C", rig.tree->setStateClip("C", "c"));

  // Low-priority edge uses trigger_other (should NOT be consumed if high-priority wins)
  StateMachineTransition e_low;
  e_low.from_state = "A";
  e_low.to_state = "B";
  e_low.priority = 1;
  {
    StateMachineTransitionCondition ct;
    ct.source = TransitionConditionSource::TreeParam;
    ct.param_name = "trig_low";
    ct.is_bool_predicate = true;
    ct.bool_operand = true;
    e_low.conditions.push_back(ct);
  }
  expect_true("add e_low", rig.tree->addTransition(e_low));

  // High-priority edge uses int == 3 AND trig_win
  StateMachineTransition e_high;
  e_high.from_state = "A";
  e_high.to_state = "C";
  e_high.priority = 5;
  {
    StateMachineTransitionCondition ci;
    ci.source = TransitionConditionSource::TreeParam;
    ci.param_name = "phase";
    ci.is_int_predicate = true;
    ci.op = TransitionCompareOp::Eq;
    ci.int_operand = 3;
    StateMachineTransitionCondition ct;
    ct.source = TransitionConditionSource::TreeParam;
    ct.param_name = "trig_win";
    ct.is_bool_predicate = true;
    ct.bool_operand = true;
    e_high.conditions.push_back(ci);
    e_high.conditions.push_back(ct);
  }
  expect_true("add e_high", rig.tree->addTransition(e_high));

  rig.tree->setActive(true);
  rig.tree->start("A");
  rig.tree->setTreeParamInt("phase", 3);
  rig.tree->fireTreeParamTrigger("trig_low");
  rig.tree->fireTreeParamTrigger("trig_win");
  rig.tree->advance(0.05f);

  expect_true("C won", rig.tree->getCurrentStateName() == "C");
  expect_true("winning trigger consumed",
              !rig.tree->getTreeParamTrigger("trig_win"));
  expect_true("non-winning trigger preserved",
              rig.tree->getTreeParamTrigger("trig_low"));
  expect_true("int param readable", rig.tree->getTreeParamInt("phase") == 3);
}

void test_at_end_non_looping_empty_and_with_conditions() {
  Rig rig;
  rig.addClip("a", "00000000-0000-0000-0000-000000000060",
              makeTranslationClip("a", 1.0f, Vec3(0.0f)));
  rig.addClip("b", "00000000-0000-0000-0000-000000000061",
              makeTranslationClip("b", 1.0f, Vec3(1.0f)));
  rig.addClip("c", "00000000-0000-0000-0000-000000000062",
              makeTranslationClip("c", 1.0f, Vec3(2.0f)));
  expect_true("A", rig.tree->setStateClip("A", "a"));
  expect_true("B", rig.tree->setStateClip("B", "b"));
  expect_true("C", rig.tree->setStateClip("C", "c"));

  // A -> B at_end with empty conditions
  StateMachineTransition e_ab;
  e_ab.from_state = "A";
  e_ab.to_state = "B";
  e_ab.at_end = true;
  expect_true("add e_ab", rig.tree->addTransition(e_ab));

  // B -> C at_end with companion bool condition
  StateMachineTransition e_bc;
  e_bc.from_state = "B";
  e_bc.to_state = "C";
  e_bc.at_end = true;
  {
    StateMachineTransitionCondition c;
    c.source = TransitionConditionSource::TreeParam;
    c.param_name = "allow_c";
    c.is_bool_predicate = true;
    c.bool_operand = true;
    e_bc.conditions.push_back(c);
  }
  expect_true("add e_bc", rig.tree->addTransition(e_bc));

  rig.tree->setActive(true);
  rig.tree->start("A");
  rig.tree->advance(0.6f);
  expect_true("still A before end", rig.tree->getCurrentStateName() == "A");

  rig.tree->advance(0.5f);  // crosses 1.0s
  expect_true("auto-exit to B", rig.tree->getCurrentStateName() == "B");
  expect_near("B clock reset to 0", rig.tree->getSampleTime(), 0.0f);

  rig.tree->advance(1.2f);  // reaches end of B, but allow_c is false
  expect_true("waits at end of B", rig.tree->getCurrentStateName() == "B");

  rig.tree->setTreeParamBool("allow_c", true);
  rig.tree->advance(0.05f);
  expect_true("exits B to C when companion true",
              rig.tree->getCurrentStateName() == "C");
}

void test_at_end_looping_and_blendspace_dominant_clip() {
  Rig rig;
  rig.player->setLoop(true);
  rig.addClip("a", "00000000-0000-0000-0000-000000000070",
              makeTranslationClip("a", 1.0f, Vec3(0.0f)));
  rig.addClip("b", "00000000-0000-0000-0000-000000000071",
              makeTranslationClip("b", 2.0f, Vec3(1.0f)));
  rig.addClip("c", "00000000-0000-0000-0000-000000000072",
              makeTranslationClip("c", 1.0f, Vec3(2.0f)));

  expect_true("bs p0", rig.tree->addBlendSpacePoint("Loco", "a", 0.0f));
  expect_true("bs p1", rig.tree->addBlendSpacePoint("Loco", "b", 1.0f));
  rig.tree->setBlendSpaceScalar("Loco", 1.0f);  // dominant clip b (2.0s)

  expect_true("S_Loco", rig.tree->setStateBlendSpace("S_Loco", "Loco"));
  expect_true("S_C", rig.tree->setStateClip("S_C", "c"));

  StateMachineTransition e;
  e.from_state = "S_Loco";
  e.to_state = "S_C";
  e.at_end = true;
  expect_true("add e", rig.tree->addTransition(e));

  rig.tree->setActive(true);
  rig.tree->start("S_Loco");
  rig.tree->advance(1.1f);
  expect_true("does not fire before 2.0s dominant clip",
              rig.tree->getCurrentStateName() == "S_Loco");
  rig.tree->advance(1.0f);  // wraps past 2.0s
  expect_true("fires at loop wrap boundary",
              rig.tree->getCurrentStateName() == "S_C");
}

void test_at_end_with_crossfade() {
  Rig rig;
  rig.addClip("a", "00000000-0000-0000-0000-000000000080",
              makeTranslationClip("a", 1.0f, Vec3(0.0f)));
  rig.addClip("b", "00000000-0000-0000-0000-000000000081",
              makeTranslationClip("b", 1.0f, Vec3(10.0f, 0.0f, 0.0f)));
  expect_true("A", rig.tree->setStateClip("A", "a"));
  expect_true("B", rig.tree->setStateClip("B", "b"));

  StateMachineTransition e;
  e.from_state = "A";
  e.to_state = "B";
  e.at_end = true;
  e.fade_duration = 0.5f;
  expect_true("add e", rig.tree->addTransition(e));

  rig.tree->setActive(true);
  rig.tree->start("A");
  rig.tree->advance(1.0f);
  expect_true("state B entered", rig.tree->getCurrentStateName() == "B");
  expect_true("crossfade started", rig.tree->isStateCrossfading());
  rig.tree->advance(0.25f);
  expect_near("at_end crossfade mid x=5",
              rig.skeleton->getBonePoseLocal(0).translation.x, 5.0f);
  rig.tree->advance(0.25f);
  expect_true("crossfade done", !rig.tree->isStateCrossfading());
  expect_near("at_end crossfade end x=10",
              rig.skeleton->getBonePoseLocal(0).translation.x, 10.0f);
}

void test_legacy_yaml_and_cpp_backward_compatibility_and_v2_round_trip() {
  // Legacy v1 YAML without new keys
  const eastl::string legacy_v1 =
      "version: 1\n"
      "blend_spaces_1d: []\n"
      "blend_spaces_2d: []\n"
      "states:\n"
      "  - name: Idle\n"
      "    kind: clip\n"
      "    clip_name: idle\n"
      "  - name: Walk\n"
      "    kind: clip\n"
      "    clip_name: walk\n"
      "tree_params:\n"
      "  - name: moving\n"
      "    kind: bool\n"
      "    bool_default: false\n"
      "transitions:\n"
      "  - from_state: Idle\n"
      "    to_state: Walk\n"
      "    source: treeParam\n"
      "    param_name: moving\n"
      "    is_bool_predicate: true\n"
      "    op: eq\n"
      "    float_operand: 0\n"
      "    bool_operand: true\n"
      "    priority: 1\n"
      "canvas_layout: []\n";

  AnimationTreeTopologyData parsed_legacy;
  expect_true("parse legacy v1",
              AssetYaml::parseAnimationTreeTopologyData(legacy_v1, parsed_legacy));
  expect_true("legacy edge count", parsed_legacy.transitions.size() == 1);
  expect_true("legacy normalized conditions",
              parsed_legacy.transitions[0].conditions.size() == 1);
  expect_true("legacy default fade 0",
              parsed_legacy.transitions[0].fade_duration == 0.0f);
  expect_true("legacy default at_end false",
              !parsed_legacy.transitions[0].at_end);

  // Full Slice 1 v2 round-trip through AssetYaml + AnimationTree
  Rig rig;
  rig.addClip("idle", "00000000-0000-0000-0000-000000000090",
              makeTranslationClip("idle", 1.0f, Vec3(0.0f)));
  rig.addClip("walk", "00000000-0000-0000-0000-000000000091",
              makeTranslationClip("walk", 1.0f, Vec3(1.0f)));

  AnimationTreeTopologyData full;
  full.start_state = "Idle";
  AnimationTreeTopologyData::BlendSpace1DDef bs1d;
  bs1d.node_name = "SpeedBS";
  bs1d.scalar = 0.5f;
  bs1d.min_scalar = -2.0f;
  bs1d.max_scalar = 6.0f;
  bs1d.points.push_back({"idle", 0.0f});
  bs1d.points.push_back({"walk", 1.0f});
  full.blend_spaces_1d.push_back(bs1d);

  AnimationTreeTopologyData::BlendSpace2DDef bs2d;
  bs2d.node_name = "DirBS";
  bs2d.min_x = -3.0f;
  bs2d.max_x = 3.0f;
  bs2d.min_y = -4.0f;
  bs2d.max_y = 4.0f;
  bs2d.points.push_back({"idle", 0.0f, 0.0f});
  full.blend_spaces_2d.push_back(bs2d);

  full.states.push_back({"Idle", "clip", "idle", ""});
  full.states.push_back({"Walk", "clip", "walk", ""});
  full.tree_params.push_back({"combo", "int", false, 0.0f, 2});
  full.tree_params.push_back({"attack", "trigger", false, 0.0f, 0});

  AnimationTreeTopologyData::TransitionDef edge;
  edge.from_state = "Idle";
  edge.to_state = "Walk";
  edge.fade_duration = 0.35f;
  edge.at_end = true;
  edge.priority = 7;
  AnimationTreeTopologyData::TransitionConditionDef c1;
  c1.source = "treeParam";
  c1.param_name = "combo";
  c1.is_int_predicate = true;
  c1.op = "ge";
  c1.int_operand = 2;
  AnimationTreeTopologyData::TransitionConditionDef c2;
  c2.source = "treeParam";
  c2.param_name = "attack";
  c2.is_bool_predicate = true;
  c2.bool_operand = true;
  edge.conditions.push_back(c1);
  edge.conditions.push_back(c2);
  full.transitions.push_back(edge);

  const eastl::string yaml = AssetYaml::serializeAnimationTreeTopologyData(full);
  AnimationTreeTopologyData parsed;
  expect_true("parse full v2",
              AssetYaml::parseAnimationTreeTopologyData(yaml, parsed));
  expect_true("yaml start_state", parsed.start_state == "Idle");
  expect_near("yaml bs1d min", parsed.blend_spaces_1d[0].min_scalar, -2.0f);
  expect_near("yaml bs1d max", parsed.blend_spaces_1d[0].max_scalar, 6.0f);
  expect_near("yaml bs2d min_x", parsed.blend_spaces_2d[0].min_x, -3.0f);
  expect_near("yaml bs2d max_y", parsed.blend_spaces_2d[0].max_y, 4.0f);
  expect_near("yaml fade", parsed.transitions[0].fade_duration, 0.35f);
  expect_true("yaml at_end", parsed.transitions[0].at_end);
  expect_true("yaml 2 conds", parsed.transitions[0].conditions.size() == 2);
  expect_true("yaml int operand",
              parsed.transitions[0].conditions[0].is_int_predicate &&
                  parsed.transitions[0].conditions[0].int_operand == 2);

  expect_true("apply full v2",
              applyAnimationTreeTopologyData(*rig.tree, parsed));
  expect_true("startDefaultState", rig.tree->startDefaultState());
  expect_true("current Idle", rig.tree->getCurrentStateName() == "Idle");

  AnimationTreeTopologyData exported;
  captureAnimationTreeTopologyData(*rig.tree, exported);
  expect_true("exp start_state", exported.start_state == "Idle");
  expect_true("exp transition count", exported.transitions.size() == 1);
  expect_near("exp fade", exported.transitions[0].fade_duration, 0.35f);
  expect_true("exp at_end", exported.transitions[0].at_end);
  expect_true("exp 2 conds", exported.transitions[0].conditions.size() == 2);
  expect_true("exp bs1d range",
              exported.blend_spaces_1d.size() == 1 &&
                  std::fabs(exported.blend_spaces_1d[0].min_scalar - (-2.0f)) <
                      1.0e-3f &&
                  std::fabs(exported.blend_spaces_1d[0].max_scalar - 6.0f) <
                      1.0e-3f);
}

struct MethodSpy {
  std::vector<MessageId> ids;
};

void method_spy_hook(void* peer, MessageId id, const MessageArg* /*args*/,
                     int /*argc*/) {
  static_cast<MethodSpy*>(peer)->ids.push_back(id);
}

void test_non_finite_safety_and_flat_field_sync() {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();

  Rig rig;
  rig.addClip("a", "00000000-0000-0000-0000-0000000000a1",
              makeTranslationClip("a", 1.0f, Vec3(0.0f)));
  rig.addClip("b", "00000000-0000-0000-0000-0000000000a2",
              makeTranslationClip("b", 1.0f, Vec3(5.0f, 0.0f, 0.0f)));
  expect_true("A", rig.tree->setStateClip("A", "a"));
  expect_true("B", rig.tree->setStateClip("B", "b"));
  expect_true("active", rig.tree->setActive(true));
  expect_true("start A", rig.tree->start("A"));

  // NaN / +Inf fade_duration hard-cuts instead of entering stuck crossfade.
  expect_true("travel B nan", rig.tree->travel("B", nan));
  expect_true("nan not crossfading", !rig.tree->isStateCrossfading());
  expect_near("nan progress 0", rig.tree->getCrossfadeProgress(), 0.0f);
  expect_near("nan hard cut x", rig.skeleton->getBonePoseLocal(0).translation.x,
              5.0f);

  expect_true("travel A inf", rig.tree->travel("A", inf));
  expect_true("inf not crossfading", !rig.tree->isStateCrossfading());
  expect_near("inf progress 0", rig.tree->getCrossfadeProgress(), 0.0f);
  expect_near("inf hard cut x", rig.skeleton->getBonePoseLocal(0).translation.x,
              0.0f);

  // NaN / +Inf delta_seconds are ignored cleanly.
  rig.tree->advance(0.25f);
  rig.tree->advance(nan);
  rig.tree->advance(inf);
  expect_near("sample time unchanged after nan/inf delta",
              rig.tree->getSampleTime(), 0.25f);

  // addTransition sanitizes NaN/+Inf fade_duration and syncs flat fields even
  // when legacy param_name was already populated.
  StateMachineTransition edge;
  edge.from_state = "A";
  edge.to_state = "B";
  edge.param_name = "stale_param";
  edge.fade_duration = nan;
  StateMachineTransitionCondition cond;
  cond.source = TransitionConditionSource::TreeParam;
  cond.param_name = "fresh_param";
  cond.is_bool_predicate = true;
  cond.bool_operand = true;
  edge.conditions.push_back(cond);
  expect_true("add transition with nan fade", rig.tree->addTransition(edge));
  eastl::vector<StateMachineTransition> visited;
  rig.tree->visitTransitions(
      [](const StateMachineTransition& e, void* userdata) {
        static_cast<eastl::vector<StateMachineTransition>*>(userdata)
            ->push_back(e);
      },
      &visited);
  expect_true("visited 1 edge", visited.size() == 1);
  expect_near("edge nan fade sanitized", visited[0].fade_duration, 0.0f);
  expect_true("flat param synced from conditions[0]",
              visited[0].param_name == "fresh_param" &&
                  visited[0].is_bool_predicate);

  // blendPoseBuffersOntoSkeleton clamps NaN/+Inf/-Inf weights and normalizes rot.
  eastl::vector<BoneTransform> pose_a(1);
  eastl::vector<BoneTransform> pose_b(1);
  pose_a[0].translation = Vec3(1.0f, 2.0f, 3.0f);
  pose_a[0].rotation = Quat(1.0f, 0.0f, 0.0f, 0.0f);
  pose_b[0].translation = Vec3(9.0f, 8.0f, 7.0f);
  pose_b[0].rotation = Quat(0.70710678f, 0.0f, 0.0f, 0.70710678f);

  blendPoseBuffersOntoSkeleton(*rig.skeleton, pose_a, pose_b, nan);
  BoneTransform out = rig.skeleton->getBonePoseLocal(0);
  expect_true("nan weight finite translation",
              std::isfinite(out.translation.x) &&
                  std::isfinite(out.translation.y) &&
                  std::isfinite(out.translation.z));
  expect_near("nan weight clamps to 0", out.translation.x, 1.0f);
  expect_near("nan weight unit quat", glm::length(out.rotation), 1.0f, 1.0e-4f);

  blendPoseBuffersOntoSkeleton(*rig.skeleton, pose_a, pose_b, inf);
  out = rig.skeleton->getBonePoseLocal(0);
  expect_near("inf weight clamps to 0", out.translation.x, 1.0f);
  expect_near("inf weight unit quat", glm::length(out.rotation), 1.0f, 1.0e-4f);

  blendPoseBuffersOntoSkeleton(*rig.skeleton, pose_a, pose_b, 1.5f);
  out = rig.skeleton->getBonePoseLocal(0);
  expect_near("over-range weight clamps to 1", out.translation.x, 9.0f);
  expect_near("over-range weight unit quat", glm::length(out.rotation), 1.0f,
              1.0e-4f);
}

void test_at_end_transition_dispatches_exiting_method_keys() {
  Rig rig;
  MessageDispatch::clear();
  const MessageId exit_key_id = MessageDispatch::registerName("ExitStep");
  MethodSpy spy;
  MessageDispatch::setHook(method_spy_hook);
  Object* obj = ObjectDB::get(rig.id);
  const BehaviourId bid = obj->addBehaviour("Spy");
  obj->setBehaviourScriptPeer(bid, &spy);

  AnimationClipData clip_a = makeTranslationClip("a", 1.0f, Vec3(0.0f));
  AnimationMethodKey key_end;
  key_end.name = "ExitStep";
  key_end.time = 0.95f;
  clip_a.method_keys.push_back(key_end);

  rig.addClip("a", "00000000-0000-0000-0000-0000000000b1", clip_a);
  rig.addClip("b", "00000000-0000-0000-0000-0000000000b2",
              makeTranslationClip("b", 1.0f, Vec3(1.0f)));
  expect_true("A", rig.tree->setStateClip("A", "a"));
  expect_true("B", rig.tree->setStateClip("B", "b"));

  StateMachineTransition e;
  e.from_state = "A";
  e.to_state = "B";
  e.at_end = true;
  expect_true("add at_end edge", rig.tree->addTransition(e));

  // Non-looping exit dispatches key in (prev_clock, exiting_end_time].
  rig.player->setLoop(false);
  rig.tree->setActive(true);
  rig.tree->start("A");
  rig.tree->advance(0.5f);
  expect_true("no key yet", spy.ids.empty());
  rig.tree->advance(0.6f);  // crosses 0.95f and 1.0f -> transitions to B
  expect_true("entered B non-looping", rig.tree->getCurrentStateName() == "B");
  expect_true("exit key dispatched non-looping",
              spy.ids.size() == 1 && spy.ids[0] == exit_key_id);

  // Looping wrap exit dispatches key in (prev_clock, base_length].
  spy.ids.clear();
  rig.player->setLoop(true);
  rig.tree->start("A");
  rig.tree->advance(0.5f);
  expect_true("no key yet looping", spy.ids.empty());
  rig.tree->advance(0.6f);  // wraps past 1.0f -> transitions to B
  expect_true("entered B looping", rig.tree->getCurrentStateName() == "B");
  expect_true("exit key dispatched looping",
              spy.ids.size() == 1 && spy.ids[0] == exit_key_id);

  MessageDispatch::clear();
}

}  // namespace

int main() {
  test_crossfade_clip_to_clip_translation_scale_and_shortest_arc_slerp();
  test_crossfade_across_blendspace1d_blendspace2d_and_blend2_states();
  test_crossfade_zero_duration_hard_cut_and_single_step_overshoot();
  test_interrupt_and_blend_captures_pose_without_pop();
  test_multi_condition_and_list_mixed_sources_and_priority();
  test_int_param_comparisons_and_trigger_auto_consume();
  test_at_end_non_looping_empty_and_with_conditions();
  test_at_end_looping_and_blendspace_dominant_clip();
  test_at_end_with_crossfade();
  test_legacy_yaml_and_cpp_backward_compatibility_and_v2_round_trip();
  test_non_finite_safety_and_flat_field_sync();
  test_at_end_transition_dispatches_exiting_method_keys();
  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("animation_tree_state_machine_v2_test OK\n");
  return 0;
}
