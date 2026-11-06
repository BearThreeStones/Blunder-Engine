#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/function/global/engine_host_mode.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/editor_camera.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/scene/leash_apply.h"
#include "runtime/function/scene/playtest_status.h"
#include "runtime/function/scene/leash_debug.h"
#include "runtime/function/scene/leash_rig.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"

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
    const Vec3 motion(0.0f);
    const LeashForces forces =
        stepLeashForces(leash, handler, Vec3(10.0f, 0.0f, 0.0f), motion, 1.0f / 60.0f);
    expect_true("over max restrains dog", glm::length(forces.dog_delta) > 3.0f);
    expect_near("restrain along -x", forces.dog_delta.x, -4.0f, 0.1f);
  }

  {
    LeashComponent leash{};
    leash.max_length = 6.0f;
    leash.stamina = kLeashStaminaMax;
    const Vec3 handler(0.0f, 0.0f, 0.0f);
    eastl::vector<LeashPivotSample> none;
    stepLeashWrap(leash, handler, Vec3(5.4f, 0.0f, 0.0f), none);
    const LeashForces pull = stepLeashForces(leash, handler, Vec3(5.4f, 0.0f, 0.0f),
                                             Vec3(0.0f, 0.0f, 0.0f), 0.25f);
    expect_true("taut starts pull factor", leash.pull_factor > 0.5f);
    expect_true("stamina still up so not drag", !leash.dragging);
    (void)pull;

    const Vec3 dog_motion(1.0f, 0.0f, 0.0f);
    leash.prev_dog = Vec3(5.4f, 0.0f, 0.0f);
    const LeashForces yanked =
        stepLeashForces(leash, handler, Vec3(6.4f, 0.0f, 0.0f), dog_motion, 0.25f);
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
        stepLeashForces(leash, handler, dog, Vec3(0.0f), 0.25f);
    expect_true("slack kid walks toward dog", catch_up.handler_delta.x > 0.2f);
    expect_true("catch-up does not yank dog", glm::length(catch_up.dog_delta) < 1e-4f);

    const LeashForces close = stepLeashForces(leash, Vec3(2.3f, 0.0f, 0.0f),
                                              dog, Vec3(0.0f), 0.25f);
    expect_true("inside catch-up range kid slows",
                close.handler_delta.x < catch_up.handler_delta.x);

    const LeashForces snow = stepLeashForces(leash, handler, dog, Vec3(0.0f), 0.25f,
                                             TerrainKind::Snow);
    const LeashForces ice = stepLeashForces(leash, handler, dog, Vec3(0.0f), 0.25f,
                                            TerrainKind::Ice);
    expect_true("snow catch-up slower than ground",
                snow.handler_delta.x > 0.1f &&
                    snow.handler_delta.x < catch_up.handler_delta.x);
    expect_true("ice catch-up does not self-walk",
                std::fabs(ice.handler_delta.x) < 1e-4f);
  }

  {
    LeashComponent leash{};
    leash.max_length = 6.0f;
    leash.stamina = 0.0f;
    const Vec3 handler(0.0f, 0.0f, 0.0f);
    eastl::vector<LeashPivotSample> none;
    stepLeashWrap(leash, handler, Vec3(8.0f, 0.0f, 0.0f), none);
    const LeashForces drag =
        stepLeashForces(leash, handler, Vec3(8.0f, 0.0f, 0.0f), Vec3(0.0f), 1.0f / 60.0f);
    expect_true("empty stamina drags", leash.dragging);
    expect_true("drag moves handler not dog", glm::length(drag.handler_delta) > 1.0f &&
                                                glm::length(drag.dog_delta) < 1e-4f);
  }

  {
    LeashComponent leash{};
    leash.max_length = 6.0f;
    leash.stamina = kLeashStaminaMax;
    eastl::vector<LeashPivotSample> none;
    const Vec3 handler(0.0f, 0.0f, 0.0f);
    stepLeashWrap(leash, handler, Vec3(5.5f, 0.0f, 0.0f), none);
    const float before = leash.stamina;
    stepLeashForces(leash, handler, Vec3(5.5f, 0.0f, 0.0f), Vec3(0.0f), 1.0f);
    expect_true("taut drains stamina", leash.stamina < before);
    leash.points.front() = handler;
    leash.points.back() = Vec3(1.0f, 0.0f, 0.0f);
    leash.path_length = 1.0f;
    leash.leash_limit_reached = false;
    const float drained = leash.stamina;
    stepLeashForces(leash, handler, Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f), 1.0f);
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
        "LI-birch_tree_002.001", Vec3(1.0f, 1.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    const EntityId twig = woods.createEntity(
        "LI-birch_outgrowth_001", Vec3(2.0f, 1.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    const EntityId rock = woods.createEntity(
        "LI-boulder_003", Vec3(3.0f, 1.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    ensureLeashPivots(woods);
    expect_true("birch tree tagged LeashPivots", woods.isInGroup(tree, "LeashPivots"));
    expect_true("outgrowth not a pivot", !woods.isInGroup(twig, "LeashPivots"));
    expect_true("boulder tagged LeashPivots", woods.isInGroup(rock, "LeashPivots"));
    ensureLeashPivots(woods);
    expect_true("cached pivot scan keeps birch tagged",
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
    tickLeashes(taut, 1.0f / 60.0f, true);
    Vec3 dog_pos;
    Vec3 unused_scale;
    Quat unused_rot;
    expect_true("taut dog readable",
                taut.getTransform(taut_dog, dog_pos, unused_rot, unused_scale));
    expect_true("max length pulls dog back", glm::length(dog_pos) < 6.5f);
    (void)taut_handler;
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
