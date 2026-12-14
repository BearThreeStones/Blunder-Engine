#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/function/global/engine_host_mode.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/editor_camera.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/leash_apply.h"
#include "runtime/function/scene/playtest_status.h"
#include "runtime/function/scene/leash_debug.h"
#include "runtime/function/scene/leash_rig.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/scene/terrain_speed.h"
#include "runtime/function/scene/walk_drive.h"
#include "runtime/core/object/object.h"
#include "runtime/core/reflection/engine_c_abi.h"
#include "runtime/platform/input/gameplay_input.h"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdio>
#include <string>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_near(const char* label, float actual, float expected, float eps = 1e-3f) {
  if (std::fabs(actual - expected) > eps) {
    std::fprintf(stderr, "FAIL %s (got %f want %f)\n", label, actual, expected);
    ++g_failures;
  }
}

Blunder::LeashMove ropeMove(float kid_walk = 3.0f, float pull_cap = 4.0f) {
  Blunder::LeashMove move{};
  move.kid_walk = kid_walk;
  move.pull_start = 4.4f;
  move.pull_full = 5.5f;
  move.pull_cap = pull_cap;
  move.spring_power = 0.2f;
  move.yank_fall = 5.5f;
  move.catch_up_distance = 2.5f;
  move.catch_up_ramp = 0.5f;
  return move;
}

void submitScriptDrive(float cap, int pose) {
  Blunder::WalkDrive drive{};
  drive.active = true;
  drive.dog_cap = cap;
  drive.accel = 4.8f;
  drive.turn_angle = 1.2f;
  drive.turn_full = 0.75f;
  drive.walk_match = 0.85f;
  drive.run_factor = 3.85f / 5.5f;
  drive.move_gate = 0.2f;
  drive.leash_max = 6.0f;
  drive.sag_gone = 5.1f;
  drive.spring_power = 0.2f;
  drive.kid_walk = 3.0f;
  drive.pull_start = 4.4f;
  drive.pull_full = 5.5f;
  drive.kid_pull_cap = 4.0f;
  drive.yank_fall = 5.5f;
  drive.catch_up_distance = 2.5f;
  drive.catch_up_ramp = 0.5f;
  drive.camera_close = 0.4f;
  drive.camera_far = 1.2f;
  drive.camera_zoom_near = 2.0f;
  drive.camera_leash_max = 6.0f;
  drive.pose = pose;
  Blunder::setWalkDrive(drive);
}

}  // namespace

