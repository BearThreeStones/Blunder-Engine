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
  bind_clip(*player, "LOOP-chocomel-idle",
            "11111111-1111-1111-1111-111111111111");
  bind_clip(*player, "ACTN-chocomel-sitting_down",
            "11111111-1111-1111-1111-111111111112");
  bind_clip(*player, "LOOP-chocomel-idle_sitting",
            "11111111-1111-1111-1111-111111111113");
  bind_clip(*player, "LOOP-chocomel-walk",
            "22222222-2222-2222-2222-222222222222");
  bind_clip(*player, "LOOP-chocomel-trot",
            "33333333-3333-3333-3333-333333333333");
  bind_clip(*player, "LOOP-chocomel-run",
            "44444444-4444-4444-4444-444444444444");
  bind_clip(*player, "LOOP-chocomel-dig",
            "55555555-5555-5555-5555-555555555555");
  bind_clip(*player, "LOOP-chocomel-sleeping",
            "66666666-6666-6666-6666-666666666666");
  bind_clip(*player, "ACTN-chocomel-wake_up",
            "66666666-6666-6666-6666-666666666667");
  bind_clip(*player, "SYNC-chocomel-pet01",
            "77777777-7777-7777-7777-777777777777");
  bind_clip(*player, "SYNC-chocomel-licking",
            "88888888-8888-8888-8888-888888888888");
  bind_clip(*player, "SYNC-chocomel-snuggle",
            "99999999-9999-9999-9999-999999999999");
  bind_clip(*player, "LOOP-chocomel-pulling",
            "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa");
  bind_clip(*player, "LOOP-chocomel-pushing",
            "bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb");
  bind_clip(*player, "SYNC-chocomel-push_slowly",
            "bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbc");
  bind_clip(*player, "POSE-chocomel-turn_left",
            "cccccccc-cccc-cccc-cccc-cccccccccccc");
  bind_clip(*player, "POSE-chocomel-turn_right",
            "dddddddd-dddd-dddd-dddd-dddddddddddd");
  bind_clip(*player, "ACTN-chocomel-bark",
            "dddddddd-dddd-dddd-dddd-ddddddddddde");

  expect_true("Idle clip", tree->setStateClip("Idle", "LOOP-chocomel-idle"));
  expect_true("sitting down",
              tree->setStateClip("sitting down anim",
                                 "ACTN-chocomel-sitting_down"));
  expect_true("sitting anim",
              tree->setStateClip("sitting anim",
                                 "LOOP-chocomel-idle_sitting"));
  expect_true("walk point",
              tree->addBlendSpacePoint("movement_speed", "LOOP-chocomel-walk",
                                       0.0f));
  expect_true("trot point",
              tree->addBlendSpacePoint("movement_speed", "LOOP-chocomel-trot",
                                       0.5f));
  expect_true("run point",
              tree->addBlendSpacePoint("movement_speed", "LOOP-chocomel-run",
                                       1.0f));
  expect_true("Moving",
              tree->setStateBlendSpace("Moving", "movement_speed"));
  expect_true("Digging", tree->setStateClip("Digging", "LOOP-chocomel-dig"));
  expect_true("Sleeping",
              tree->setStateClip("Sleeping", "LOOP-chocomel-sleeping"));
  expect_true("Wake Up",
              tree->setStateClip("Wake Up", "ACTN-chocomel-wake_up"));
  expect_true("Pet", tree->setStateClip("Petting Loops", "SYNC-chocomel-pet01"));
  expect_true("Lick",
              tree->setStateClip("Licking Pinda", "SYNC-chocomel-licking"));
  expect_true("Snuggle",
              tree->setStateClip("Snuggle", "SYNC-chocomel-snuggle"));
  expect_true("Pull",
              tree->setStateClip("Pulling", "LOOP-chocomel-pulling"));
  expect_true("Push",
              tree->setStateClip("Pushing", "LOOP-chocomel-pushing"));
  expect_true("Push Pinda",
              tree->setStateClip("Pushing Pinda", "SYNC-chocomel-push_slowly"));
  expect_true("Blend2 turn",
              tree->setBlend2Clips("is_right", "POSE-chocomel-turn_left",
                                   "POSE-chocomel-turn_right"));
  expect_true("Blend2 bark",
              tree->setBlend2Clips("Bark Blending", "LOOP-chocomel-idle",
                                   "ACTN-chocomel-bark"));
  tree->setBlend2BoneFilterEnabled("Bark Blending", true);
  expect_true("bark filter ear",
              tree->addBlend2BoneFilterBone("Bark Blending", "P-ear-1-L"));
  expect_true("bark filter mustache",
              tree->addBlend2BoneFilterBone("Bark Blending", "P-mustache-1-L"));
  expect_true("bark filter nape",
              tree->addBlend2BoneFilterBone("Bark Blending", "P-nape_1-L"));
  expect_true("bark filter beard",
              tree->addBlend2BoneFilterBone("Bark Blending", "beard-1"));
  expect_true("bark filter enabled",
              tree->getBlend2BoneFilterEnabled("Bark Blending"));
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
  expect_true("travel Lick", tree->travel("Licking Pinda"));
  expect_true("travel Snuggle", tree->travel("Snuggle"));
  expect_true("travel Pull", tree->travel("Pulling"));
  expect_true("travel Push", tree->travel("Pushing"));
  expect_true("travel Push Pinda", tree->travel("Pushing Pinda"));

  AnimationTree* pinda = object->ensureAnimationTree();
  bind_clip(*player, "LOOP-pinda-stuck_snow",
            "10101010-1010-1010-1010-101010101010");
  bind_clip(*player, "LOOP-pinda-fallen",
            "eeeeeeee-eeee-eeee-eeee-eeeeeeeeeeee");
  bind_clip(*player, "LOOP-pinda-fallen_dragged",
            "ffffffff-ffff-ffff-ffff-ffffffffffff");
  bind_clip(*player, "LOOP-pinda-snow_dragged",
            "12121212-1212-1212-1212-121212121212");
  bind_clip(*player, "LOOP-Pinda-idle_ice",
            "13131313-1313-1313-1313-131313131313");
  bind_clip(*player, "CINE-pinda-intro",
            "14141414-1414-1414-1414-141414141414");
  bind_clip(*player, "CINE-pinda-unlocking_gate",
            "15151515-1515-1515-1515-151515151515");
  bind_clip(*player, "CINE-pinda-celebrate_gate",
            "16161616-1616-1616-1616-161616161616");
  bind_clip(*player, "CINE-pinda-attach_branch",
            "17171717-1717-1717-1717-171717171717");
  expect_true("stuck snow",
              pinda->addBlendSpace2DPoint("Stuck", "LOOP-pinda-stuck_snow", 0.0f,
                                          0.0f));
  expect_true("stuck fallen",
              pinda->addBlendSpace2DPoint("Stuck", "LOOP-pinda-fallen", 1.0f,
                                          0.0f));
  expect_true("stuck fallen dragged",
              pinda->addBlendSpace2DPoint("Stuck", "LOOP-pinda-fallen_dragged",
                                          1.0f, 1.0f));
  expect_true("stuck snow dragged",
              pinda->addBlendSpace2DPoint("Stuck", "LOOP-pinda-snow_dragged",
                                          0.0f, 1.0f));
  expect_true("Stuck state", pinda->setStateBlendSpace2D("Stuck", "Stuck"));
  expect_true("catch up",
              pinda->setStateClip("Seeking and Catching Up",
                                  "LOOP-chocomel-idle"));
  expect_true("ice", pinda->setStateClip("Ice Movement", "LOOP-Pinda-idle_ice"));
  expect_true("pet loops",
              pinda->setStateClip("Petting Loops", "SYNC-chocomel-pet01"));
  expect_true("hug", pinda->setStateClip("Snuggle", "SYNC-chocomel-snuggle"));
  expect_true("snowman",
              pinda->setStateClip("Decorating Snowman", "CINE-pinda-attach_branch"));
  expect_true("door unlock",
              pinda->setStateClip("Unlock Gate", "CINE-pinda-unlocking_gate"));
  expect_true("door open",
              pinda->setStateClip("Open Gate", "CINE-pinda-celebrate_gate"));
  expect_true("opening", pinda->setStateClip("Intro", "CINE-pinda-intro"));
  expect_true("start catch up", pinda->start("Seeking and Catching Up"));
  expect_true("travel ice", pinda->travel("Ice Movement"));
  expect_true("travel stuck", pinda->travel("Stuck"));
  pinda->setBlendSpace2DParam("Stuck", 0.5f, 0.25f);
  expect_true("travel pet", pinda->travel("Petting Loops"));
  expect_true("travel hug", pinda->travel("Snuggle"));
  expect_true("travel snowman", pinda->travel("Decorating Snowman"));
  expect_true("travel door unlock", pinda->travel("Unlock Gate"));
  expect_true("travel door open", pinda->travel("Open Gate"));
  expect_true("travel opening", pinda->travel("Intro"));

  ClassDB::shutdown();
  ObjectDB::clear();
  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("dogwalk_december_gameplay_test: all passed\n");
  return 0;
}
