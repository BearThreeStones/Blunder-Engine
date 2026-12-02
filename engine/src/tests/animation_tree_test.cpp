#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/core/reflection/message_dispatch.h"

#include <glm/gtc/quaternion.hpp>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

bool float_near(float a, float b, float eps = 1e-5f) {
  return std::fabs(a - b) < eps;
}

bool vec3_near(const Blunder::Vec3& a, const Blunder::Vec3& b,
               float eps = 1e-4f) {
  return float_near(a.x, b.x, eps) && float_near(a.y, b.y, eps) &&
         float_near(a.z, b.z, eps);
}

Blunder::AnimationTrack makeTranslationTrack(
    const char* bone, Blunder::AnimationInterpolation interpolation,
    std::initializer_list<std::pair<float, Blunder::Vec3>> keys) {
  Blunder::AnimationTrack track;
  track.bone = bone;
  track.channel = Blunder::AnimationChannel::Translation;
  track.interpolation = interpolation;
  for (const auto& key : keys) {
    Blunder::AnimationKeyframe frame;
    frame.time = key.first;
    frame.value = {key.second.x, key.second.y, key.second.z};
    track.keys.push_back(frame);
  }
  return track;
}

Blunder::AnimationTrack makeRotationTrack(
    const char* bone, Blunder::AnimationInterpolation interpolation,
    std::initializer_list<std::pair<float, Blunder::Quat>> keys) {
  Blunder::AnimationTrack track;
  track.bone = bone;
  track.channel = Blunder::AnimationChannel::Rotation;
  track.interpolation = interpolation;
  for (const auto& key : keys) {
    Blunder::AnimationKeyframe frame;
    frame.time = key.first;
    frame.value = {key.second.x, key.second.y, key.second.z, key.second.w};
    track.keys.push_back(frame);
  }
  return track;
}

bool quat_near(const Blunder::Quat& a, const Blunder::Quat& b,
               float eps = 1e-4f) {
  const float dot = std::fabs(glm::dot(a, b));
  return float_near(dot, 1.0f, eps);
}

Blunder::Skeleton makeSingleBoneSkeleton(const char* bone_name) {
  Blunder::Skeleton skeleton;
  skeleton.addBone(bone_name, -1);
  return skeleton;
}

Blunder::AnimationClipData make_test_clip(const char* name, float duration) {
  Blunder::AnimationClipData clip;
  clip.name = name;
  clip.duration = duration;
  return clip;
}

void test_object_hosts_animation_tree_with_player_and_skeleton() {
  using namespace Blunder;

  ObjectDB::clear();
  const ObjectId id = ObjectDB::create();
  Object* object = ObjectDB::get(id);
  expect_true("object created", object != nullptr);
  if (object == nullptr) {
    return;
  }

  expect_true("no tree initially", !object->hasAnimationTree());
  expect_true("get tree null", object->getAnimationTree() == nullptr);

  AnimationTree* tree = object->ensureAnimationTree();
  expect_true("ensure returns tree", tree != nullptr);
  expect_true("has tree", object->hasAnimationTree());
  expect_true("get matches ensure", object->getAnimationTree() == tree);

  AnimationTree* again = object->ensureAnimationTree();
  expect_true("ensure idempotent", again == tree);

  Skeleton* skeleton = object->ensureSkeleton();
  AnimationPlayer* player = object->ensureAnimationPlayer();
  expect_true("co-located skeleton", skeleton != nullptr);
  expect_true("co-located player", player != nullptr);
  expect_true("tree still same", object->getAnimationTree() == tree);

  object->clearAnimationTree();
  expect_true("cleared", !object->hasAnimationTree());
  expect_true("get null after clear", object->getAnimationTree() == nullptr);

  ObjectDB::clear();
}

void test_tree_resolves_clip_guid_via_player_map() {
  using namespace Blunder;

  AnimationPlayer player;
  AnimationTree tree;
  tree.bindAnimationPlayer(&player);

  const eastl::string walk_guid = "33333333-3333-3333-3333-333333333333";
  player.setClipGuid("LOOP-chocomel-walk", walk_guid);

  eastl::string resolved_guid;
  expect_true("resolve known clip name",
              tree.resolveClipGuid("LOOP-chocomel-walk", resolved_guid));
  expect_true("guid matches player map", resolved_guid == walk_guid);
  expect_true("unknown name fails",
              !tree.resolveClipGuid("missing-clip", resolved_guid));
}

void test_tree_resolves_clip_data_via_player_map() {
  using namespace Blunder;

  AnimationPlayer player;
  AnimationTree tree;
  tree.bindAnimationPlayer(&player);

  const eastl::string walk_guid = "33333333-3333-3333-3333-333333333333";
  player.setClipGuid("LOOP-chocomel-walk", walk_guid);
  player.injectClipData(walk_guid, make_test_clip("LOOP-chocomel-walk", 1.25f));

  const AnimationClipData* clip =
      tree.resolveClipForName("LOOP-chocomel-walk");
  expect_true("resolve clip for name", clip != nullptr);
  expect_true("clip duration", clip != nullptr && clip->duration == 1.25f);
  expect_true("missing clip fails",
              tree.resolveClipForName("missing-clip") == nullptr);
}

void test_object_tree_resolves_through_hosted_player() {
  using namespace Blunder;

  ObjectDB::clear();
  const ObjectId id = ObjectDB::create();
  Object* object = ObjectDB::get(id);
  expect_true("object created", object != nullptr);
  if (object == nullptr) {
    return;
  }

  object->ensureSkeleton();
  AnimationPlayer* player = object->ensureAnimationPlayer();
  AnimationTree* tree = object->ensureAnimationTree();
  expect_true("tree bound to object player", tree != nullptr);

  const eastl::string walk_guid = "44444444-4444-4444-4444-444444444444";
  player->setClipGuid("LOOP-chocomel-walk", walk_guid);
  player->injectClipData(walk_guid, make_test_clip("LOOP-chocomel-walk", 2.0f));

  eastl::string resolved_guid;
  expect_true("object tree resolves guid",
              tree->resolveClipGuid("LOOP-chocomel-walk", resolved_guid));
  expect_true("guid from hosted player", resolved_guid == walk_guid);

  const AnimationClipData* clip =
      tree->resolveClipForName("LOOP-chocomel-walk");
  expect_true("object tree resolves clip", clip != nullptr);
  expect_true("clip duration from hosted player",
              clip != nullptr && clip->duration == 2.0f);

  ObjectDB::clear();
}