int main() {
  using namespace Blunder;

  {
    PlaytestNumbers numbers{};
    numbers.terrain = "Ice";
    numbers.dog_speed = 5.4f;
    numbers.kid_speed = 0.0f;
    numbers.has_leash = true;
    numbers.leash_len = 5.8f;
    numbers.leash_max = 6.0f;
    numbers.stamina = 3.2f;
    numbers.pull = 1.0f;
    numbers.dragging = true;
    numbers.pivots = 2;
    numbers.has_cam = true;
    numbers.cam_mode = "pan";
    numbers.dof = true;
    numbers.magnet = false;
    const eastl::string line = formatPlaytestStatus(numbers);
    expect_true("playtest status ice drag",
                line == "Ice d5.4 k0.0 L5.8/6 s3.2 drag p2 | pan dof1 mag0");
    setPlaytestNote("fsm CatchingUp loco 0 msg none");
    expect_true("playtest note",
                std::string(playtestNote()) == "fsm CatchingUp loco 0 msg none");
  }

  {
    eastl::vector<Vec3> straight;
    straight.push_back(Vec3(0.0f, 0.0f, 0.0f));
    straight.push_back(Vec3(4.0f, 0.0f, 0.0f));
    expect_near("straight path", leashPolylineLength(straight), 4.0f);
  }

  {
    LeashComponent leash{};
    leash.max_length = 20.0f;
    const Vec3 handler(0.0f, 0.0f, 0.0f);
    eastl::vector<LeashPivotSample> pivots;
    LeashPivotSample pole{};
    pole.id = 7;
    pole.position = Vec3(1.0f, 1.0f, 0.0f);
    pivots.push_back(pole);

    stepLeashWrap(leash, handler, Vec3(2.0f, 0.0f, 0.0f), pivots);
    expect_true("start two points", leash.points.size() == 2);

    stepLeashWrap(leash, handler, Vec3(2.0f, 2.0f, 0.0f), pivots);
    stepLeashWrap(leash, handler, Vec3(0.0f, 2.0f, 0.0f), pivots);
    expect_true("wrap inserts pivot", leash.points.size() == 3);
    expect_true("snapped pivot id",
                leash.snapped.size() == 2 && leash.snapped[1] == 7);
    expect_true("wrap path longer than chord",
                leash.path_length > glm::length(Vec3(0.0f, 2.0f, 0.0f) - handler) + 0.2f);

    stepLeashWrap(leash, handler, Vec3(2.0f, 0.0f, 0.0f), pivots);
    expect_true("unwrap restores two points", leash.points.size() == 2);
  }

  {
    LeashComponent leash{};
    leash.max_length = 6.0f;
    leash.stamina = kLeashStaminaMax;
    const Vec3 handler(0.0f, 0.0f, 0.0f);
    eastl::vector<LeashPivotSample> none;
    stepLeashWrap(leash, handler, Vec3(10.0f, 0.0f, 0.0f), none);
    const LeashForces held =
        stepLeashForces(leash, handler, Vec3(10.0f, 0.0f, 0.0f), Vec3(0.0f), 1.0f / 60.0f,
                        ropeMove());
    expect_true("still dog is not dragged", glm::length(held.dog_delta) < 1e-4f);

    const LeashForces sprung = stepLeashForces(
        leash, handler, Vec3(10.0f, 0.0f, 0.0f), Vec3(0.2f, 0.0f, 0.0f), 1.0f / 60.0f,
        ropeMove());
    expect_near("spring back power 0.2", sprung.dog_delta.x, -0.9f, 0.05f);
    expect_true("spring is not a 4m drag", sprung.dog_delta.x > -2.0f);
  }

  {
    LeashComponent leash{};
    leash.max_length = 6.0f;
    leash.stamina = kLeashStaminaMax;
    const Vec3 handler(0.0f, 0.0f, 0.0f);
    eastl::vector<LeashPivotSample> none;
    stepLeashWrap(leash, handler, Vec3(5.4f, 0.0f, 0.0f), none);
    const LeashForces pull = stepLeashForces(leash, handler, Vec3(5.4f, 0.0f, 0.0f),
                                             Vec3(0.0f, 0.0f, 0.0f), 0.25f, ropeMove());
    expect_true("taut starts pull factor", leash.pull_factor > 0.5f);
    expect_true("stamina still up so not drag", !leash.dragging);
    (void)pull;

    const Vec3 dog_motion(1.0f, 0.0f, 0.0f);
    leash.prev_dog = Vec3(5.4f, 0.0f, 0.0f);
    const LeashForces yanked =
        stepLeashForces(leash, handler, Vec3(6.4f, 0.0f, 0.0f), dog_motion, 0.25f,
                        ropeMove());
    expect_true("moving dog pulls handler +x", yanked.handler_delta.x > 0.05f);
  }

  {
    LeashComponent leash{};
    leash.max_length = 6.0f;
    const Vec3 handler(0.0f, 0.0f, 0.0f);
    const Vec3 dog(5.0f, 0.0f, 0.0f);
    eastl::vector<LeashPivotSample> none;
    stepLeashWrap(leash, handler, dog, none);
    const LeashForces catch_up =
        stepLeashForces(leash, handler, dog, Vec3(0.0f), 0.25f, ropeMove());
    expect_true("slack kid walks toward dog", catch_up.handler_delta.x > 0.2f);
    expect_true("catch-up does not yank dog", glm::length(catch_up.dog_delta) < 1e-4f);

    const LeashForces close = stepLeashForces(leash, Vec3(2.3f, 0.0f, 0.0f),
                                              dog, Vec3(0.0f), 0.25f, ropeMove());
    expect_true("inside catch-up range kid slows",
                close.handler_delta.x < catch_up.handler_delta.x);

    const LeashForces snow = stepLeashForces(leash, handler, dog, Vec3(0.0f), 0.25f,
                                             ropeMove(2.0f, 1.5f));
    const LeashForces ice = stepLeashForces(leash, handler, dog, Vec3(0.0f), 0.25f,
                                            ropeMove(0.0f, 8.0f));
    expect_true("snow catch-up slower than ground",
                snow.handler_delta.x > 0.1f &&
                    snow.handler_delta.x < catch_up.handler_delta.x);
    expect_true("ice catch-up does not self-walk",
                std::fabs(ice.handler_delta.x) < 1e-4f);

    LeashMove pulled = ropeMove(0.0f, 8.0f);
    pulled.slide_cap = 8.0f;
    pulled.pull_back_past = 6.0f;
    LeashComponent stretched{};
    stretched.max_length = 6.0f;
    eastl::vector<LeashPivotSample> none_ice;
    stepLeashWrap(stretched, handler, Vec3(7.0f, 0.0f, 0.0f), none_ice);
    const LeashForces back = stepLeashForces(
        stretched, handler, Vec3(7.0f, 0.0f, 0.0f), Vec3(0.0f), 1.0f, pulled);
    expect_near("ice pulls the kid back past 6 m", back.handler_delta.x, 1.0f, 0.05f);

    LeashMove sliding = ropeMove(40.0f, 8.0f);
    sliding.slide_cap = 8.0f;
    LeashComponent fast{};
    fast.max_length = 30.0f;
    stepLeashWrap(fast, handler, Vec3(20.0f, 0.0f, 0.0f), none_ice);
    const LeashForces capped = stepLeashForces(
        fast, handler, Vec3(20.0f, 0.0f, 0.0f), Vec3(0.0f), 1.0f, sliding);
    expect_near("ice slide cap is 8", capped.handler_delta.x, 8.0f, 0.05f);
  }

  {
    LeashComponent leash{};
    leash.max_length = 6.0f;
    leash.stamina = 0.0f;
    const Vec3 handler(0.0f, 0.0f, 0.0f);
    eastl::vector<LeashPivotSample> none;
    stepLeashWrap(leash, handler, Vec3(8.0f, 0.0f, 0.0f), none);
    const LeashForces standing =
        stepLeashForces(leash, handler, Vec3(8.0f, 0.0f, 0.0f), Vec3(0.0f), 1.0f / 60.0f,
                        ropeMove());
    expect_true("empty stamina does not drag", !leash.dragging);
    expect_true("standing past max does not snap the kid",
                glm::length(standing.handler_delta) < 1.0f);
    (void)standing;

    LeashComponent yanked{};
    yanked.max_length = 6.0f;
    stepLeashWrap(yanked, handler, Vec3(8.0f, 0.0f, 0.0f), none);
    const float dt = 1.0f / 60.0f;
    const LeashForces drag = stepLeashForces(
        yanked, handler, Vec3(8.0f, 0.0f, 0.0f), Vec3(0.2f, 0.0f, 0.0f), dt, ropeMove());
    expect_true("yank fall marks the kid down", yanked.fallen);
    expect_true("fallen kid is dragged", yanked.dragging);
    expect_true("drag moves the kid", drag.handler_delta.x > 0.02f);
    expect_true("drag does not teleport the overshoot", drag.handler_delta.x < 0.5f);
    expect_true("dog is sprung, not snapped the whole overshoot",
                drag.dog_delta.x < -0.4f && drag.dog_delta.x > -2.0f);

    LeashComponent wrapped{};
    wrapped.max_length = 6.0f;
    wrapped.path_length = 4.9f;
    wrapped.points.push_back(Vec3(0.0f, 0.0f, 0.0f));
    wrapped.points.push_back(Vec3(2.0f, 1.0f, 0.0f));
    wrapped.points.push_back(Vec3(4.0f, 0.0f, 0.0f));
    wrapped.snapped.push_back(k_invalid_entity_id);
    wrapped.snapped.push_back(7u);
    wrapped.snapped.push_back(k_invalid_entity_id);
    const LeashForces yank = stepLeashForces(
        wrapped, Vec3(0.0f, 0.0f, 0.0f), Vec3(4.0f, 0.0f, 0.0f), Vec3(0.0f),
        1.0f / 60.0f, ropeMove());
    expect_true(
        "wrapped under the band does not reel the dog",
        glm::length(Vec2(yank.dog_delta.x, yank.dog_delta.y)) < 0.02f);

    LeashComponent stuck_kid{};
    stuck_kid.max_length = 6.0f;
    stuck_kid.path_length = 4.9f;
    stuck_kid.points.push_back(Vec3(0.0f, 0.0f, 0.0f));
    stuck_kid.points.push_back(Vec3(0.0f, 0.0f, 0.0f));
    stuck_kid.points.push_back(Vec3(4.9f, 0.0f, 0.0f));
    LeashMove snow = ropeMove();
    snow.kid_walk = 2.0f;
    snow.pull_start = 4.95f;
    snow.pull_cap = 1.5f;
    const LeashForces snow_walk = stepLeashForces(
        stuck_kid, Vec3(0.0f, 0.0f, 0.0f), Vec3(4.9f, 0.0f, 0.0f), Vec3(0.2f, 0.0f, 0.0f),
        0.1f, snow);
    expect_true("snow kid still walks when the first segment is tiny",
                snow_walk.handler_delta.x > 0.15f);
  }

  {
    LeashComponent leash{};
    leash.max_length = 6.0f;
    leash.stamina = kLeashStaminaMax;
    eastl::vector<LeashPivotSample> none;
    const Vec3 handler(0.0f, 0.0f, 0.0f);
    stepLeashWrap(leash, handler, Vec3(5.5f, 0.0f, 0.0f), none);
    const float before = leash.stamina;
    stepLeashForces(leash, handler, Vec3(5.5f, 0.0f, 0.0f), Vec3(0.0f), 1.0f, ropeMove());
    expect_true("taut drains stamina", leash.stamina < before);
    leash.points.front() = handler;
    leash.points.back() = Vec3(1.0f, 0.0f, 0.0f);
    leash.path_length = 1.0f;
    leash.leash_limit_reached = false;
    const float drained = leash.stamina;
    stepLeashForces(leash, handler, Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f), 1.0f, ropeMove());
    expect_true("slack recovers stamina", leash.stamina > drained);
  }

  {
    LeashComponent leash{};
    leash.points.push_back(Vec3(0.0f, 0.0f, 0.5f));
    leash.points.push_back(Vec3(2.0f, 0.0f, 0.5f));
    buildLeashVisual(leash);
    expect_true("visual densifies", leash.visual_points.size() > 2);
    DebugDraw::reset();
    submitLeashRibbon(leash);
    expect_true("ribbon queues lines", DebugDraw::commandCount() >= 3u);
    expect_true("ribbon is gameplay overlay", DebugDraw::gameplayOverlayActive());
    DebugDraw::reset();
    LeashComponent sim_only{};
    sim_only.points.push_back(Vec3(0.0f, 0.0f, 0.0f));
    sim_only.points.push_back(Vec3(4.0f, 0.0f, 0.0f));
    submitLeashRibbon(sim_only);
    expect_true("simulation line stays hidden", DebugDraw::commandCount() == 0u);
    DebugDraw::reset();
  }

  {
    LeashComponent slack{};
    slack.max_length = 6.0f;
    slack.points.push_back(Vec3(0.0f, 0.0f, 1.0f));
    slack.points.push_back(Vec3(1.0f, 0.0f, 1.0f));
    slack.prev_handler = Vec3(0.0f, 0.0f, -2.0f);
    buildLeashVisual(slack);
    const Vec3 slack_mid = slack.visual_points[slack.visual_points.size() / 2];
    expect_true("short rope sags", slack_mid.z < 0.7f);

    LeashComponent standing{};
    standing.max_length = 6.0f;
    standing.points.push_back(Vec3(0.0f, 0.0f, 1.0f));
    standing.points.push_back(Vec3(4.5f, 0.0f, 1.0f));
    standing.prev_handler = Vec3(0.0f, 0.0f, 1.0f);
    buildLeashVisual(standing);
    const Vec3 standing_mid = standing.visual_points[standing.visual_points.size() / 2];
    expect_true("4.5 m still sags when the kid is at rope height",
                standing_mid.z < 0.6f);

    LeashComponent taut_visual{};
    taut_visual.max_length = 8.0f;
    taut_visual.sag_gone = 5.1f;
    taut_visual.points.push_back(Vec3(0.0f, 0.0f, 1.0f));
    taut_visual.points.push_back(Vec3(5.1f, 0.0f, 1.0f));
    taut_visual.prev_handler = Vec3(0.0f, 0.0f, -2.0f);
    buildLeashVisual(taut_visual);
    const Vec3 taut_mid = taut_visual.visual_points[taut_visual.visual_points.size() / 2];
    expect_near("5.1 m loses sag", taut_mid.z, 1.0f, 0.05f);
  }

  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
  ObjectDB::clear();
  ClassDB::initialize();

  auto scenes = eastl::make_shared<SceneSystem>();
  g_runtime_global_context.m_scene_system = scenes;
  SceneInstance scene;
  scenes->setActiveInstance(&scene);

  const EntityId dog =
      scene.createEntity("Chocomel", Vec3(2.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                         Vec3(1.0f));
  scene.addGroup(dog, "Chocomel");
  const EntityId handler =
      scene.createEntity("Pinda", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                         Vec3(1.0f));
  scene.addGroup(handler, "Pinda");
  const EntityId pole =
      scene.createEntity("TreePivot", Vec3(1.0f, 1.0f, 0.0f), glm::identity<Quat>(),
                         Vec3(1.0f));
  scene.addGroup(pole, "LeashPivots");
  const EntityId rope =
      scene.createEntity("Leash", Vec3(0.0f, 0.0f, 0.5f), glm::identity<Quat>(),
                         Vec3(1.0f));
  LeashComponent unique{};
  unique.max_length = 20.0f;
  scene.setLeash(rope, unique);

  tickLeashes(scene, 1.0f / 60.0f, false);
  scene.setTransform(dog, Vec3(2.0f, 2.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  tickLeashes(scene, 1.0f / 60.0f, false);
  scene.setTransform(dog, Vec3(0.0f, 2.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  tickLeashes(scene, 1.0f / 60.0f, false);
  const LeashComponent* wrapped = scene.getLeash(rope);
  expect_true("scene wrap around LeashPivots",
              wrapped != nullptr && wrapped->points.size() == 3);

  {
    SceneInstance raised;
    const EntityId raised_dog = raised.createEntity(
        "Chocomel", Vec3(2.0f, 0.0f, 1.8f), glm::identity<Quat>(), Vec3(1.0f));
    raised.addGroup(raised_dog, "Chocomel");
    const EntityId raised_kid = raised.createEntity(
        "Pinda", Vec3(0.0f, 0.0f, 1.8f), glm::identity<Quat>(), Vec3(1.0f));
    raised.addGroup(raised_kid, "Pinda");
    tickLeashes(raised, 1.0f / 60.0f, false);
    const LeashComponent* high = raised.getLeash(raised.findEntityByName("Leash"));
    expect_true(
        "ribbon sits at character height",
        high != nullptr && high->visual_points.size() >= 2 &&
            high->visual_points.front().z > 1.0f &&
            high->visual_points.back().z > 1.0f);
  }

  {
    SceneInstance woods;
    const EntityId tree = woods.createEntity(
        "HLP-leash_point", Vec3(1.0f, 1.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    const EntityId twig = woods.createEntity(
        "LI-birch_tree_002.001", Vec3(2.0f, 1.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    const EntityId rock = woods.createEntity(
        "HLP-leash_point.012", Vec3(3.0f, 1.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    ensureLeashPivots(woods);
    expect_true("HLP-leash_point tagged", woods.isInGroup(tree, "LeashPivots"));
    expect_true("birch root is not a pivot", !woods.isInGroup(twig, "LeashPivots"));
    expect_true("suffixed HLP-leash_point tagged", woods.isInGroup(rock, "LeashPivots"));
    ensureLeashPivots(woods);
    expect_true("cached pivot scan keeps HLP tagged",
                woods.isInGroup(tree, "LeashPivots"));
  }

  DebugDraw::reset();
  drawLeashRibbons(scene);
  expect_true("scene ribbon visible", DebugDraw::commandCount() > 0u);
  DebugDraw::reset();

  {
    SceneInstance taut;
    const EntityId taut_dog = taut.createEntity(
        "Chocomel", Vec3(10.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    taut.addGroup(taut_dog, "Chocomel");
    const EntityId taut_handler = taut.createEntity(
        "Pinda", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    taut.addGroup(taut_handler, "Pinda");
    const EntityId taut_rope = taut.createEntity(
        "Leash", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    LeashComponent taut_unique{};
    taut_unique.max_length = 6.0f;
    taut.setLeash(taut_rope, taut_unique);
    submitScriptDrive(5.5f, 0);
    WalkDrive frozen = currentWalkDrive();
    frozen.kid_walk = 0.0f;
    frozen.catch_up_ramp = 0.0f;
    frozen.kid_pull_cap = 0.0f;
    setWalkDrive(frozen);
    tickLeashes(taut, 1.0f / 60.0f, true);
    taut.setTransform(taut_dog, Vec3(10.4f, 0.0f, 0.0f), glm::identity<Quat>(),
                      Vec3(1.0f));
    tickLeashes(taut, 1.0f / 60.0f, true);
    Vec3 dog_pos;
    Vec3 unused_scale;
    Quat unused_rot;
    expect_true("taut dog readable",
                taut.getTransform(taut_dog, dog_pos, unused_rot, unused_scale));
    expect_true("outward dog is held at 6 m", dog_pos.x <= 6.05f && dog_pos.x > 5.4f);
    taut.setTransform(taut_dog, Vec3(5.9f, 0.0f, 0.0f), glm::identity<Quat>(),
                      Vec3(1.0f));
    tickLeashes(taut, 1.0f / 60.0f, true);
    expect_true("running back still springs the dog",
                taut.getTransform(taut_dog, dog_pos, unused_rot, unused_scale) &&
                    dog_pos.x < 5.89f);
    (void)taut_handler;

    SceneInstance boom;
    const EntityId boom_dog = boom.createEntity(
        "Chocomel", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    boom.addGroup(boom_dog, "Chocomel");
    const EntityId boom_kid = boom.createEntity(
        "Pinda", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    boom.addGroup(boom_kid, "Pinda");
    boom.setCharacterController(boom_dog, CharacterControllerComponent{});
    boom.setCharacterController(boom_kid, CharacterControllerComponent{});
    const EntityId boom_rope = boom.createEntity(
        "Leash", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    LeashComponent boom_leash{};
    boom_leash.max_length = 6.0f;
    boom.setLeash(boom_rope, boom_leash);
    for (int i = 0; i < 12; ++i) {
      char pivot_name[32];
      std::snprintf(pivot_name, sizeof(pivot_name), "HLP-leash_point.%d", i);
      boom.createEntity(pivot_name, Vec3(1.0f + static_cast<float>(i), 0.2f, 0.0f),
                        glm::identity<Quat>(), Vec3(1.0f));
    }
    submitScriptDrive(5.5f, 0);
    tickLeashes(boom, 1.0f / 60.0f, true);
    boom.setTransform(boom_dog, Vec3(40.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                      Vec3(1.0f));
    tickLeashes(boom, 1.0f / 60.0f, true);
    const LeashComponent* boom_solved = boom.getLeash(boom_rope);
    int boom_pivots = 0;
    if (boom_solved != nullptr) {
      for (EntityId id : boom_solved->snapped) {
        if (isValid(id)) {
          ++boom_pivots;
        }
      }
    }
    expect_true("a teleport does not wrap twenty pivots",
                boom_solved != nullptr && boom_pivots < 8 &&
                    boom_solved->path_length <= 6.05f);
  }

  {
    SceneInstance auto_rope;
    const EntityId auto_dog = auto_rope.createEntity(
        "Chocomel", Vec3(3.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    auto_rope.addGroup(auto_dog, "Chocomel");
    const EntityId auto_handler = auto_rope.createEntity(
        "Pinda", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    auto_rope.addGroup(auto_handler, "Pinda");
    tickLeashes(auto_rope, 1.0f / 60.0f, false);
    const EntityId rope_id = auto_rope.findEntityByName("Leash");
    expect_true("missing Unique creates Leash", isValid(rope_id));
    expect_true("created Unique is live", auto_rope.getLeash(rope_id) != nullptr);
    DebugDraw::reset();
    drawLeashRibbons(auto_rope);
    expect_true("fresh scene ribbon without MCP hang",
                DebugDraw::commandCount() > 0u);
    DebugDraw::reset();

    submitScriptDrive(5.5f, 0);
    tickLeashes(auto_rope, 0.25f, true);
    Vec3 handler_pos;
    Vec3 unused_scale;
    Quat unused_rot;
    expect_true("catch-up handler readable",
                auto_rope.getTransform(auto_handler, handler_pos, unused_rot,
                                       unused_scale));
    expect_true("kid walks toward dog", handler_pos.x > 0.2f);
    (void)auto_dog;
  }

  {
    SceneInstance saved_scene;
    const EntityId rope = saved_scene.createEntity(
        "Leash", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    LeashComponent unique{};
    unique.points.push_back(Vec3(0.0f, 0.0f, 0.0f));
    unique.points.push_back(Vec3(9.0f, 0.0f, 0.0f));
    saved_scene.setLeash(rope, unique);
    DebugDraw::reset();
    drawLeashRibbons(saved_scene);
    expect_true("saved visual shows before the simulation runs",
                DebugDraw::commandCount() > 0u);
    DebugDraw::reset();
  }

  {
    SceneInstance line_scene;
    scenes->setActiveInstance(&line_scene);
    const EntityId line_rope = line_scene.createEntity(
        "Leash", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    Object* line_object = line_scene.ensureBoundObject(line_rope);
    expect_true("line object bound", line_object != nullptr);
    if (line_object == nullptr) {
      scenes->setActiveInstance(&scene);
    } else {
    line_scene.setLeash(line_rope, LeashComponent{});
    const BlunderObjectId line_id =
        static_cast<BlunderObjectId>(line_object->getId());
    const float ends[6] = {0.0f, 0.0f, 1.0f, 4.0f, 0.0f, 1.0f};
    expect_true(
        "visible line takes the two ends",
        blunder_line3d_set(line_id, 0, 1, 0.03f, 1.0f, 0.341f, 0.24f, 1.0f, 2,
                           ends) == BLUNDER_ENGINE_OK);
    expect_true(
        "simulation line is a second generic slot",
        blunder_line3d_set(line_id, 1, 0, 0.03f, 1.0f, 1.0f, 1.0f, 1.0f, 2, ends) ==
            BLUNDER_ENGINE_OK);
    tickLeashes(line_scene, 1.0f / 60.0f, false);
    const LeashComponent* solved = line_scene.getLeash(line_rope);
    const Line3DComponent* visual = line_scene.getLine3D(line_rope, 0);
    const Line3DComponent* simulation = line_scene.getLine3D(line_rope, 1);
    expect_true("engine solved into the visible line",
                solved != nullptr && visual != nullptr && visual->visible &&
                    visual->points.size() >= 2);
    expect_true("simulation line stays hidden",
                simulation != nullptr && !simulation->visible &&
                    simulation->points.size() >= 2);
    DebugDraw::reset();
    drawLeashRibbons(line_scene);
    expect_true("visible line draws", DebugDraw::commandCount() > 0u);
    DebugDraw::reset();
    expect_true(
        "hiding the visible slot draws nothing",
        blunder_line3d_set(line_id, 0, 0, 0.03f, 1.0f, 0.341f, 0.24f, 1.0f, -1,
                           nullptr) == BLUNDER_ENGINE_OK);
    drawLeashRibbons(line_scene);
    expect_true("hidden lines stay hidden", DebugDraw::commandCount() == 0u);
    DebugDraw::reset();
    float path = -1.0f;
    expect_true("script can read the line length",
                blunder_line3d_path_length(line_id, 1, &path) == BLUNDER_ENGINE_OK &&
                    path > 3.0f);
    scenes->setActiveInstance(&scene);
    }
  }

  {
    const float dt = 1.0f / 60.0f;
    auto stick_x = [](bool positive) {
      GameplayInputKeys keys{};
      keys.player_host = true;
      keys.d = positive;
      keys.a = !positive;
      gameplayInputState().sample(keys);
    };
    auto horizontal_step = [](SceneInstance& walk, EntityId id, float step_dt) {
      Vec3 before(0.0f);
      Quat rot = glm::identity<Quat>();
      Vec3 scale(1.0f);
      walk.getTransform(id, before, rot, scale);
      tickChocomelWalk(walk, step_dt, true);
      Vec3 after(0.0f);
      walk.getTransform(id, after, rot, scale);
      return glm::length(Vec2(after.x - before.x, after.y - before.y)) / step_dt;
    };

    SceneInstance straight;
    scenes->setActiveInstance(&straight);
    const EntityId dog = straight.createEntity(
        "Chocomel", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    straight.addGroup(dog, "Chocomel");
    CharacterControllerComponent body{};
    body.on_floor = true;
    straight.setCharacterController(dog, body);
    const EntityId kid = straight.createEntity(
        "PindaKid", Vec3(0.0f, 8.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    straight.addGroup(kid, "Pinda");
    stick_x(true);
    submitScriptDrive(5.5f, 0);
    for (int i = 0; i < 180; ++i) {
      tickChocomelWalk(straight, dt, true);
    }
    const float straight_speed = horizontal_step(straight, dog, dt);
    expect_true("full stick straight reaches 5.5",
                straight_speed > 5.3f && straight_speed < 5.6f);
    stick_x(false);
    const float turn_speed = horizontal_step(straight, dog, dt);
    expect_true("full turn is about 4.1", turn_speed > 3.9f && turn_speed < 4.4f);

    SceneInstance pulling;
    scenes->setActiveInstance(&pulling);
    const EntityId pull_dog = pulling.createEntity(
        "Chocomel", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    pulling.addGroup(pull_dog, "Chocomel");
    pulling.setCharacterController(pull_dog, body);
    const EntityId pull_kid = pulling.createEntity(
        "PindaKid", Vec3(-2.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    pulling.addGroup(pull_kid, "Pinda");
    const EntityId pull_rope = pulling.createEntity(
        "Leash", Vec3(0.0f, 0.0f, 0.5f), glm::identity<Quat>(), Vec3(1.0f));
    LeashComponent pull_leash{};
    pull_leash.path_length = 5.8f;
    pulling.setLeash(pull_rope, pull_leash);
    stick_x(true);
    submitScriptDrive(3.0f, 1);
    for (int i = 0; i < 180; ++i) {
      tickChocomelWalk(pulling, dt, true);
    }
    const float pull_speed = horizontal_step(pulling, pull_dog, dt);
    expect_true("pulling the kid caps the dog at 3",
                pull_speed > 2.7f && pull_speed < 3.2f);

    SceneInstance pushing;
    scenes->setActiveInstance(&pushing);
    const EntityId push_dog = pushing.createEntity(
        "Chocomel", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    pushing.addGroup(push_dog, "Chocomel");
    pushing.setCharacterController(push_dog, body);
    const EntityId push_kid = pushing.createEntity(
        "PindaKid", Vec3(0.5f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    pushing.addGroup(push_kid, "Pinda");
    stick_x(true);
    submitScriptDrive(2.0f, 2);
    float push_speed = 0.0f;
    for (int i = 0; i < 18; ++i) {
      push_speed = horizontal_step(pushing, push_dog, dt);
    }
    expect_true("pushing the kid caps the dog at 2",
                push_speed > 1.4f && push_speed < 2.15f);

    const float slow_dt = 1.0f / 24.0f;
    SceneInstance slow;
    scenes->setActiveInstance(&slow);
    const EntityId slow_dog = slow.createEntity(
        "Chocomel", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    slow.addGroup(slow_dog, "Chocomel");
    slow.setCharacterController(slow_dog, body);
    if (!g_runtime_global_context.m_physics_manager) {
      g_runtime_global_context.m_physics_manager = eastl::make_shared<PhysicsManager>();
    }
    setCharacterControllerFrameDt(slow_dt);
    Object* slow_object = slow.ensureBoundObject(slow_dog);
    expect_true("slow dog object", slow_object != nullptr);
    const BlunderObjectId slow_abi =
        slow_object != nullptr ? static_cast<BlunderObjectId>(slow_object->getId()) : 0;
    expect_true("set 5.5 velocity",
                blunder_character_controller_set_velocity(slow_abi, 5.5f, 0.0f, 0.0f) ==
                    BLUNDER_ENGINE_OK);
    float slide_before_x = 0.0f, slide_before_y = 0.0f, slide_before_z = 0.0f;
    expect_true(
        "slide start",
        blunder_object_get_world_position(slow_abi, &slide_before_x, &slide_before_y,
                                          &slide_before_z) == BLUNDER_ENGINE_OK);
    expect_true("24 Hz MoveAndSlide",
                blunder_character_controller_move_and_slide(slow_abi) == BLUNDER_ENGINE_OK);
    float slide_after_x = 0.0f, slide_after_y = 0.0f, slide_after_z = 0.0f;
    expect_true(
        "slide end",
        blunder_object_get_world_position(slow_abi, &slide_after_x, &slide_after_y,
                                          &slide_after_z) == BLUNDER_ENGINE_OK);
    expect_near("MoveAndSlide uses the frame delta", slide_after_x - slide_before_x,
                5.5f * slow_dt, 0.02f);
    setCharacterControllerFrameDt(1.0f / 60.0f);
    g_runtime_global_context.m_physics_manager.reset();
    slow.setTransform(slow_dog, Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    slow.setCharacterController(slow_dog, body);
    const EntityId slow_kid = slow.createEntity(
        "PindaKid", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    slow.addGroup(slow_kid, "Pinda");
    slow.setCharacterController(slow_kid, body);
    const EntityId slow_rope = slow.createEntity(
        "Leash", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    LeashComponent slow_leash{};
    slow_leash.max_length = 6.0f;
    slow.setLeash(slow_rope, slow_leash);
    WalkDrive slow_drive = currentWalkDrive();
    slow_drive.dog_cap = 5.5f;
    slow_drive.use_stick = 1;
    slow_drive.stick_x = 1.0f;
    slow_drive.stick_y = 0.0f;
    slow_drive.pose = 0;
    slow_drive.kid_walk = 0.0f;
    slow_drive.kid_pull_cap = 0.0f;
    slow_drive.catch_up_ramp = 0.0f;
    setWalkDrive(slow_drive);
    float slow_travel = 0.0f;
    for (int i = 0; i < 24 * 3; ++i) {
      const float step = horizontal_step(slow, slow_dog, slow_dt);
      tickLeashes(slow, slow_dt, true);
      if (i >= 24 * 2) {
        slow_travel += step * slow_dt;
      }
    }
    expect_near("24 Hz full stick is still 5.5 m/s", slow_travel, 5.5f, 0.45f);
    const LeashComponent* capped = slow.getLeash(slow_rope);
    expect_true("24 Hz leash component", capped != nullptr);
    expect_near("24 Hz leash cap", capped != nullptr ? capped->path_length : -1.0f, 6.0f,
                0.4f);
    Vec3 kid_pos(0.0f);
    Quat kid_rot = glm::identity<Quat>();
    Vec3 kid_scale(1.0f);
    expect_true("frozen kid stays while the rope caps",
                slow.getTransform(slow_kid, kid_pos, kid_rot, kid_scale) &&
                    std::fabs(kid_pos.x) < 0.05f);

    const float follow_dt = 1.0f / 30.0f;
    SceneInstance follow;
    scenes->setActiveInstance(&follow);
    const EntityId follow_dog = follow.createEntity(
        "Chocomel", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    follow.addGroup(follow_dog, "Chocomel");
    follow.setCharacterController(follow_dog, body);
    const EntityId follow_kid = follow.createEntity(
        "PindaKid", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    follow.addGroup(follow_kid, "Pinda");
    follow.setCharacterController(follow_kid, body);
    const EntityId follow_rope = follow.createEntity(
        "Leash", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    LeashComponent follow_leash{};
    follow_leash.max_length = 6.0f;
    follow.setLeash(follow_rope, follow_leash);
    submitScriptDrive(5.5f, 0);
    WalkDrive follow_drive = currentWalkDrive();
    follow_drive.dog_cap = 5.5f;
    follow_drive.use_stick = 1;
    follow_drive.stick_x = 1.0f;
    follow_drive.stick_y = 0.0f;
    follow_drive.kid_pull_cap = 5.5f;
    follow_drive.pose = 0;
    setWalkDrive(follow_drive);
    auto sample_x = [](SceneInstance& scene, EntityId id) {
      Vec3 pos(0.0f);
      Quat rot = glm::identity<Quat>();
      Vec3 scale(1.0f);
      scene.getTransform(id, pos, rot, scale);
      return pos.x;
    };
    float dog_run = 0.0f;
    float kid_run = 0.0f;
    for (int i = 0; i < 30 * 3; ++i) {
      const float dog_before = sample_x(follow, follow_dog);
      const float kid_before = sample_x(follow, follow_kid);
      tickChocomelWalk(follow, follow_dt, true);
      tickLeashes(follow, follow_dt, true);
      if (i >= 30 * 2) {
        dog_run += sample_x(follow, follow_dog) - dog_before;
        kid_run += sample_x(follow, follow_kid) - kid_before;
      }
    }
    expect_near("30 Hz following dog holds 5.5", dog_run, 5.5f, 0.6f);
    expect_near("30 Hz kid is pulled near 5.5", kid_run, 5.5f, 0.8f);
    const LeashComponent* follow_solved = follow.getLeash(follow_rope);
    expect_true("30 Hz rope stays within 6 m",
                follow_solved != nullptr && follow_solved->path_length <= 6.05f);

    SceneInstance turn;
    scenes->setActiveInstance(&turn);
    const EntityId turn_dog = turn.createEntity(
        "Chocomel", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    turn.addGroup(turn_dog, "Chocomel");
    turn.setCharacterController(turn_dog, body);
    follow_drive.stick_x = 1.0f;
    follow_drive.dog_cap = 5.5f;
    setWalkDrive(follow_drive);
    for (int i = 0; i < 60; ++i) {
      tickChocomelWalk(turn, follow_dt, true);
    }
    follow_drive.stick_x = -1.0f;
    setWalkDrive(follow_drive);
    const float turned = horizontal_step(turn, turn_dog, follow_dt);
    expect_true("30 Hz full turn is about 4.1", turned > 3.8f && turned < 4.5f);

    const float fps25 = 1.0f / 25.0f;
    SceneInstance apart;
    scenes->setActiveInstance(&apart);
    const EntityId apart_dog = apart.createEntity(
        "Chocomel", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    apart.addGroup(apart_dog, "Chocomel");
    apart.setCharacterController(apart_dog, body);
    const EntityId apart_kid = apart.createEntity(
        "PindaKid", Vec3(-2.6f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    apart.addGroup(apart_kid, "Pinda");
    apart.setCharacterController(apart_kid, body);
    const EntityId apart_rope = apart.createEntity(
        "Leash", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    LeashComponent apart_leash{};
    apart_leash.max_length = 6.0f;
    apart.setLeash(apart_rope, apart_leash);
    follow_drive.stick_x = 1.0f;
    follow_drive.stick_y = 0.0f;
    follow_drive.dog_cap = 5.5f;
    follow_drive.kid_walk = 3.0f;
    follow_drive.pull_start = 4.4f;
    follow_drive.pull_full = 5.5f;
    follow_drive.kid_pull_cap = 5.5f;
    follow_drive.pose = 0;
    follow_drive.use_stick = 1;
    setWalkDrive(follow_drive);
    float apart_run = 0.0f;
    int apart_n = 0;
    for (int i = 0; i < 40; ++i) {
      const float before = sample_x(apart, apart_dog);
      tickChocomelWalk(apart, fps25, true);
      tickLeashes(apart, fps25, true);
      if (i >= 10 && i < 25) {
        apart_run += sample_x(apart, apart_dog) - before;
        ++apart_n;
      }
    }
    expect_near("25 Hz full stick stays 5.5 while the leash is still slack",
                apart_run, 5.5f * fps25 * static_cast<float>(apart_n), 0.35f);
    const LeashComponent* apart_solved = apart.getLeash(apart_rope);
    expect_true("25 Hz leash leaves the starting 2.6 m",
                apart_solved != nullptr && apart_solved->path_length > 4.0f);

    gameplayInputState().reset();
    scenes->setActiveInstance(&scene);
  }

  expect_true("editor host stays editor",
              g_runtime_global_context.hostMode() == EngineHostMode::Editor);
  EditorCamera editor(nullptr);
  const Vec3 before = editor.getFocalPoint();
  editor.onUpdate(0.25f);
  expect_true("leash does not lock editor fly", before == editor.getFocalPoint());
  expect_true("editor camera not interaction-locked", !editor.isInteractionLocked());

  DebugDraw::reset();
  scenes->setActiveInstance(nullptr);
  g_runtime_global_context.m_scene_system.reset();
  ClassDB::shutdown();
  ObjectDB::clear();
  g_runtime_global_context.m_logger_system.reset();

  const int exit_code = g_failures != 0 ? 1 : 0;
  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
  } else {
    std::printf("leash_rig_test: all passed\n");
  }
  return exit_code;
}
