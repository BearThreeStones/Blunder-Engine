#include "runtime/function/editor/animation_tree_live_snapshot.h"
#include "runtime/function/editor/animation_tree_canvas_document.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/resource/asset/asset_yaml.h"

#include <cmath>
#include <cstdio>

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

AnimationClipData makeClip(const char* name, float duration, float tx) {
  AnimationClipData clip;
  clip.name = name;
  clip.duration = duration;
  AnimationTrack track;
  track.bone = "Root";
  track.channel = AnimationChannel::Translation;
  track.interpolation = AnimationInterpolation::Linear;
  AnimationKeyframe k0;
  k0.time = 0.0f;
  k0.value = {tx, 0.0f, 0.0f};
  AnimationKeyframe k1;
  k1.time = duration;
  k1.value = {tx, 0.0f, 0.0f};
  track.keys.push_back(k0);
  track.keys.push_back(k1);
  clip.tracks.push_back(track);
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
  }

  ~Rig() {
    ObjectDB::destroy(id);
    ObjectDB::clear();
  }

  void addClip(const char* name, const char* guid, float duration, float tx) {
    player->setClipGuid(name, guid);
    player->injectClipData(guid, makeClip(name, duration, tx));
  }
};

void test_offline_null_tree_snapshot_and_scrub_fallback() {
  const AnimationTreeLiveSnapshot snap =
      collectAnimationTreeLiveSnapshot(nullptr);
  expect_true("offline invalid", !snap.valid);
  expect_true("scrub bool", !scrubAnimationTreeParamBool(nullptr, "b", true));
  expect_true("scrub float", !scrubAnimationTreeParamFloat(nullptr, "f", 1.0f));
  expect_true("scrub int", !scrubAnimationTreeParamInt(nullptr, "i", 2));
  expect_true("trigger", !triggerAnimationTreeParam(nullptr, "t"));
  expect_true("scrub bs1d", !scrubAnimationTreeBlendSpace1D(nullptr, "L", 0.5f));
  expect_true("scrub bs2d",
              !scrubAnimationTreeBlendSpace2D(nullptr, "S", 0.1f, 0.2f));
  expect_true("scrub b2", !scrubAnimationTreeBlend2Amount(nullptr, "B", 0.5f));
  expect_true("scrub add2", !scrubAnimationTreeAdd2Weight(nullptr, 0.5f));
  expect_true("oneshot", !triggerAnimationTreeOneShot(nullptr, "o"));
  expect_true("travel", !scrubAnimationTreeTravel(nullptr, "Idle", 0.2f));
}

void test_live_snapshot_state_crossfade_and_interrupt_telemetry() {
  Rig rig;
  rig.addClip("a", "00000000-0000-0000-0000-000000000101", 2.0f, 0.0f);
  rig.addClip("b", "00000000-0000-0000-0000-000000000102", 2.0f, 10.0f);
  rig.addClip("c", "00000000-0000-0000-0000-000000000103", 2.0f, 20.0f);
  rig.tree->setStateClip("A", "a");
  rig.tree->setStateClip("B", "b");
  rig.tree->setStateClip("C", "c");
  rig.tree->setActive(true);
  rig.tree->start("A");
  rig.tree->advance(1.0f);

  AnimationTreeLiveSnapshot snap =
      collectAnimationTreeLiveSnapshot(rig.tree, rig.id, "Hero");
  expect_true("valid", snap.valid);
  expect_true("entity id", snap.entity_id == rig.id);
  expect_true("entity name", snap.entity_name == "Hero");
  expect_true("state A", snap.active_state == "A");
  expect_near("state time", snap.state_time, 1.0f);
  expect_near("state dur", snap.state_duration, 2.0f);
  expect_near("state progress", snap.state_normalized_progress, 0.5f);
  expect_true("not crossfading", !snap.crossfade.in_crossfade);

  rig.tree->travel("B", 1.0f);
  rig.tree->advance(0.4f);
  snap = collectAnimationTreeLiveSnapshot(rig.tree, rig.id, "Hero");
  expect_true("in crossfade", snap.crossfade.in_crossfade);
  expect_true("from A", snap.crossfade.from_state == "A");
  expect_true("to B", snap.crossfade.to_state == "B");
  expect_near("fade dur", snap.crossfade.fade_duration, 1.0f);
  expect_near("fade elapsed", snap.crossfade.fade_elapsed, 0.4f);
  expect_near("fade progress", snap.crossfade.fade_progress, 0.4f);
  expect_true("not captured", !snap.crossfade.from_captured_pose);

  rig.tree->travel("C", 1.0f);
  snap = collectAnimationTreeLiveSnapshot(rig.tree, rig.id, "Hero");
  expect_true("captured after interrupt", snap.crossfade.from_captured_pose);
}