void test_classdb_animation_tree_named_api() {
  using namespace Blunder;

  ClassDB::initialize();
  expect_true("AnimationTree registered", ClassDB::hasClass("AnimationTree"));

  AnimationPlayer player;
  AnimationTree tree;
  tree.bindAnimationPlayer(&player);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";
  const eastl::string turn_guid = "33333333-3333-3333-3333-333333333333";
  const eastl::string trip_guid = "44444444-4444-4444-4444-444444444444";
  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("turn", turn_guid);
  player.setClipGuid("trip", trip_guid);

  tree.addBlendSpacePoint("Locomotion", "idle", 0.0f);
  tree.addBlendSpacePoint("Locomotion", "walk", 1.0f);
  tree.setStateBlendSpace("Locomotion", "Locomotion");

  Variant has_player;
  expect_true("has_animation_player property",
              ClassDB::getProperty(&tree, "AnimationTree", "has_animation_player",
                                   has_player));
  expect_true("has_animation_player true", has_player.asBool());

  expect_true("set active property",
              ClassDB::setProperty(&tree, "AnimationTree", "active", Variant(true)));
  Variant active;
  expect_true("get active property",
              ClassDB::getProperty(&tree, "AnimationTree", "active", active));
  expect_true("active true", active.asBool());

  expect_true("set current_state property",
              ClassDB::setProperty(&tree, "AnimationTree", "current_state",
                                   Variant(eastl::string("Locomotion"))));
  Variant current_state;
  expect_true("get current_state property",
              ClassDB::getProperty(&tree, "AnimationTree", "current_state",
                                   current_state));
  expect_true("current_state locomotion",
              current_state.asString() == "Locomotion");

  MethodBind* travel_method =
      ClassDB::getMethod("AnimationTree", "travel");
  expect_true("travel method registered", travel_method != nullptr);
  if (travel_method != nullptr) {
    Variant travel_arg(eastl::string("Locomotion"));
    const void* travel_args[] = {&travel_arg};
    Variant travel_ret;
    travel_method->ptrcall(&tree, travel_args, &travel_ret);
    expect_true("travel method ok", travel_ret.asBool());
  }

  MethodBind* start_method = ClassDB::getMethod("AnimationTree", "start");
  expect_true("start method registered", start_method != nullptr);
  if (start_method != nullptr) {
    Variant start_arg(eastl::string("Locomotion"));
    const void* start_args[] = {&start_arg};
    Variant start_ret;
    start_method->ptrcall(&tree, start_args, &start_ret);
    expect_true("start method ok", start_ret.asBool());
    expect_true("start resets sample time", tree.getSampleTime() == 0.0f);
  }

  MethodBind* scalar_method =
      ClassDB::getMethod("AnimationTree", "set_blend_space_scalar");
  expect_true("set_blend_space_scalar method registered", scalar_method != nullptr);
  if (scalar_method != nullptr) {
    Variant node_arg(eastl::string("Locomotion"));
    Variant scalar_arg(0.75f);
    const void* scalar_args[] = {&node_arg, &scalar_arg};
    Variant scalar_ret;
    scalar_method->ptrcall(&tree, scalar_args, &scalar_ret);
    expect_true("scalar method ok", scalar_ret.asBool());
    expect_true("scalar applied", tree.getBlendSpaceScalar("Locomotion") == 0.75f);
  }

  expect_true("set add2_clip property",
              ClassDB::setProperty(&tree, "AnimationTree", "add2_clip",
                                   Variant(eastl::string("turn"))));
  expect_true("set add2_weight property",
              ClassDB::setProperty(&tree, "AnimationTree", "add2_weight",
                                   Variant(0.25f)));
  Variant add2_clip;
  Variant add2_weight;
  expect_true("get add2_clip property",
              ClassDB::getProperty(&tree, "AnimationTree", "add2_clip", add2_clip));
  expect_true("get add2_weight property",
              ClassDB::getProperty(&tree, "AnimationTree", "add2_weight",
                                   add2_weight));
  expect_true("add2_clip turn", add2_clip.asString() == "turn");
  expect_true("add2_weight 0.25", add2_weight.asFloat() == 0.25f);

  expect_true("set oneshot_slot_clip property",
              ClassDB::setProperty(&tree, "AnimationTree", "oneshot_slot_clip",
                                   Variant(eastl::string("trip"))));
  Variant oneshot_slot;
  expect_true("get oneshot_slot_clip property",
              ClassDB::getProperty(&tree, "AnimationTree", "oneshot_slot_clip",
                                   oneshot_slot));
  expect_true("oneshot_slot trip", oneshot_slot.asString() == "trip");

  MethodBind* oneshot_method =
      ClassDB::getMethod("AnimationTree", "request_oneshot");
  expect_true("request_oneshot method registered", oneshot_method != nullptr);
  if (oneshot_method != nullptr) {
    Variant oneshot_arg(eastl::string("trip"));
    const void* oneshot_args[] = {&oneshot_arg};
    Variant oneshot_ret;
    oneshot_method->ptrcall(&tree, oneshot_args, &oneshot_ret);
    expect_true("request_oneshot ok", oneshot_ret.asBool());
    expect_true("oneshot active", tree.isOneShotActive());
  }

  ClassDB::shutdown();
}

void test_active_tree_blocks_player_play_and_two_slot_bone_writes() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";
  const eastl::string tree_guid = "33333333-3333-3333-3333-333333333333";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  AnimationClipData tree_pose;
  tree_pose.duration = 1.0f;
  tree_pose.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(7.0f, 0.0f, 0.0f)}, {1.0f, Vec3(7.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("tree_pose", tree_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(tree_guid, tree_pose);

  expect_true("tree inactive initially", !tree.isActive());
  expect_true("set tree sample clip", tree.setSampleClipName("tree_pose"));
  expect_true("activate tree", tree.setActive(true));
  expect_true("tree active", tree.isActive());
  expect_true("tree pose after activate",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(7.0f, 0.0f, 0.0f)));

  player.setSlot(0, "idle");
  player.setSlot(1, "walk");
  player.setBlendWeight(0.5f);
  expect_true("player play while tree active", player.play("idle"));
  expect_true("player still blocked by tree",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(7.0f, 0.0f, 0.0f)));

  player.advance(0.25f);
  expect_true("advance does not apply player two-slot blend",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(7.0f, 0.0f, 0.0f)));
}

void test_inactive_tree_restores_player_two_slot_sampling() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";
  const eastl::string tree_guid = "33333333-3333-3333-3333-333333333333";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  AnimationClipData tree_pose;
  tree_pose.duration = 1.0f;
  tree_pose.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(7.0f, 0.0f, 0.0f)}, {1.0f, Vec3(7.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("tree_pose", tree_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(tree_guid, tree_pose);

  player.setSlot(0, "idle");
  player.setSlot(1, "walk");
  player.setBlendWeight(0.5f);
  expect_true("player play while tree inactive", player.play("idle"));
  expect_true("player dual-slot pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));

  tree.setSampleClipName("tree_pose");
  expect_true("activate tree", tree.setActive(true));
  expect_true("tree overrides player pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(7.0f, 0.0f, 0.0f)));

  expect_true("deactivate tree", tree.setActive(false));
  expect_true("player path restored after deactivate",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));
}

void test_base_then_add2_bind_rest_additive_not_lerp_dual_track() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  skeleton.setBoneRestLocal(0, BoneTransform{});

  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string base_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string add2_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData base_clip;
  base_clip.duration = 1.0f;
  base_clip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(4.0f, 0.0f, 0.0f)}, {1.0f, Vec3(4.0f, 0.0f, 0.0f)}}));

  AnimationClipData add2_clip;
  add2_clip.duration = 1.0f;
  add2_clip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(2.0f, 0.0f, 0.0f)}, {1.0f, Vec3(2.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("locomotion", base_guid);
  player.setClipGuid("turn_add", add2_guid);
  player.injectClipData(base_guid, base_clip);
  player.injectClipData(add2_guid, add2_clip);

  expect_true("set base clip", tree.setSampleClipName("locomotion"));
  expect_true("set add2 clip", tree.setAdd2ClipName("turn_add"));
  tree.setAdd2Weight(0.5f);
  expect_true("activate tree", tree.setActive(true));

  const Vec3 additive_expected(5.0f, 0.0f, 0.0f);
  expect_true("base then bind/rest additive",
              vec3_near(skeleton.getBonePoseLocal(0).translation, additive_expected));

  const Vec3 lerp_dual_track(3.0f, 0.0f, 0.0f);
  expect_true("not phase2 lerp dual-track",
              !vec3_near(skeleton.getBonePoseLocal(0).translation, lerp_dual_track));

  tree.setAdd2Weight(0.0f);
  tree.sampleBoundSkeleton();
  expect_true("add2 weight zero skips additive",
              vec3_near(skeleton.getBonePoseLocal(0).translation, Vec3(4.0f, 0.0f, 0.0f)));
}

void test_object_binding_blocks_player_while_tree_active() {
  using namespace Blunder;

  ObjectDB::clear();
  const ObjectId id = ObjectDB::create();
  Object* object = ObjectDB::get(id);
  expect_true("object created", object != nullptr);
  if (object == nullptr) {
    return;
  }

  Skeleton* skeleton = object->ensureSkeleton();
  AnimationPlayer* player = object->ensureAnimationPlayer();
  AnimationTree* tree = object->ensureAnimationTree();

  const eastl::string idle_guid = "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa";
  const eastl::string walk_guid = "bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb";
  const eastl::string tree_guid = "cccccccc-cccc-cccc-cccc-cccccccccccc";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  AnimationClipData tree_pose;
  tree_pose.duration = 1.0f;
  tree_pose.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(6.0f, 0.0f, 0.0f)}, {1.0f, Vec3(6.0f, 0.0f, 0.0f)}}));

  skeleton->addBone("Hips", -1);
  player->setClipGuid("idle", idle_guid);
  player->setClipGuid("walk", walk_guid);
  player->setClipGuid("tree_pose", tree_guid);
  player->injectClipData(idle_guid, idle);
  player->injectClipData(walk_guid, walk);
  player->injectClipData(tree_guid, tree_pose);

  tree->setSampleClipName("tree_pose");
  expect_true("object tree activate", tree->setActive(true));
  expect_true("object tree pose",
              vec3_near(skeleton->getBonePoseLocal(0).translation,
                        Vec3(6.0f, 0.0f, 0.0f)));

  player->setSlot(0, "idle");
  player->setSlot(1, "walk");
  player->setBlendWeight(0.5f);
  expect_true("object player play blocked", player->play("idle"));
  expect_true("object skeleton still tree pose",
              vec3_near(skeleton->getBonePoseLocal(0).translation,
                        Vec3(6.0f, 0.0f, 0.0f)));

  expect_true("object tree deactivate", tree->setActive(false));
  expect_true("object player restored",
              vec3_near(skeleton->getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));

  ObjectDB::clear();
}

