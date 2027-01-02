#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/core/reflection/engine_c_abi.h"

#include <cstdio>
#include <cstring>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void bind_clip(Blunder::AnimationPlayer& player, const char* clip_name,
               const char* guid) {
  Blunder::AnimationClipData clip;
  clip.duration = 1.0f;
  player.setClipGuid(clip_name, guid);
  player.injectClipData(guid, clip);
}

}  // namespace

int main() {
  using namespace Blunder;
  ObjectDB::clear();
  ClassDB::initialize();

  const ObjectId native_id = ObjectDB::create();
  Object* object = ObjectDB::get(native_id);
  expect_true("object", object != nullptr);
  if (object == nullptr) {
    ClassDB::shutdown();
    ObjectDB::clear();
    return 1;
  }

  AnimationPlayer* player = object->ensureAnimationPlayer();
  AnimationTree* tree = object->ensureAnimationTree();
  bind_clip(*player, "LOOP-actor-idle",
            "11111111-1111-1111-1111-111111111111");
  bind_clip(*player, "ACTN-actor-sitting_down",
            "11111111-1111-1111-1111-111111111112");
  bind_clip(*player, "LOOP-actor-idle_sitting",
            "11111111-1111-1111-1111-111111111113");
  bind_clip(*player, "LOOP-actor-walk",
            "22222222-2222-2222-2222-222222222222");
  bind_clip(*player, "LOOP-actor-trot",
            "33333333-3333-3333-3333-333333333333");
  bind_clip(*player, "LOOP-actor-run",
            "44444444-4444-4444-4444-444444444444");
  bind_clip(*player, "LOOP-actor-dig",
            "55555555-5555-5555-5555-555555555555");
  bind_clip(*player, "LOOP-actor-sleeping",
            "66666666-6666-6666-6666-666666666666");
  bind_clip(*player, "ACTN-actor-wake_up",
            "66666666-6666-6666-6666-666666666667");
  bind_clip(*player, "SYNC-actor-pet01",
            "77777777-7777-7777-7777-777777777777");
  bind_clip(*player, "SYNC-actor-licking",
            "88888888-8888-8888-8888-888888888888");
  bind_clip(*player, "SYNC-actor-snuggle",
            "99999999-9999-9999-9999-999999999999");
  bind_clip(*player, "LOOP-actor-pulling",
            "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa");
  bind_clip(*player, "LOOP-actor-pushing",
            "bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb");
  bind_clip(*player, "SYNC-actor-push_slowly",
            "bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbc");
  bind_clip(*player, "POSE-actor-turn_left",
            "cccccccc-cccc-cccc-cccc-cccccccccccc");
  bind_clip(*player, "POSE-actor-turn_right",
            "dddddddd-dddd-dddd-dddd-dddddddddddd");
  bind_clip(*player, "ACTN-actor-action",
            "dddddddd-dddd-dddd-dddd-ddddddddddde");

  expect_true("Idle clip", tree->setStateClip("Idle", "LOOP-actor-idle"));
  expect_true("sitting down",
              tree->setStateClip("sitting down anim",
                                 "ACTN-actor-sitting_down"));
  expect_true("sitting anim",
              tree->setStateClip("sitting anim",
                                 "LOOP-actor-idle_sitting"));
  expect_true("walk point",
              tree->addBlendSpacePoint("movement_speed", "LOOP-actor-walk",
                                       0.0f));
  expect_true("trot point",
              tree->addBlendSpacePoint("movement_speed", "LOOP-actor-trot",
                                       0.5f));
  expect_true("run point",
              tree->addBlendSpacePoint("movement_speed", "LOOP-actor-run",
                                       1.0f));
  expect_true("Moving",
              tree->setStateBlendSpace("Moving", "movement_speed"));
  expect_true("Digging", tree->setStateClip("Digging", "LOOP-actor-dig"));
  expect_true("Sleeping",
              tree->setStateClip("Sleeping", "LOOP-actor-sleeping"));
  expect_true("Wake Up",
              tree->setStateClip("Wake Up", "ACTN-actor-wake_up"));
  expect_true("Pet", tree->setStateClip("Petting Loops", "SYNC-actor-pet01"));
  expect_true("Interact A",
              tree->setStateClip("Interact A", "SYNC-actor-licking"));
  expect_true("Snuggle",
              tree->setStateClip("Snuggle", "SYNC-actor-snuggle"));
  expect_true("Pull",
              tree->setStateClip("Pulling", "LOOP-actor-pulling"));
  expect_true("Push",
              tree->setStateClip("Pushing", "LOOP-actor-pushing"));
  expect_true("Interact B",
              tree->setStateClip("Interact B", "SYNC-actor-push_slowly"));
  expect_true("Blend2 turn",
              tree->setBlend2Clips("is_right", "POSE-actor-turn_left",
                                   "POSE-actor-turn_right"));
  expect_true("Blend2 action",
              tree->setBlend2Clips("Action Blending", "LOOP-actor-idle",
                                   "ACTN-actor-action"));
  tree->setBlend2BoneFilterEnabled("Action Blending", true);
  expect_true("action filter ear",
              tree->addBlend2BoneFilterBone("Action Blending", "P-ear-1-L"));
  expect_true("action filter mustache",
              tree->addBlend2BoneFilterBone("Action Blending", "P-mustache-1-L"));
  expect_true("action filter nape",
              tree->addBlend2BoneFilterBone("Action Blending", "P-nape_1-L"));
  expect_true("action filter beard",
              tree->addBlend2BoneFilterBone("Action Blending", "beard-1"));
  expect_true("action filter enabled",
              tree->getBlend2BoneFilterEnabled("Action Blending"));
  tree->setTimeSeekRequest(-1.0f);
  expect_true("TimeSeek -1", tree->getTimeSeekRequest() < 0.0f);
  expect_true("start Idle", tree->start("Idle"));
  expect_true("current Idle", tree->getCurrentStateName() == "Idle");
  expect_true("travel sitting down", tree->travel("sitting down anim"));
  expect_true("travel sitting", tree->travel("sitting anim"));
  expect_true("travel Moving", tree->travel("Moving"));
  expect_true("travel Digging", tree->travel("Digging"));
  expect_true("travel Sleeping", tree->travel("Sleeping"));
  expect_true("travel Wake Up", tree->travel("Wake Up"));
  expect_true("travel Pet", tree->travel("Petting Loops"));
  expect_true("travel Interact A", tree->travel("Interact A"));
  expect_true("travel Snuggle", tree->travel("Snuggle"));
  expect_true("travel Pull", tree->travel("Pulling"));
  expect_true("travel Push", tree->travel("Pushing"));
  expect_true("travel Interact B", tree->travel("Interact B"));

  AnimationTree* partner = object->ensureAnimationTree();
  bind_clip(*player, "LOOP-partner-stuck_terrain",
            "10101010-1010-1010-1010-101010101010");
  bind_clip(*player, "LOOP-partner-fallen",
            "eeeeeeee-eeee-eeee-eeee-eeeeeeeeeeee");
  bind_clip(*player, "LOOP-partner-fallen_dragged",
            "ffffffff-ffff-ffff-ffff-ffffffffffff");
  bind_clip(*player, "LOOP-partner-terrain_dragged",
            "12121212-1212-1212-1212-121212121212");
  bind_clip(*player, "LOOP-partner-idle_ice",
            "13131313-1313-1313-1313-131313131313");
  bind_clip(*player, "CINE-partner-intro",
            "14141414-1414-1414-1414-141414141414");
  bind_clip(*player, "CINE-partner-unlocking_gate",
            "15151515-1515-1515-1515-151515151515");
  bind_clip(*player, "CINE-partner-celebrate_gate",
            "16161616-1616-1616-1616-161616161616");
  bind_clip(*player, "CINE-partner-attach_branch",
            "17171717-1717-1717-1717-171717171717");
  expect_true("stuck terrain",
              partner->addBlendSpace2DPoint("Stuck", "LOOP-partner-stuck_terrain", 0.0f,
                                            0.0f));
  expect_true("stuck fallen",
              partner->addBlendSpace2DPoint("Stuck", "LOOP-partner-fallen", 1.0f,
                                            0.0f));
  expect_true("stuck fallen dragged",
              partner->addBlendSpace2DPoint("Stuck", "LOOP-partner-fallen_dragged",
                                            1.0f, 1.0f));
  expect_true("stuck terrain dragged",
              partner->addBlendSpace2DPoint("Stuck", "LOOP-partner-terrain_dragged",
                                            0.0f, 1.0f));
  expect_true("Stuck state", partner->setStateBlendSpace2D("Stuck", "Stuck"));
  expect_true("catch up",
              partner->setStateClip("Seeking and Catching Up",
                                    "LOOP-actor-idle"));
  expect_true("ice", partner->setStateClip("Ice Movement", "LOOP-partner-idle_ice"));
  expect_true("pet loops",
              partner->setStateClip("Petting Loops", "SYNC-actor-pet01"));
  expect_true("hug", partner->setStateClip("Snuggle", "SYNC-actor-snuggle"));
  expect_true("prop",
              partner->setStateClip("Decorating Prop", "CINE-partner-attach_branch"));
  expect_true("door unlock",
              partner->setStateClip("Unlock Gate", "CINE-partner-unlocking_gate"));
  expect_true("door open",
              partner->setStateClip("Open Gate", "CINE-partner-celebrate_gate"));
  expect_true("opening", partner->setStateClip("Intro", "CINE-partner-intro"));
  expect_true("start catch up", partner->start("Seeking and Catching Up"));
  expect_true("travel ice", partner->travel("Ice Movement"));
  expect_true("travel stuck", partner->travel("Stuck"));
  partner->setBlendSpace2DParam("Stuck", 0.5f, 0.25f);
  expect_true("travel pet", partner->travel("Petting Loops"));
  expect_true("travel hug", partner->travel("Snuggle"));
  expect_true("travel prop", partner->travel("Decorating Prop"));
  expect_true("travel door unlock", partner->travel("Unlock Gate"));
  expect_true("travel door open", partner->travel("Open Gate"));
  expect_true("travel opening", partner->travel("Intro"));

  ClassDB::shutdown();
  ObjectDB::clear();
  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("animation_tree_state_machine_test: all passed\n");
  return 0;
}