void test_live_snapshot_blendspace1d_2d_weights_blend2_oneshot_add2_and_params() {
  Rig rig;
  rig.addClip("c0", "00000000-0000-0000-0000-000000000201", 1.0f, 0.0f);
  rig.addClip("c1", "00000000-0000-0000-0000-000000000202", 1.0f, 10.0f);
  rig.addClip("c2", "00000000-0000-0000-0000-000000000203", 1.0f, 20.0f);
  rig.addClip("shot", "00000000-0000-0000-0000-000000000204", 1.0f, 5.0f);

  rig.tree->addBlendSpacePoint("Z_BS1D", "c0", 0.0f);
  rig.tree->addBlendSpacePoint("Z_BS1D", "c1", 1.0f);
  rig.tree->setBlendSpaceScalar("Z_BS1D", 0.25f);

  rig.tree->addBlendSpace2DPoint("BS2D", "c0", 0.0f, 0.0f);
  rig.tree->addBlendSpace2DPoint("BS2D", "c1", 1.0f, 0.0f);
  rig.tree->addBlendSpace2DPoint("BS2D", "c2", 0.0f, 1.0f);
  rig.tree->setBlendSpace2DParam("BS2D", 0.25f, 0.25f);

  rig.tree->setBlend2Clips("B2", "c0", "c1");
  rig.tree->setBlend2Amount("B2", 0.6f);
  rig.tree->setAdd2ClipName("c2");
  rig.tree->setAdd2Weight(0.3f);
  rig.tree->setAdd2BoneFilterEnabled(true);
  rig.tree->setActive(true);
  rig.tree->requestOneShot("shot");
  rig.tree->advance(0.5f);

  rig.tree->setTreeParamInt("z_int", 9);
  rig.tree->setTreeParamBool("a_bool", true);
  rig.tree->setTreeParamFloat("m_float", 2.5f);
  rig.tree->fireTreeParamTrigger("t_trig");

  const AnimationTreeLiveSnapshot snap =
      collectAnimationTreeLiveSnapshot(rig.tree);
  expect_true("1 bs1d", snap.blend_spaces_1d.size() == 1);
  expect_true("bs1d 2 weights",
              snap.blend_spaces_1d[0].active_weights.size() == 2);
  expect_near("bs1d w0", snap.blend_spaces_1d[0].active_weights[0].weight,
              0.75f);
  expect_near("bs1d w1", snap.blend_spaces_1d[0].active_weights[1].weight,
              0.25f);

  expect_true("1 bs2d", snap.blend_spaces_2d.size() == 1);
  float wsum = 0.0f;
  for (const AnimationTreeLiveSampleWeight& w :
       snap.blend_spaces_2d[0].active_weights) {
    wsum += w.weight;
  }
  expect_near("bs2d weight sum", wsum, 1.0f);

  expect_true("1 blend2", snap.blend2_nodes.size() == 1);
  expect_near("blend2 amt", snap.blend2_nodes[0].amount, 0.6f);
  expect_true("oneshot active", snap.oneshot.active);
  expect_near("oneshot progress", snap.oneshot.normalized_progress, 0.5f);
  expect_near("add2 weight", snap.add2.weight, 0.3f);
  expect_true("add2 filter", snap.add2.bone_filter_enabled);

  expect_true("4 sorted params", snap.params.size() == 4);
  expect_true("param order 0", snap.params[0].name == "a_bool");
  expect_true("param order 1", snap.params[1].name == "m_float");
  expect_true("param order 2", snap.params[2].name == "t_trig");
  expect_true("param order 3", snap.params[3].name == "z_int");
}