void test_blend_space1d_neighbor_lerp_feeds_base_pose() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);

  expect_true("add idle point", tree.addBlendSpacePoint("Locomotion", "idle", 0.0f));
  expect_true("add walk point", tree.addBlendSpacePoint("Locomotion", "walk", 1.0f));
  expect_true("set base blend space", tree.setBaseBlendSpaceNode("Locomotion"));
  tree.setBlendSpaceScalar("Locomotion", 0.5f);
  expect_true("activate tree", tree.setActive(true));

  expect_true("neighbor lerp midpoint",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));
}

void test_blend_space1d_clamps_endpoints() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);

  tree.addBlendSpacePoint("Locomotion", "idle", 0.0f);
  tree.addBlendSpacePoint("Locomotion", "walk", 1.0f);
  tree.setBaseBlendSpaceNode("Locomotion");
  expect_true("activate tree", tree.setActive(true));

  tree.setBlendSpaceScalar("Locomotion", -1.0f);
  tree.sampleBoundSkeleton();
  expect_true("clamp below min",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(0.0f, 0.0f, 0.0f)));

  tree.setBlendSpaceScalar("Locomotion", 2.0f);
  tree.sampleBoundSkeleton();
  expect_true("clamp above max",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(10.0f, 0.0f, 0.0f)));
}

void test_blend_space1d_scalar_by_node_logical_name() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string slow_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string fast_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData slow;
  slow.duration = 1.0f;
  slow.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData fast;
  fast.duration = 1.0f;
  fast.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(8.0f, 0.0f, 0.0f)}, {1.0f, Vec3(8.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("slow", slow_guid);
  player.setClipGuid("fast", fast_guid);
  player.injectClipData(slow_guid, slow);
  player.injectClipData(fast_guid, fast);

  tree.addBlendSpacePoint("Locomotion", "slow", 0.0f);
  tree.addBlendSpacePoint("Locomotion", "fast", 1.0f);
  tree.addBlendSpacePoint("UpperBody", "slow", 0.0f);
  tree.addBlendSpacePoint("UpperBody", "fast", 1.0f);
  tree.setBaseBlendSpaceNode("Locomotion");
  tree.setBlendSpaceScalar("Locomotion", 1.0f);
  tree.setBlendSpaceScalar("UpperBody", 0.0f);
  expect_true("locomotion scalar stored", tree.getBlendSpaceScalar("Locomotion") == 1.0f);
  expect_true("upper body scalar stored", tree.getBlendSpaceScalar("UpperBody") == 0.0f);
  expect_true("activate tree", tree.setActive(true));

  expect_true("base uses locomotion scalar only",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(8.0f, 0.0f, 0.0f)));
}

void test_blend_space1d_rotation_uses_slerp() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string left_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string right_guid = "22222222-2222-2222-2222-222222222222";

  const Quat rot_a = glm::angleAxis(glm::radians(0.0f), Vec3(0.0f, 1.0f, 0.0f));
  const Quat rot_b = glm::angleAxis(glm::radians(90.0f), Vec3(0.0f, 1.0f, 0.0f));
  const Quat expected = glm::slerp(rot_a, rot_b, 0.5f);

  AnimationClipData clip_a;
  clip_a.duration = 1.0f;
  clip_a.tracks.push_back(makeRotationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, rot_a}, {1.0f, rot_a}}));

  AnimationClipData clip_b;
  clip_b.duration = 1.0f;
  clip_b.tracks.push_back(makeRotationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, rot_b}, {1.0f, rot_b}}));

  player.setClipGuid("left", left_guid);
  player.setClipGuid("right", right_guid);
  player.injectClipData(left_guid, clip_a);
  player.injectClipData(right_guid, clip_b);

  tree.addBlendSpacePoint("Locomotion", "left", 0.0f);
  tree.addBlendSpacePoint("Locomotion", "right", 1.0f);
  tree.setBaseBlendSpaceNode("Locomotion");
  tree.setBlendSpaceScalar("Locomotion", 0.5f);
  expect_true("activate tree", tree.setActive(true));

  expect_true("rotation slerp midpoint",
              quat_near(skeleton.getBonePoseLocal(0).rotation, expected));
}

void test_blend_space1d_base_then_add2_stacks() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  skeleton.setBoneRestLocal(0, BoneTransform{});

  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string slow_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string fast_guid = "22222222-2222-2222-2222-222222222222";
  const eastl::string add2_guid = "33333333-3333-3333-3333-333333333333";

  AnimationClipData slow;
  slow.duration = 1.0f;
  slow.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData fast;
  fast.duration = 1.0f;
  fast.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(8.0f, 0.0f, 0.0f)}, {1.0f, Vec3(8.0f, 0.0f, 0.0f)}}));

  AnimationClipData add2_clip;
  add2_clip.duration = 1.0f;
  add2_clip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(2.0f, 0.0f, 0.0f)}, {1.0f, Vec3(2.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("slow", slow_guid);
  player.setClipGuid("fast", fast_guid);
  player.setClipGuid("turn_add", add2_guid);
  player.injectClipData(slow_guid, slow);
  player.injectClipData(fast_guid, fast);
  player.injectClipData(add2_guid, add2_clip);

  tree.addBlendSpacePoint("Locomotion", "slow", 0.0f);
  tree.addBlendSpacePoint("Locomotion", "fast", 1.0f);
  tree.setBaseBlendSpaceNode("Locomotion");
  tree.setBlendSpaceScalar("Locomotion", 0.5f);
  expect_true("set add2 clip", tree.setAdd2ClipName("turn_add"));
  tree.setAdd2Weight(0.5f);
  expect_true("activate tree", tree.setActive(true));

  const Vec3 expected(5.0f, 0.0f, 0.0f);
  expect_true("blend space base then add2 additive",
              vec3_near(skeleton.getBonePoseLocal(0).translation, expected));
}

void test_state_machine_travel_clip_state_feeds_base_pose() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(9.0f, 0.0f, 0.0f)}, {1.0f, Vec3(9.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);

  expect_true("register idle clip state",
              tree.setStateClip("Idle", "idle"));
  expect_true("register walk clip state",
              tree.setStateClip("Walk", "walk"));
  expect_true("activate tree", tree.setActive(true));
  expect_true("travel to walk clip state", tree.travel("Walk"));
  expect_true("current state is walk", tree.getCurrentStateName() == "Walk");

  expect_true("walk clip pose after travel",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(9.0f, 0.0f, 0.0f)));

  expect_true("travel to idle clip state", tree.travel("Idle"));
  expect_true("idle clip pose after travel",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(0.0f, 0.0f, 0.0f)));
}

void test_state_machine_travel_blend_space_state_feeds_base_pose() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);

  tree.addBlendSpacePoint("Locomotion", "idle", 0.0f);
  tree.addBlendSpacePoint("Locomotion", "walk", 1.0f);
  tree.setBlendSpaceScalar("Locomotion", 0.5f);
  expect_true("register locomotion blend space state",
              tree.setStateBlendSpace("Locomotion", "Locomotion"));
  expect_true("activate tree", tree.setActive(true));
  expect_true("travel to locomotion state", tree.travel("Locomotion"));
  expect_true("current state is locomotion",
              tree.getCurrentStateName() == "Locomotion");

  expect_true("blend space midpoint after travel",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));
}

void test_player_loop_wraps_blend_space_sample_time() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Linear,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));
  player.setClipGuid("idle", idle_guid);
  player.injectClipData(idle_guid, idle);

  tree.addBlendSpacePoint("Locomotion", "idle", 0.0f);
  tree.setBlendSpaceScalar("Locomotion", 0.0f);
  expect_true("register locomotion blend space state",
              tree.setStateBlendSpace("Locomotion", "Locomotion"));
  expect_true("activate tree", tree.setActive(true));
  expect_true("start locomotion", tree.start("Locomotion"));

  tree.advance(1.5f);
  expect_true("loop off holds last frame",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(10.0f, 0.0f, 0.0f)));
  expect_true("loop off sample time keeps growing",
              tree.getSampleTime() > 1.0f);

  tree.start("Locomotion");
  player.setLoop(true);
  tree.advance(1.5f);
  expect_true("loop on wraps sample time",
              float_near(tree.getSampleTime(), 0.5f));
  expect_true("loop on samples wrapped pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));
}

void test_state_machine_start_resets_sample_time() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string move_guid = "11111111-1111-1111-1111-111111111111";

  AnimationClipData move;
  move.duration = 1.0f;
  move.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Linear,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("move", move_guid);
  player.injectClipData(move_guid, move);

  expect_true("register move clip state", tree.setStateClip("Move", "move"));
  expect_true("activate tree", tree.setActive(true));
  expect_true("travel to move", tree.travel("Move"));

  tree.setSampleTime(0.5f);
  tree.sampleBoundSkeleton();
  expect_true("midpoint after scrub",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));

  expect_true("start resets time", tree.start("Move"));
  expect_true("sample time zero after start", tree.getSampleTime() == 0.0f);
  expect_true("origin pose after start",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(0.0f, 0.0f, 0.0f)));
}

void test_state_machine_travel_unknown_state_fails() {
  using namespace Blunder;

  AnimationPlayer player;
  AnimationTree tree;
  tree.bindAnimationPlayer(&player);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  player.setClipGuid("idle", idle_guid);
  player.injectClipData(idle_guid, make_test_clip("idle", 1.0f));

  tree.setStateClip("Idle", "idle");
  expect_true("unknown travel fails", !tree.travel("Missing"));
  expect_true("unknown start fails", !tree.start("Missing"));
  expect_true("current state unchanged", tree.getCurrentStateName().empty());
}

void test_oneshot_over_clip_base_samples_interrupt_clip() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string trip_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(8.0f, 0.0f, 0.0f)}, {1.0f, Vec3(8.0f, 0.0f, 0.0f)}}));

  AnimationClipData trip;
  trip.duration = 0.5f;
  trip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(42.0f, 0.0f, 0.0f)}, {0.5f, Vec3(42.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("trip", trip_guid);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(trip_guid, trip);

  expect_true("register walk state", tree.setStateClip("Locomotion", "walk"));
  expect_true("activate tree", tree.setActive(true));
  expect_true("travel to locomotion", tree.travel("Locomotion"));
  expect_true("locomotion base pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(8.0f, 0.0f, 0.0f)));

  expect_true("request one-shot trip", tree.requestOneShot("trip"));
  expect_true("one-shot active", tree.isOneShotActive());
  expect_true("trip pose while one-shot active",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(42.0f, 0.0f, 0.0f)));
  expect_true("state unchanged during one-shot",
              tree.getCurrentStateName() == "Locomotion");
}

void test_oneshot_returns_to_base_after_clip_finishes() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string trip_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(8.0f, 0.0f, 0.0f)}, {1.0f, Vec3(8.0f, 0.0f, 0.0f)}}));

  AnimationClipData trip;
  trip.duration = 0.5f;
  trip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(42.0f, 0.0f, 0.0f)}, {0.5f, Vec3(42.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("trip", trip_guid);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(trip_guid, trip);

  tree.setStateClip("Locomotion", "walk");
  tree.setActive(true);
  tree.travel("Locomotion");
  expect_true("request one-shot", tree.requestOneShot("trip"));

  tree.advance(0.6f);
  expect_true("one-shot finished", !tree.isOneShotActive());
  expect_true("returned to locomotion base",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(8.0f, 0.0f, 0.0f)));
}

void test_oneshot_over_blend_space_state_machine_base() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";
  const eastl::string trip_guid = "33333333-3333-3333-3333-333333333333";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  AnimationClipData trip;
  trip.duration = 0.4f;
  trip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(99.0f, 0.0f, 0.0f)}, {0.4f, Vec3(99.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("trip", trip_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(trip_guid, trip);

  tree.addBlendSpacePoint("Locomotion", "idle", 0.0f);
  tree.addBlendSpacePoint("Locomotion", "walk", 1.0f);
  tree.setBlendSpaceScalar("Locomotion", 0.5f);
  tree.setStateBlendSpace("Locomotion", "Locomotion");
  tree.setActive(true);
  tree.travel("Locomotion");

  expect_true("blend space midpoint base",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));

  expect_true("request one-shot over blend space", tree.requestOneShot("trip"));
  expect_true("trip pose overrides blend space base",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(99.0f, 0.0f, 0.0f)));

  tree.advance(0.5f);
  expect_true("return to blend space base after one-shot",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));
  expect_true("locomotion state preserved", tree.getCurrentStateName() == "Locomotion");
}

void test_oneshot_base_time_advances_during_playback() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string trip_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Linear,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  AnimationClipData trip;
  trip.duration = 0.5f;
  trip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(50.0f, 0.0f, 0.0f)}, {0.5f, Vec3(50.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("trip", trip_guid);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(trip_guid, trip);

  tree.setStateClip("Locomotion", "walk");
  tree.setActive(true);
  tree.travel("Locomotion");
  expect_true("request one-shot", tree.requestOneShot("trip"));

  tree.advance(0.6f);
  expect_true("one-shot finished", !tree.isOneShotActive());
  expect_true("base sample time advanced during one-shot",
              float_near(tree.getSampleTime(), 0.6f));
  expect_true("locomotion pose reflects advanced base time",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(6.0f, 0.0f, 0.0f)));
}

void test_oneshot_request_unknown_clip_fails() {
  using namespace Blunder;

  AnimationPlayer player;
  AnimationTree tree;
  tree.bindAnimationPlayer(&player);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  player.setClipGuid("walk", walk_guid);
  player.injectClipData(walk_guid, make_test_clip("walk", 1.0f));

  tree.setStateClip("Locomotion", "walk");
  expect_true("unknown one-shot fails", !tree.requestOneShot("missing"));
  expect_true("one-shot not active", !tree.isOneShotActive());
}