void test_live_parameter_scrub_drives_skeleton_pose_and_document_apply() {
  Rig rig;
  rig.addClip("c0", "00000000-0000-0000-0000-000000000301", 1.0f, 0.0f);
  rig.addClip("c10", "00000000-0000-0000-0000-000000000302", 1.0f, 10.0f);

  AnimationTreeCanvasDocument doc;
  AnimationTreeTopologyData empty;
  expect_true("doc open",
              doc.openFromYaml("cccccccc-0000-0000-0000-000000000303",
                               "assets/a.animationtree.yaml",
                               "resources/a.animtree.yaml",
                               AssetYaml::serializeAnimationTreeTopologyData(
                                   empty)));
  expect_true("bs1d", doc.addBlendSpace1D("Loco"));
  expect_true("p0", doc.addBlendSpace1DPoint("Loco", "c0", 0.0f));
  expect_true("p1", doc.addBlendSpace1DPoint("Loco", "c10", 1.0f));
  expect_true("base", doc.setBaseBlendSpace1D("Loco"));
  expect_true("state", doc.addState("Main", "blendSpace1D", "Loco"));
  expect_true("start", doc.setStartState("Main"));

  rig.tree->setActive(true);
  expect_true("apply doc", applyDocumentTopologyToLiveTree(doc, rig.tree));
  expect_true("preserved active", rig.tree->isActive());
  expect_true("entered start_state", rig.tree->getCurrentStateName() == "Main");

  expect_true("scrub bs1d", scrubAnimationTreeBlendSpace1D(rig.tree, "Loco", 0.7f));
  expect_near("skeleton updated", rig.skeleton->getBonePoseLocal(0).translation.x,
              7.0f);

  expect_true("scrub bool", scrubAnimationTreeParamBool(rig.tree, "flag", true));
  expect_true("scrub float", scrubAnimationTreeParamFloat(rig.tree, "spd", 3.0f));
  expect_true("scrub int", scrubAnimationTreeParamInt(rig.tree, "idx", 4));
  expect_true("trigger", triggerAnimationTreeParam(rig.tree, "go"));
  expect_true("bool read", rig.tree->getTreeParamBool("flag"));
  expect_near("float read", rig.tree->getTreeParamFloat("spd"), 3.0f);
  expect_true("int read", rig.tree->getTreeParamInt("idx") == 4);
  expect_true("trig read", rig.tree->getTreeParamTrigger("go"));
}

void test_apply_document_topology_atomic_rollback_on_failure() {
  Rig rig;
  rig.addClip("idle", "00000000-0000-0000-0000-000000000401", 2.0f, 1.0f);
  rig.addClip("walk", "00000000-0000-0000-0000-000000000402", 2.0f, 5.0f);

  expect_true("set idle", rig.tree->setStateClip("Idle", "idle"));
  expect_true("set walk", rig.tree->setStateClip("Walk", "walk"));
  expect_true("set start", rig.tree->setStartState("Idle"));
  rig.tree->setAssetGuid("dddddddd-0000-0000-0000-000000000403");
  rig.tree->setActive(true);
  expect_true("start idle", rig.tree->start("Idle"));
  rig.tree->setSampleTime(0.75f);

  // Build a document with a WIP Blend2 (empty clips) that fails applyTopologyData.
  AnimationTreeCanvasDocument invalid_doc;
  AnimationTreeTopologyData empty;
  expect_true(
      "open invalid doc",
      invalid_doc.openFromYaml("eeeeeeee-0000-0000-0000-000000000404",
                               "assets/bad.animationtree.yaml",
                               "resources/bad.animtree.yaml",
                               AssetYaml::serializeAnimationTreeTopologyData(
                                   empty)));
  expect_true("add valid state", invalid_doc.addState("NewState", "clip", "idle"));
  expect_true("add wip blend2", invalid_doc.addBlend2("DraftBlend"));

  expect_true("apply fails",
              !applyDocumentTopologyToLiveTree(invalid_doc, rig.tree));

  // Verify live tree was atomically rolled back to its prior working state.
  expect_true("active preserved", rig.tree->isActive());
  expect_true("guid preserved",
              rig.tree->getAssetGuid() ==
                  "dddddddd-0000-0000-0000-000000000403");
  expect_true("state preserved", rig.tree->getCurrentStateName() == "Idle");
  expect_near("time preserved", rig.tree->getSampleTime(), 0.75f);
  AnimationStateDefinition def;
  expect_true("idle def preserved", rig.tree->getStateDefinition("Idle", def));
  expect_true("walk def preserved", rig.tree->getStateDefinition("Walk", def));
  expect_true("partial state absent",
              !rig.tree->getStateDefinition("NewState", def));
}