void test_active_tree_emits_pose_applied_after_advance() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(1.0f, 0.0f, 0.0f)}, {1.0f, Vec3(1.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("walk", walk_guid);
  player.injectClipData(walk_guid, walk);

  int pose_count = 0;
  player.addPoseAppliedListener(
      [](AnimationPlayer&, void* userdata) {
        ++*static_cast<int*>(userdata);
      },
      &pose_count);

  tree.setStateClip("Locomotion", "walk");
  expect_true("activate tree", tree.setActive(true));
  tree.travel("Locomotion");

  pose_count = 0;
  tree.sampleBoundSkeleton();
  expect_true("pose applied after tree sample", pose_count == 1);
}

void test_tree_playback_position_follows_base_clip_clock() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  AnimationClipData walk;
  walk.duration = 2.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Linear,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {2.0f, Vec3(4.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("walk", walk_guid);
  player.injectClipData(walk_guid, walk);

  tree.setStateClip("Locomotion", "walk");
  expect_true("activate tree", tree.setActive(true));
  tree.travel("Locomotion");

  tree.advance(0.75f);
  expect_true("playback position follows base sample time",
              float_near(player.getPlaybackPosition(), 0.75f));
  expect_true("clip length follows base clip",
              float_near(player.getClipLength(), 2.0f));
}

void test_tree_blend_space_dominant_neighbor_clip_length() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 2.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(4.0f, 0.0f, 0.0f)}, {2.0f, Vec3(4.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);

  tree.addBlendSpacePoint("Locomotion", "idle", 0.0f);
  tree.addBlendSpacePoint("Locomotion", "walk", 1.0f);
  tree.setStateBlendSpace("Locomotion", "Locomotion");
  expect_true("activate tree", tree.setActive(true));
  tree.travel("Locomotion");

  tree.setBlendSpaceScalar("Locomotion", 0.25f);
  tree.sampleBoundSkeleton();
  expect_true("dominant idle length at low scalar",
              float_near(player.getClipLength(), 1.0f));

  tree.setBlendSpaceScalar("Locomotion", 0.75f);
  tree.sampleBoundSkeleton();
  expect_true("dominant walk length at high scalar",
              float_near(player.getClipLength(), 2.0f));
}

void test_tree_playback_position_ignores_add2_clock() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  skeleton.setBoneRestLocal(0, BoneTransform{});
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string add2_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData walk;
  walk.duration = 2.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {2.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData add2_clip;
  add2_clip.duration = 5.0f;
  add2_clip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(1.0f, 0.0f, 0.0f)}, {5.0f, Vec3(1.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("turn_add", add2_guid);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(add2_guid, add2_clip);

  tree.setStateClip("Locomotion", "walk");
  expect_true("set add2 clip", tree.setAdd2ClipName("turn_add"));
  tree.setAdd2Weight(1.0f);
  tree.setAdd2Time(3.5f);
  expect_true("activate tree", tree.setActive(true));
  tree.travel("Locomotion");
  tree.setSampleTime(0.5f);
  tree.sampleBoundSkeleton();

  expect_true("playback position is base not add2",
              float_near(player.getPlaybackPosition(), 0.5f));
  expect_true("clip length is base not add2",
              float_near(player.getClipLength(), 2.0f));
}

void test_tree_advance_uses_player_time_scale() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  AnimationClipData walk;
  walk.duration = 10.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {10.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("walk", walk_guid);
  player.injectClipData(walk_guid, walk);
  player.setTimeScale(2.0f);

  tree.setStateClip("Locomotion", "walk");
  expect_true("activate tree", tree.setActive(true));
  tree.travel("Locomotion");

  tree.advance(0.5f);
  expect_true("time scale scales tree advance",
              float_near(player.getPlaybackPosition(), 1.0f));
}

void test_tree_oneshot_dominant_playback_position() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string trip_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData walk;
  walk.duration = 2.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {2.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData trip;
  trip.duration = 0.8f;
  trip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(5.0f, 0.0f, 0.0f)}, {0.8f, Vec3(5.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("trip", trip_guid);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(trip_guid, trip);

  tree.setStateClip("Locomotion", "walk");
  expect_true("activate tree", tree.setActive(true));
  tree.travel("Locomotion");
  tree.setSampleTime(1.2f);
  expect_true("request one-shot", tree.requestOneShot("trip"));

  tree.advance(0.3f);
  expect_true("oneshot dominates playback position",
              float_near(player.getPlaybackPosition(), 0.3f));
  expect_true("oneshot dominates clip length",
              float_near(player.getClipLength(), 0.8f));
}

void test_state_machine_travel_switches_clip_to_blend_space() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";
  const eastl::string pose_guid = "33333333-3333-3333-3333-333333333333";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  AnimationClipData pose;
  pose.duration = 1.0f;
  pose.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(3.0f, 0.0f, 0.0f)}, {1.0f, Vec3(3.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("pose", pose_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(pose_guid, pose);

  tree.setStateClip("Pose", "pose");
  tree.addBlendSpacePoint("Locomotion", "idle", 0.0f);
  tree.addBlendSpacePoint("Locomotion", "walk", 1.0f);
  tree.setBlendSpaceScalar("Locomotion", 1.0f);
  tree.setStateBlendSpace("Locomotion", "Locomotion");

  expect_true("activate tree", tree.setActive(true));
  expect_true("travel to clip state", tree.travel("Pose"));
  expect_true("clip state pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(3.0f, 0.0f, 0.0f)));

  expect_true("travel to blend space state", tree.travel("Locomotion"));
  expect_true("blend space state pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(10.0f, 0.0f, 0.0f)));
}

void test_clip_play_replaces_blend_space_base() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";
  const eastl::string hit_guid = "33333333-3333-3333-3333-333333333333";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));

  AnimationClipData hit;
  hit.duration = 0.5f;
  hit.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(77.0f, 0.0f, 0.0f)}, {0.5f, Vec3(77.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("hit", hit_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(hit_guid, hit);

  tree.addBlendSpacePoint("Locomotion", "idle", 0.0f);
  tree.addBlendSpacePoint("Locomotion", "walk", 1.0f);
  tree.setBlendSpaceScalar("Locomotion", 0.5f);
  tree.setStateBlendSpace("Locomotion", "Locomotion");
  tree.setActive(true);
  tree.travel("Locomotion");
  expect_true("blend space midpoint",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));

  expect_true("clip play hit", tree.clipPlay("hit"));
  expect_true("override set", tree.isClipPlayOverride());
  expect_true("hit pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(77.0f, 0.0f, 0.0f)));
  expect_true("state still locomotion",
              tree.getCurrentStateName() == "Locomotion");
  expect_true("ruler hit", tree.rulerClipName() == "hit");
}

void test_clip_play_restart_hold_and_travel_clear() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string hit_guid = "22222222-2222-2222-2222-222222222222";

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Linear,
      {{0.0f, Vec3(8.0f, 0.0f, 0.0f)}, {1.0f, Vec3(8.0f, 0.0f, 0.0f)}}));

  AnimationClipData hit;
  hit.duration = 0.4f;
  hit.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Linear,
      {{0.0f, Vec3(1.0f, 0.0f, 0.0f)}, {0.4f, Vec3(9.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("hit", hit_guid);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(hit_guid, hit);

  tree.setStateClip("Locomotion", "walk");
  tree.setActive(true);
  tree.travel("Locomotion");
  expect_true("clip play", tree.clipPlay("hit"));
  tree.advance(0.2f);
  expect_true("mid hit time", float_near(tree.getClipPlayTime(), 0.2f, 1e-3f));
  expect_true("restart same name", tree.clipPlay("hit"));
  expect_true("time zero", float_near(tree.getClipPlayTime(), 0.0f));
  expect_true("origin key",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(1.0f, 0.0f, 0.0f)));

  tree.advance(1.0f);
  expect_true("still override", tree.isClipPlayOverride());
  expect_true("hold last key",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(9.0f, 0.0f, 0.0f)));

  expect_true("travel clears", tree.travel("Locomotion"));
  expect_true("override cleared", !tree.isClipPlayOverride());
  expect_true("walk pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(8.0f, 0.0f, 0.0f)));

  expect_true("clip play for start", tree.clipPlay("hit"));
  expect_true("start clears", tree.start("Locomotion"));
  expect_true("start override cleared", !tree.isClipPlayOverride());
}

void test_clip_play_suspends_auto_transition() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";
  const eastl::string hit_guid = "33333333-3333-3333-3333-333333333333";

  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));
  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));
  AnimationClipData hit;
  hit.duration = 1.0f;
  hit.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(77.0f, 0.0f, 0.0f)}, {1.0f, Vec3(77.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("hit", hit_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(hit_guid, hit);

  tree.setStateClip("Idle", "idle");
  tree.setStateClip("Walk", "walk");
  tree.setActive(true);
  tree.start("Idle");

  StateMachineTransition edge;
  edge.from_state = "Idle";
  edge.to_state = "Walk";
  edge.source = TransitionConditionSource::TreeParam;
  edge.param_name = "goWalk";
  edge.is_bool_predicate = true;
  edge.bool_operand = true;
  expect_true("add edge", tree.addTransition(edge));
  tree.setTreeParamBool("goWalk", true);

  expect_true("clip play", tree.clipPlay("hit"));
  tree.advance(0.016f);
  expect_true("state still idle", tree.getCurrentStateName() == "Idle");
  expect_true("hit pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(77.0f, 0.0f, 0.0f)));
}

void test_clip_play_fire_add2_and_failures() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  skeleton.setBoneRestLocal(0, BoneTransform{});
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string hit_guid = "22222222-2222-2222-2222-222222222222";
  const eastl::string fire_guid = "33333333-3333-3333-3333-333333333333";
  const eastl::string add2_guid = "44444444-4444-4444-4444-444444444444";

  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(8.0f, 0.0f, 0.0f)}, {1.0f, Vec3(8.0f, 0.0f, 0.0f)}}));
  AnimationClipData hit;
  hit.duration = 1.0f;
  hit.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(40.0f, 0.0f, 0.0f)}, {1.0f, Vec3(40.0f, 0.0f, 0.0f)}}));
  AnimationClipData fire;
  fire.duration = 0.3f;
  fire.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(99.0f, 0.0f, 0.0f)}, {0.3f, Vec3(99.0f, 0.0f, 0.0f)}}));
  AnimationClipData add2;
  add2.duration = 1.0f;
  add2.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(2.0f, 0.0f, 0.0f)}, {1.0f, Vec3(2.0f, 0.0f, 0.0f)}}));

  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("hit", hit_guid);
  player.setClipGuid("react", fire_guid);
  player.setClipGuid("turn_add", add2_guid);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(hit_guid, hit);
  player.injectClipData(fire_guid, fire);
  player.injectClipData(add2_guid, add2);

  tree.setStateClip("Locomotion", "walk");
  tree.setAdd2ClipName("turn_add");
  tree.setAdd2Weight(0.5f);
  tree.setActive(true);
  tree.travel("Locomotion");

  expect_true("clip play", tree.clipPlay("hit"));
  expect_true("hit plus add2",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(41.0f, 0.0f, 0.0f)));

  expect_true("fire", tree.requestOneShot("react"));
  expect_true("fire pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(100.0f, 0.0f, 0.0f)));
  expect_true("override remains", tree.isClipPlayOverride());
  const float time_during_fire = tree.getClipPlayTime();
  tree.advance(0.4f);
  expect_true("fire ended", !tree.isOneShotActive());
  expect_true("back to hit override", tree.isClipPlayOverride());
  expect_true("clock advanced during fire",
              tree.getClipPlayTime() > time_during_fire);

  expect_true("empty fails", !tree.clipPlay(""));
  expect_true("missing fails", !tree.clipPlay("missing"));
  expect_true("override still hit", tree.getClipPlayClipName() == "hit");

  tree.setActive(false);
  expect_true("inactive fails", !tree.clipPlay("walk"));
  expect_true("inactive no mutate name", tree.getClipPlayClipName() == "hit");
}

Blunder::Skeleton makeTwoBoneSkeleton() {
  Blunder::Skeleton skeleton;
  skeleton.addBone("Hips", -1);
  skeleton.addBone("Spine", 0);
  return skeleton;
}

void test_blend2_lerps_clips_and_clears_other_bases() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";
  AnimationClipData idle;
  idle.duration = 1.0f;
  idle.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));
  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(10.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));
  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  player.injectClipData(idle_guid, idle);
  player.injectClipData(walk_guid, walk);

  expect_true("missing blend2 clip fails",
              !tree.setBlend2Clips("Pose", "idle", "missing"));
  expect_true("blend2 clips", tree.setBlend2Clips("Pose", "idle", "walk"));
  expect_true("blend space point",
              tree.addBlendSpacePoint("Locomotion", "idle", 0.0f));
  expect_true("blend space base", tree.setBaseBlendSpaceNode("Locomotion"));
  expect_true("blend2 base", tree.setBaseBlend2Node("Pose"));
  expect_true("blend2 clears 1d base", tree.getBaseBlendSpaceNode().empty());
  expect_true("blend2 is base", tree.getBaseBlend2Node() == "Pose");

  tree.setBlend2Amount("Pose", 0.5f);
  expect_true("activate", tree.setActive(true));
  expect_true("blend2 midpoint",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));

  tree.setBlend2Amount("Pose", 2.0f);
  expect_true("amount clamps high", float_near(tree.getBlend2Amount("Pose"), 1.0f));
  expect_true("amount 1 is clip b",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(10.0f, 0.0f, 0.0f)));
  tree.setBlend2Amount("Pose", -3.0f);
  expect_true("amount clamps low", float_near(tree.getBlend2Amount("Pose"), 0.0f));
  expect_true("amount 0 is clip a",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(0.0f, 0.0f, 0.0f)));

  expect_true("state blend2", tree.setStateBlend2("Overlay", "Pose"));
  tree.setBlend2Amount("Pose", 0.5f);
  expect_true("travel blend2 state", tree.travel("Overlay"));
  expect_true("state pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));
  expect_true("clip a name", tree.getBlend2ClipA("Pose") == "idle");
  expect_true("clip b name", tree.getBlend2ClipB("Pose") == "walk");
}

void test_blend2_bone_filter_keeps_other_bones_on_clip_a() {
  using namespace Blunder;

  Skeleton skeleton = makeTwoBoneSkeleton();
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string a_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string b_guid = "22222222-2222-2222-2222-222222222222";
  AnimationClipData clip_a;
  clip_a.duration = 1.0f;
  clip_a.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(1.0f, 0.0f, 0.0f)}, {1.0f, Vec3(1.0f, 0.0f, 0.0f)}}));
  clip_a.tracks.push_back(makeTranslationTrack(
      "Spine", AnimationInterpolation::Constant,
      {{0.0f, Vec3(2.0f, 0.0f, 0.0f)}, {1.0f, Vec3(2.0f, 0.0f, 0.0f)}}));
  AnimationClipData clip_b;
  clip_b.duration = 1.0f;
  clip_b.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(11.0f, 0.0f, 0.0f)}, {1.0f, Vec3(11.0f, 0.0f, 0.0f)}}));
  clip_b.tracks.push_back(makeTranslationTrack(
      "Spine", AnimationInterpolation::Constant,
      {{0.0f, Vec3(8.0f, 0.0f, 0.0f)}, {1.0f, Vec3(8.0f, 0.0f, 0.0f)}}));
  player.setClipGuid("a", a_guid);
  player.setClipGuid("b", b_guid);
  player.injectClipData(a_guid, clip_a);
  player.injectClipData(b_guid, clip_b);

  expect_true("clips", tree.setBlend2Clips("Upper", "a", "b"));
  expect_true("base", tree.setBaseBlend2Node("Upper"));
  tree.setBlend2Amount("Upper", 1.0f);
  expect_true("empty filter bone fails", !tree.addBlend2BoneFilterBone("Upper", ""));
  expect_true("add spine", tree.addBlend2BoneFilterBone("Upper", "Spine"));
  tree.setBlend2BoneFilterEnabled("Upper", true);
  expect_true("filter on", tree.getBlend2BoneFilterEnabled("Upper"));
  expect_true("contains spine", tree.blend2BoneFilterContains("Upper", "Spine"));
  expect_true("activate", tree.setActive(true));
  expect_true("hips stay on clip a",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(1.0f, 0.0f, 0.0f)));
  expect_true("spine takes clip b",
              vec3_near(skeleton.getBonePoseLocal(1).translation,
                        Vec3(8.0f, 0.0f, 0.0f)));

  tree.clearBlend2BoneFilter("Upper");
  expect_true("cleared", !tree.blend2BoneFilterContains("Upper", "Spine"));
  tree.sampleBoundSkeleton();
  expect_true("enabled empty filter blocks blend",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(1.0f, 0.0f, 0.0f)));
  expect_true("spine also stays on a",
              vec3_near(skeleton.getBonePoseLocal(1).translation,
                        Vec3(2.0f, 0.0f, 0.0f)));

  tree.setBlend2BoneFilterEnabled("Upper", false);
  tree.sampleBoundSkeleton();
  expect_true("filter off blends hips",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(11.0f, 0.0f, 0.0f)));
}