void test_failed_hot_apply_preserves_transient_preview_state() {
  Rig rig;
  rig.addClip("idle", "00000000-0000-0000-0000-000000000501", 2.0f, 1.0f);
  rig.addClip("walk", "00000000-0000-0000-0000-000000000502", 2.0f, 5.0f);
  rig.addClip("shot", "00000000-0000-0000-0000-000000000503", 2.0f, 9.0f);
  rig.addClip("add", "00000000-0000-0000-0000-000000000504", 2.0f, 2.0f);

  expect_true("set idle", rig.tree->setStateClip("Idle", "idle"));
  expect_true("set walk", rig.tree->setStateClip("Walk", "walk"));
  expect_true("set start", rig.tree->setStartState("Idle"));
  rig.tree->setAssetGuid("ffffffff-0000-0000-0000-000000000505");
  rig.tree->setActive(true);
  expect_true("start idle", rig.tree->start("Idle"));
  rig.tree->setTreeParamFloat("speed", 3.5f);

  // Build an invalid document topology (WIP Blend2 with empty clips).
  AnimationTreeCanvasDocument invalid_doc;
  AnimationTreeTopologyData empty;
  expect_true(
      "open invalid doc",
      invalid_doc.openFromYaml("12345678-0000-0000-0000-000000000506",
                               "assets/invalid.animationtree.yaml",
                               "resources/invalid.animtree.yaml",
                               AssetYaml::serializeAnimationTreeTopologyData(
                                   empty)));
  expect_true("add valid state",
              invalid_doc.addState("Candidate", "clip", "idle"));
  expect_true("add wip blend2", invalid_doc.addBlend2("DraftBlend"));

  // Sub-case 1: active crossfade preserved on failed hot-apply.
  expect_true("begin crossfade", rig.tree->travel("Walk", 1.0f));
  rig.tree->advance(0.25f);
  expect_true("crossfade active before", rig.tree->isStateCrossfading());
  const float fade_elapsed_before = rig.tree->getCrossfadeElapsed();
  expect_true("apply fails during crossfade",
              !applyDocumentTopologyToLiveTree(invalid_doc, rig.tree));
  expect_true("crossfade preserved", rig.tree->isStateCrossfading());
  expect_true("crossfade from preserved",
              rig.tree->getCrossfadeFromState() == "Idle");
  expect_true("crossfade to preserved",
              rig.tree->getCrossfadeToState() == "Walk");
  expect_near("crossfade elapsed preserved", rig.tree->getCrossfadeElapsed(),
              fade_elapsed_before);

  // Sub-case 2: active OneShot, ClipPlay override, and Add2 runtime weight/time.
  expect_true("set add2 clip", rig.tree->setAdd2ClipName("add"));
  rig.tree->setAdd2Weight(0.45f);
  rig.tree->setAdd2Time(0.3f);
  expect_true("start clipPlay", rig.tree->clipPlay("walk"));
  expect_true("start oneshot", rig.tree->requestOneShot("shot"));
  rig.tree->advance(0.25f);

  const float oneshot_time_before = rig.tree->getOneShotTime();
  const float clip_play_time_before = rig.tree->getClipPlayTime();
  const float add2_time_before = rig.tree->getAdd2Time();

  expect_true("apply fails with transient preview state",
              !applyDocumentTopologyToLiveTree(invalid_doc, rig.tree));

  expect_true("active preserved", rig.tree->isActive());
  expect_true("guid preserved",
              rig.tree->getAssetGuid() ==
                  "ffffffff-0000-0000-0000-000000000505");
  expect_true("state preserved", rig.tree->getCurrentStateName() == "Walk");
  expect_near("param preserved", rig.tree->getTreeParamFloat("speed"), 3.5f);

  expect_true("oneshot still active", rig.tree->isOneShotActive());
  expect_true("oneshot clip preserved",
              rig.tree->getOneShotClipName() == "shot");
  expect_near("oneshot time preserved", rig.tree->getOneShotTime(),
              oneshot_time_before);

  expect_true("clipPlay still active", rig.tree->isClipPlayOverride());
  expect_true("clipPlay clip preserved",
              rig.tree->getClipPlayClipName() == "walk");
  expect_near("clipPlay time preserved", rig.tree->getClipPlayTime(),
              clip_play_time_before);

  expect_true("add2 clip preserved", rig.tree->getAdd2ClipName() == "add");
  expect_near("add2 weight preserved", rig.tree->getAdd2Weight(), 0.45f);
  expect_near("add2 time preserved", rig.tree->getAdd2Time(), add2_time_before);

  AnimationStateDefinition def;
  expect_true("idle preserved", rig.tree->getStateDefinition("Idle", def));
  expect_true("walk preserved", rig.tree->getStateDefinition("Walk", def));
  expect_true("candidate not leaked",
              !rig.tree->getStateDefinition("Candidate", def));
}

}  // namespace

int main() {
  test_offline_null_tree_snapshot_and_scrub_fallback();
  test_live_snapshot_state_crossfade_and_interrupt_telemetry();
  test_live_snapshot_blendspace1d_2d_weights_blend2_oneshot_add2_and_params();
  test_live_parameter_scrub_drives_skeleton_pose_and_document_apply();
  test_apply_document_topology_atomic_rollback_on_failure();
  test_failed_hot_apply_preserves_transient_preview_state();
  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("animation_tree_live_snapshot_test OK\n");
  return 0;
}