void test_add2_bone_filter_skips_unlisted_bones() {
  using namespace Blunder;

  Skeleton skeleton = makeTwoBoneSkeleton();
  skeleton.setBoneRestLocal(0, BoneTransform{});
  skeleton.setBoneRestLocal(1, BoneTransform{});
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string base_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string add_guid = "22222222-2222-2222-2222-222222222222";
  AnimationClipData base_clip;
  base_clip.duration = 1.0f;
  base_clip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(4.0f, 0.0f, 0.0f)}, {1.0f, Vec3(4.0f, 0.0f, 0.0f)}}));
  base_clip.tracks.push_back(makeTranslationTrack(
      "Spine", AnimationInterpolation::Constant,
      {{0.0f, Vec3(4.0f, 0.0f, 0.0f)}, {1.0f, Vec3(4.0f, 0.0f, 0.0f)}}));
  AnimationClipData add_clip;
  add_clip.duration = 1.0f;
  add_clip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(2.0f, 0.0f, 0.0f)}, {1.0f, Vec3(2.0f, 0.0f, 0.0f)}}));
  add_clip.tracks.push_back(makeTranslationTrack(
      "Spine", AnimationInterpolation::Constant,
      {{0.0f, Vec3(2.0f, 0.0f, 0.0f)}, {1.0f, Vec3(2.0f, 0.0f, 0.0f)}}));
  player.setClipGuid("base", base_guid);
  player.setClipGuid("turn_add", add_guid);
  player.injectClipData(base_guid, base_clip);
  player.injectClipData(add_guid, add_clip);

  expect_true("base", tree.setSampleClipName("base"));
  expect_true("add2", tree.setAdd2ClipName("turn_add"));
  tree.setAdd2Weight(1.0f);
  expect_true("empty bone fails", !tree.addAdd2BoneFilterBone(""));
  expect_true("hips filter", tree.addAdd2BoneFilterBone("Hips"));
  tree.setAdd2BoneFilterEnabled(true);
  expect_true("contains hips", tree.add2BoneFilterContains("Hips"));
  expect_true("activate", tree.setActive(true));
  expect_true("filtered hips additive",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(6.0f, 0.0f, 0.0f)));
  expect_true("unlisted spine unchanged",
              vec3_near(skeleton.getBonePoseLocal(1).translation,
                        Vec3(4.0f, 0.0f, 0.0f)));

  expect_true("remove hips", tree.removeAdd2BoneFilterBone("Hips"));
  tree.sampleBoundSkeleton();
  expect_true("empty allow-list skips hips",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(4.0f, 0.0f, 0.0f)));
  tree.setAdd2BoneFilterEnabled(false);
  tree.sampleBoundSkeleton();
  expect_true("filter off adds spine",
              vec3_near(skeleton.getBonePoseLocal(1).translation,
                        Vec3(6.0f, 0.0f, 0.0f)));
}

void test_time_seek_replaces_advance_and_samples_pose() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string guid = "11111111-1111-1111-1111-111111111111";
  AnimationClipData clip;
  clip.duration = 1.0f;
  clip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Linear,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));
  player.setClipGuid("walk", guid);
  player.injectClipData(guid, clip);

  expect_true("base", tree.setSampleClipName("walk"));
  expect_true("idle request", float_near(tree.getTimeSeekRequest(), -1.0f));
  tree.setTimeSeekRequest(-4.0f);
  expect_true("negative stays idle", float_near(tree.getTimeSeekRequest(), -1.0f));
  tree.setTimeSeekRequest(0.5f);
  expect_true("pending while inactive", float_near(tree.getTimeSeekRequest(), 0.5f));
  tree.advance(0.2f);
  expect_true("seek consumed", float_near(tree.getTimeSeekRequest(), -1.0f));
  expect_true("seek replaces delta", float_near(tree.getSampleTime(), 0.5f));
  expect_true("activate at seek", tree.setActive(true));
  expect_true("pose at seek",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));

  tree.setTimeSeekRequest(1.0f);
  tree.sampleBoundSkeleton();
  expect_true("sample consumes seek", float_near(tree.getTimeSeekRequest(), -1.0f));
  expect_true("sample time at end", float_near(tree.getSampleTime(), 1.0f));
  expect_true("end pose",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(10.0f, 0.0f, 0.0f)));
  tree.advance(0.25f);
  expect_true("later advance continues", float_near(tree.getSampleTime(), 1.25f));
}

void test_time_seek_survives_incidental_pose_refresh() {
  using namespace Blunder;

  Skeleton skeleton = makeSingleBoneSkeleton("Hips");
  AnimationPlayer player;
  AnimationTree tree;
  player.bindSamplingSkeleton(&skeleton);
  tree.bindAnimationPlayer(&player);
  tree.bindSamplingSkeleton(&skeleton);

  const eastl::string walk_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string hit_guid = "22222222-2222-2222-2222-222222222222";
  AnimationClipData walk;
  walk.duration = 1.0f;
  walk.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Linear,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(10.0f, 0.0f, 0.0f)}}));
  AnimationClipData hit;
  hit.duration = 0.5f;
  hit.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(50.0f, 0.0f, 0.0f)}, {0.5f, Vec3(50.0f, 0.0f, 0.0f)}}));
  player.setClipGuid("walk", walk_guid);
  player.setClipGuid("hit", hit_guid);
  player.injectClipData(walk_guid, walk);
  player.injectClipData(hit_guid, hit);

  expect_true("idle state", tree.setStateClip("Idle", "walk"));
  expect_true("locomotion state", tree.setStateClip("Locomotion", "walk"));
  expect_true("activate", tree.setActive(true));
  expect_true("start idle", tree.start("Idle"));

  tree.setSampleTime(0.0f);
  tree.setTimeSeekRequest(0.5f);
  tree.seekRuler(0.2f);
  expect_true("ruler keeps written time", float_near(tree.getSampleTime(), 0.2f));
  expect_true("seek pending after ruler",
              float_near(tree.getTimeSeekRequest(), 0.5f));
  expect_true("ruler pose at written time",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(2.0f, 0.0f, 0.0f)));
  tree.sampleBoundSkeleton();
  expect_true("sample consumes after ruler",
              float_near(tree.getTimeSeekRequest(), -1.0f));
  expect_true("sample applies pending seek",
              float_near(tree.getSampleTime(), 0.5f));
  expect_true("pose at pending seek",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(5.0f, 0.0f, 0.0f)));

  tree.setTimeSeekRequest(0.4f);
  expect_true("oneshot", tree.requestOneShot("hit"));
  expect_true("oneshot starts at zero", float_near(tree.rulerPosition(), 0.0f));
  expect_true("seek pending after oneshot",
              float_near(tree.getTimeSeekRequest(), 0.4f));
  expect_true("oneshot pose at start",
              vec3_near(skeleton.getBonePoseLocal(0).translation,
                        Vec3(50.0f, 0.0f, 0.0f)));
  tree.sampleBoundSkeleton();
  expect_true("sample consumes onto oneshot",
              float_near(tree.getTimeSeekRequest(), -1.0f));
  expect_true("oneshot clock at seek", float_near(tree.rulerPosition(), 0.4f));
  tree.clearOneShot();

  tree.setTimeSeekRequest(0.3f);
  expect_true("clip play", tree.clipPlay("hit"));
  expect_true("clip play starts at zero",
              float_near(tree.getClipPlayTime(), 0.0f));
  expect_true("seek pending after clip play",
              float_near(tree.getTimeSeekRequest(), 0.3f));
  tree.sampleBoundSkeleton();
  expect_true("sample consumes onto clip play",
              float_near(tree.getTimeSeekRequest(), -1.0f));
  expect_true("clip play clock at seek",
              float_near(tree.getClipPlayTime(), 0.3f));
  tree.clearClipPlay();

  tree.setSampleTime(0.8f);
  tree.setTimeSeekRequest(0.5f);
  expect_true("travel keeps clock", tree.travel("Locomotion"));
  expect_true("travel does not apply seek",
              float_near(tree.getSampleTime(), 0.8f));
  expect_true("seek pending after travel",
              float_near(tree.getTimeSeekRequest(), 0.5f));

  expect_true("start locomotion", tree.start("Locomotion"));
  expect_true("start resets to zero", float_near(tree.getSampleTime(), 0.0f));
  expect_true("seek pending after start",
              float_near(tree.getTimeSeekRequest(), 0.5f));
  tree.advance(0.1f);
  expect_true("advance applies seek not delta",
              float_near(tree.getSampleTime(), 0.5f));
  expect_true("seek consumed by advance",
              float_near(tree.getTimeSeekRequest(), -1.0f));
}

struct TimeSeekMessageSpy {
  std::vector<Blunder::MessageId> ids;
};

void time_seek_message_hook(void* peer, Blunder::MessageId id,
                            const Blunder::MessageArg* args, int argc) {
  (void)args;
  (void)argc;
  static_cast<TimeSeekMessageSpy*>(peer)->ids.push_back(id);
}

void test_time_seek_explicit_elapse_dispatches_method_keys() {
  using namespace Blunder;

  ObjectDB::clear();
  MessageDispatch::clear();
  const ObjectId id = ObjectDB::create();
  Object* object = ObjectDB::get(id);
  expect_true("object", object != nullptr);
  if (object == nullptr) {
    return;
  }
  object->ensureSkeleton()->addBone("Hips", -1);
  AnimationPlayer* player = object->ensureAnimationPlayer();
  AnimationTree* tree = object->ensureAnimationTree();

  AnimationClipData clip;
  clip.duration = 1.0f;
  clip.tracks.push_back(makeTranslationTrack(
      "Hips", AnimationInterpolation::Constant,
      {{0.0f, Vec3(0.0f, 0.0f, 0.0f)}, {1.0f, Vec3(0.0f, 0.0f, 0.0f)}}));
  AnimationMethodKey early;
  early.name = "Early";
  early.time = 0.25f;
  AnimationMethodKey late;
  late.name = "Late";
  late.time = 0.75f;
  clip.method_keys.push_back(early);
  clip.method_keys.push_back(late);

  const eastl::string guid = "11111111-1111-1111-1111-111111111111";
  player->setClipGuid("walk", guid);
  player->injectClipData(guid, clip);
  expect_true("base", tree->setSampleClipName("walk"));
  expect_true("active", tree->setActive(true));

  const MessageId early_id = MessageDispatch::registerName("Early");
  const MessageId late_id = MessageDispatch::registerName("Late");
  TimeSeekMessageSpy spy;
  MessageDispatch::setHook(time_seek_message_hook);
  const BehaviourId behaviour_id = object->addBehaviour("Spy");
  object->setBehaviourScriptPeer(behaviour_id, &spy);

  tree->setTimeSeekExplicitElapse(false);
  tree->setSampleTime(0.0f);
  tree->setTimeSeekRequest(1.0f);
  tree->advance(0.1f);
  expect_true("seek without elapse", float_near(tree->getSampleTime(), 1.0f));
  expect_true("no keys without elapse", spy.ids.empty());

  spy.ids.clear();
  tree->setTimeSeekExplicitElapse(true);
  tree->setSampleTime(0.0f);
  tree->setTimeSeekRequest(1.0f);
  tree->advance(0.1f);
  expect_true("two keys", spy.ids.size() == 2);
  expect_true("early key", spy.ids.size() == 2 && spy.ids[0] == early_id);
  expect_true("late key", spy.ids.size() == 2 && spy.ids[1] == late_id);

  ObjectDB::clear();
  MessageDispatch::clear();
}

void test_classdb_blend2_amount_and_time_seek() {
  using namespace Blunder;

  ClassDB::initialize();
  AnimationPlayer player;
  AnimationTree tree;
  tree.bindAnimationPlayer(&player);
  const eastl::string idle_guid = "11111111-1111-1111-1111-111111111111";
  const eastl::string walk_guid = "22222222-2222-2222-2222-222222222222";
  player.setClipGuid("idle", idle_guid);
  player.setClipGuid("walk", walk_guid);
  expect_true("clips", tree.setBlend2Clips("Pose", "idle", "walk"));

  MethodBind* amount_method =
      ClassDB::getMethod("AnimationTree", "set_blend2_amount");
  expect_true("set_blend2_amount registered", amount_method != nullptr);
  if (amount_method != nullptr) {
    Variant node_arg(eastl::string("Pose"));
    Variant amount_arg(0.25f);
    const void* args[] = {&node_arg, &amount_arg};
    Variant ret;
    amount_method->ptrcall(&tree, args, &ret);
    expect_true("amount method ok", ret.asBool());
    expect_true("amount applied", float_near(tree.getBlend2Amount("Pose"), 0.25f));
  }

  expect_true("set time seek",
              ClassDB::setProperty(&tree, "AnimationTree", "time_seek_request",
                                   Variant(0.4f)));
  Variant request;
  expect_true("get time seek",
              ClassDB::getProperty(&tree, "AnimationTree", "time_seek_request",
                                   request));
  expect_true("request stored", float_near(request.asFloat(), 0.4f));
  expect_true(
      "set explicit elapse",
      ClassDB::setProperty(&tree, "AnimationTree", "time_seek_explicit_elapse",
                           Variant(true)));
  expect_true("explicit elapse", tree.getTimeSeekExplicitElapse());
}

void test_clip_play_not_exported_in_topology() {
  using namespace Blunder;

  AnimationPlayer player;
  AnimationTree tree;
  tree.bindAnimationPlayer(&player);

  const eastl::string hit_guid = "22222222-2222-2222-2222-222222222222";
  player.setClipGuid("hit", hit_guid);
  player.injectClipData(hit_guid, make_test_clip("hit", 0.5f));
  player.setClipGuid("walk", "11111111-1111-1111-1111-111111111111");
  player.injectClipData("11111111-1111-1111-1111-111111111111",
                        make_test_clip("walk", 1.0f));

  tree.setStateClip("Locomotion", "walk");
  tree.setActive(true);
  tree.travel("Locomotion");
  expect_true("clip play", tree.clipPlay("hit"));

  AnimationTreeTopologyData topology;
  tree.exportTopologyData(topology);
  AnimationTree other;
  other.bindAnimationPlayer(&player);
  expect_true("apply topology", other.applyTopologyData(topology));
  other.setActive(true);
  expect_true("loaded has no override", !other.isClipPlayOverride());
}

}  // namespace

int main() {
  test_object_hosts_animation_tree_with_player_and_skeleton();
  test_tree_resolves_clip_guid_via_player_map();
  test_tree_resolves_clip_data_via_player_map();
  test_object_tree_resolves_through_hosted_player();
  test_classdb_animation_tree_named_api();
  test_active_tree_blocks_player_play_and_two_slot_bone_writes();
  test_inactive_tree_restores_player_two_slot_sampling();
  test_base_then_add2_bind_rest_additive_not_lerp_dual_track();
  test_object_binding_blocks_player_while_tree_active();
  test_blend_space1d_neighbor_lerp_feeds_base_pose();
  test_blend_space1d_clamps_endpoints();
  test_blend_space1d_scalar_by_node_logical_name();
  test_blend_space1d_rotation_uses_slerp();
  test_blend_space1d_base_then_add2_stacks();
  test_state_machine_travel_clip_state_feeds_base_pose();
  test_state_machine_travel_blend_space_state_feeds_base_pose();
  test_player_loop_wraps_blend_space_sample_time();
  test_state_machine_start_resets_sample_time();
  test_state_machine_travel_unknown_state_fails();
  test_state_machine_travel_switches_clip_to_blend_space();
  test_oneshot_over_clip_base_samples_interrupt_clip();
  test_oneshot_returns_to_base_after_clip_finishes();
  test_oneshot_over_blend_space_state_machine_base();
  test_oneshot_base_time_advances_during_playback();
  test_oneshot_request_unknown_clip_fails();
  test_active_tree_emits_pose_applied_after_advance();
  test_tree_playback_position_follows_base_clip_clock();
  test_tree_blend_space_dominant_neighbor_clip_length();
  test_tree_playback_position_ignores_add2_clock();
  test_tree_advance_uses_player_time_scale();
  test_tree_oneshot_dominant_playback_position();
  test_clip_play_replaces_blend_space_base();
  test_clip_play_restart_hold_and_travel_clear();
  test_clip_play_suspends_auto_transition();
  test_clip_play_fire_add2_and_failures();
  test_blend2_lerps_clips_and_clears_other_bases();
  test_blend2_bone_filter_keeps_other_bones_on_clip_a();
  test_add2_bone_filter_skips_unlisted_bones();
  test_time_seek_replaces_advance_and_samples_pose();
  test_time_seek_survives_incidental_pose_refresh();
  test_time_seek_explicit_elapse_dispatches_method_keys();
  test_classdb_blend2_amount_and_time_seek();
  test_clip_play_not_exported_in_topology();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
