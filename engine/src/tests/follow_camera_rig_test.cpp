#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/core/reflection/engine_c_abi.h"
#include "runtime/function/global/engine_host_mode.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/editor_camera.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/scene/follow_camera_apply.h"
#include "runtime/function/scene/follow_camera_debug.h"
#include "runtime/function/scene/follow_camera_rig.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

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
    const Vec3 hard(4.0f, 0.0f, 0.0f);
    const Vec3 lagged(0.0f, 0.0f, 0.0f);
    expect_near("hybrid hard", hybridFollow(hard, lagged, 0.0f).x, 4.0f);
    expect_near("hybrid spring", hybridFollow(hard, lagged, 1.0f).x, 0.0f);
    expect_near("hybrid mix", hybridFollow(hard, lagged, 0.5f).x, 2.0f);
  }

  {
    expect_near("leash below threshold", leashZoomFactor(1.0f, 2.0f, 8.0f), 0.0f);
    expect_near("leash at max", leashZoomFactor(8.0f, 2.0f, 8.0f), 1.0f);
    expect_near("leash mid", leashZoomFactor(5.0f, 2.0f, 8.0f), 0.5f);
    const Vec3 near_eye = springArmEye(Vec3(0.0f), 8.625f, glm::radians(40.0f));
    const Vec3 far_eye = springArmEye(Vec3(0.0f), 12.9375f, glm::radians(52.0f));
    expect_true("far arm farther than near",
                glm::length(far_eye) > glm::length(near_eye) + 1.0f);
  }

  {
    CameraMagnetZoneState zone{};
    zone.enabled = true;
    zone.center = Vec3(0.0f, 0.0f, 0.0f);
    zone.radius = 4.0f;
    zone.interest = Vec3(10.0f, 0.0f, 0.0f);
    zone.position_override = 1.0f;
    const Vec3 outside = applyMagnetLookAt(Vec3(0.0f), zone, Vec3(20.0f, 0.0f, 0.0f));
    const Vec3 outer_ring = applyMagnetLookAt(Vec3(0.0f), zone, Vec3(3.4f, 0.0f, 0.0f));
    const Vec3 edge_75 = applyMagnetLookAt(Vec3(0.0f), zone, Vec3(3.0f, 0.0f, 0.0f));
    const Vec3 mid_inside = applyMagnetLookAt(Vec3(0.0f), zone, Vec3(1.5f, 0.0f, 0.0f));
    const Vec3 inside = applyMagnetLookAt(Vec3(0.0f), zone, Vec3(0.0f, 0.0f, 0.0f));
    zone.position_override = 2.0f;
    const Vec3 capped = applyMagnetLookAt(Vec3(0.0f), zone, Vec3(0.0f, 0.0f, 0.0f));
    expect_near("magnet outside no pull", outside.x, 0.0f);
    expect_near("magnet outer ring (85% radius) no pull", outer_ring.x, 0.0f);
    expect_near("magnet 75% boundary no pull", edge_75.x, 0.0f);
    expect_near("magnet mid inside blends", mid_inside.x, 4.0f);
    expect_near("magnet center caps at 0.8", inside.x, 8.0f);
    expect_near("magnet override still caps at 0.8", capped.x, 8.0f);
  }

  {
    CameraFollowComponent follow{};
    follow.hybrid_blend = 1.0f;
    follow.smoothing = 3.0f;
    follow.mode = CameraFollowMode::Follow;
    const Vec3 primary(0.0f, 4.0f, 0.0f);
    FollowCameraPose first =
        stepFollowCamera(follow, primary, false, Vec3(0.0f), 0.0f);
    const Vec3 jumped(10.0f, 4.0f, 0.0f);
    CameraFollowComponent action_follow = follow;
    action_follow.mode = CameraFollowMode::Action;
    action_follow.lag_initialized = true;
    action_follow.lagged_look_at = primary;
    const FollowCameraPose action =
        stepFollowCamera(action_follow, jumped, false, Vec3(0.0f), 1.0f / 60.0f);
    CameraFollowComponent lagged = follow;
    lagged.mode = CameraFollowMode::Follow;
    lagged.hybrid_blend = 1.0f;
    lagged.lag_initialized = true;
    lagged.lagged_look_at = primary;
    const FollowCameraPose spring =
        stepFollowCamera(lagged, jumped, false, Vec3(0.0f), 1.0f / 60.0f);
    expect_true("action snaps farther than one spring step",
                std::fabs(action.look_at.x - 10.0f) < std::fabs(spring.look_at.x - 10.0f));

    CameraFollowComponent pan = follow;
    pan.mode = CameraFollowMode::Pan;
    pan.pan_input = Vec2(1.0f, 0.0f);
    pan.lag_initialized = true;
    pan.lagged_look_at = primary;
    const FollowCameraPose pan_pose =
        stepFollowCamera(pan, primary, false, Vec3(0.0f), 0.0f);
    expect_true("pan offsets eye from follow",
                glm::length(pan_pose.eye - first.eye) > 0.05f);
  }

  {
    CameraFollowComponent follow{};
    follow.leash_length = 3.0f;
    follow.leash_length_override = true;
    expect_near("debug leash uses override",
                followCameraDebugLeashRadius(follow, Vec3(0.0f), true, Vec3(8.0f, 0.0f, 0.0f)),
                3.0f);
    follow.leash_length_override = false;
    expect_near("debug leash uses target gap",
                followCameraDebugLeashRadius(follow, Vec3(0.0f), true, Vec3(8.0f, 0.0f, 0.0f)),
                8.0f);

    DebugDraw::reset();
    CameraMagnetZoneState magnet_off{};
    submitFollowCameraDebugDraw(Vec3(0.0f), Vec3(0.0f, -4.0f, 3.0f), 2.0f, true,
                                magnet_off);
    expect_true("leash line plus circle",
                DebugDraw::commandCount() == 1u + kFollowCameraDebugCircleSteps);
    CameraMagnetZoneState magnet_on{};
    magnet_on.enabled = true;
    magnet_on.radius = 4.0f;
    submitFollowCameraDebugDraw(Vec3(0.0f), Vec3(0.0f, -4.0f, 3.0f), 2.0f, true,
                                magnet_on);
    expect_true("magnet adds sphere ring",
                DebugDraw::commandCount() ==
                    2u + 2u * kFollowCameraDebugCircleSteps + 1u);
    DebugDraw::reset();
  }

  {
    expect_near("dof close subject", evaluateDofNearDistance(6.0f), 5.25f);
    CameraFollowComponent share{};
    share.max_leash_length = 6.0f;
    share.zoom_out_threshold = 2.0f;
    share.close_share = 0.4f;
    share.far_share = 1.2f;
    share.look_height = 0.0f;
    share.hybrid_blend = 0.0f;
    const FollowCameraPose close = stepFollowCamera(
        share, Vec3(1.5f, 0.0f, 0.0f), true, Vec3(0.0f), 0.0f);
    expect_near("share 0.4 within 2 m", close.look_at.x, 0.6f, 0.02f);
    CameraFollowComponent far = share;
    const FollowCameraPose apart = stepFollowCamera(
        far, Vec3(6.0f, 0.0f, 0.0f), true, Vec3(0.0f), 0.0f);
    expect_near("share 1.2 at 6 m", apart.look_at.x, 7.2f, 0.02f);
  }

  {
    expect_near("dof far subject", evaluateDofNearDistance(12.0f), 8.5f);
    expect_true("dof mid between", evaluateDofNearDistance(9.0f) > 5.25f &&
                                       evaluateDofNearDistance(9.0f) < 8.5f);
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
      scene.createEntity("Chocomel", Vec3(0.0f, 4.0f, 0.0f), glm::identity<Quat>(),
                         Vec3(1.0f));
  scene.addGroup(dog, "Chocomel");
  const EntityId cam_id =
      scene.createEntity("Main Camera", Vec3(0.0f, 0.0f, 8.0f), glm::identity<Quat>(),
                         Vec3(1.0f));
  CameraComponent camera{};
  camera.is_main = true;
  scene.setCamera(cam_id, camera);
  CameraFollowComponent follow{};
  follow.primary_group = "Chocomel";
  follow.hybrid_blend = 0.0f;
  follow.mode = CameraFollowMode::Action;
  follow.leash_length = 2.0f;
  follow.leash_length_override = true;
  scene.setCameraFollow(cam_id, follow);

  GameShell::instance().newGame();
  tickFollowCameras(scene, 1.0f / 60.0f);
  const ResolvedPlayCamera resolved = resolvePlayCameraFromScene(scene, 16.0f / 9.0f);
  expect_true("play still picks scene camera", resolved.ok && resolved.entity_id == cam_id);
  Vec3 cam_pos;
  Quat cam_rot;
  Vec3 cam_scale;
  expect_true("camera transform readable",
              scene.getTransform(cam_id, cam_pos, cam_rot, cam_scale));
  expect_true("follow wrote scene camera off spawn",
              glm::length(cam_pos - Vec3(0.0f, 0.0f, 8.0f)) > 0.5f);

  const CameraComponent* written = scene.getCamera(cam_id);
  expect_true("dof enabled on camera", written != nullptr && written->dof_enabled);
  expect_true("play resolve carries dof", resolved.dof_enabled);

  Object* cam_object = scene.ensureBoundObject(cam_id);
  Object* dog_object = scene.ensureBoundObject(dog);
  expect_true("bound camera and dog", cam_object != nullptr && dog_object != nullptr);
  const BlunderObjectId cam_abi = static_cast<BlunderObjectId>(cam_object->getId());
  const BlunderObjectId dog_abi = static_cast<BlunderObjectId>(dog_object->getId());
  expect_true("abi version >= 19",
              blunder_engine_abi_version() >= 19 &&
                  blunder_engine_abi_version() == BLUNDER_ENGINE_C_ABI_VERSION);
  expect_true("set targets",
              blunder_camera_follow_set_targets(cam_abi, dog_abi, 0) == BLUNDER_ENGINE_OK);
  expect_true("set leash",
              blunder_camera_follow_set_leash_length(cam_abi, 8.0f) == BLUNDER_ENGINE_OK);
  expect_true("set hybrid",
              blunder_camera_follow_set_hybrid_blend(cam_abi, 0.5f) == BLUNDER_ENGINE_OK);
  expect_true("set pan mode",
              blunder_camera_follow_set_mode(cam_abi, 2) == BLUNDER_ENGINE_OK);
  expect_true("set pan", blunder_camera_follow_set_pan(cam_abi, 1.0f, 0.0f) ==
                             BLUNDER_ENGINE_OK);
  expect_true("set magnet",
              blunder_camera_follow_set_magnet(cam_abi, 1, 0.0f, 0.0f, 0.0f, 4.0f, 6.0f,
                                               0.0f, 0.0f, 0.8f, 0.5f) ==
                  BLUNDER_ENGINE_OK);
  const CameraFollowComponent* driven = scene.getCameraFollow(cam_id);
  expect_true("abi hybrid 0.5", driven != nullptr &&
                                    std::fabs(driven->hybrid_blend - 0.5f) < 1e-4f);
  expect_true("abi leash 8", driven != nullptr &&
                                 std::fabs(driven->leash_length - 8.0f) < 1e-4f);
  expect_true("abi pan mode", driven != nullptr && driven->mode == CameraFollowMode::Pan);
  expect_true("abi magnet on", driven != nullptr && driven->magnet.enabled);
  expect_true("abi dof disable",
              blunder_camera_follow_set_dof_enabled(cam_abi, 0) == BLUNDER_ENGINE_OK);
  tickFollowCameras(scene, 1.0f / 60.0f);
  expect_true("dof disabled propagates to camera",
              scene.getCamera(cam_id) != nullptr && !scene.getCamera(cam_id)->dof_enabled);
  expect_true("abi dof re-enable",
              blunder_camera_follow_set_dof_enabled(cam_abi, 1) == BLUNDER_ENGINE_OK);
  tickFollowCameras(scene, 1.0f / 60.0f);
  expect_true("dof re-enabled propagates to camera",
              scene.getCamera(cam_id) != nullptr && scene.getCamera(cam_id)->dof_enabled &&
                  scene.getCamera(cam_id)->dof_near_distance >= 5.24f);

  Vec3 before_debug;
  Quat before_debug_rot;
  Vec3 before_debug_scale;
  expect_true("camera readable before debug draw",
              scene.getTransform(cam_id, before_debug, before_debug_rot,
                                 before_debug_scale));
  DebugDraw::reset();
  debugDrawFollowCameras(scene);
  expect_true("leash line + circle queued",
              DebugDraw::commandCount() >= 1u + kFollowCameraDebugCircleSteps);
  expect_true("magnet sphere queued",
              DebugDraw::commandCount() >= 2u + kFollowCameraDebugCircleSteps);
  Vec3 after_debug;
  Quat after_debug_rot;
  Vec3 after_debug_scale;
  expect_true("camera readable after debug draw",
              scene.getTransform(cam_id, after_debug, after_debug_rot,
                                 after_debug_scale));
  expect_true("debug draw does not move camera", before_debug == after_debug);
  DebugDraw::reset();

  expect_true("editor host stays editor",
              g_runtime_global_context.hostMode() == EngineHostMode::Editor);
  EditorCamera editor(nullptr);
  const Vec3 before = editor.getFocalPoint();
  editor.onUpdate(0.25f);
  expect_true("follow does not lock editor fly", before == editor.getFocalPoint());
  expect_true("editor camera not interaction-locked", !editor.isInteractionLocked());

  {
    SceneInstance missing;
    scenes->setActiveInstance(&missing);
    const EntityId hung_dog = missing.createEntity(
        "Chocomel", Vec3(1.0f, 2.0f, 1.8f), glm::identity<Quat>(), Vec3(1.0f));
    missing.addGroup(hung_dog, "Chocomel");
    (void)hung_dog;
    const EntityId hung_cam = missing.createEntity(
        "Main Camera", Vec3(0.0f, 0.0f, 8.0f), glm::identity<Quat>(), Vec3(1.0f));
    CameraComponent hung_camera{};
    hung_camera.is_main = true;
    missing.setCamera(hung_cam, hung_camera);
    missing.ensureWorldMatrices();
    const bool first_ensure = ensureFollowCamera(missing);
    const CameraFollowComponent* hung = missing.getCameraFollow(hung_cam);
    expect_true("ensure returns true on create", first_ensure);
    expect_true("ensure hangs follow Unique", hung != nullptr && hung->enabled);
    expect_true("ensure magnet stays off", hung != nullptr && !hung->magnet.enabled);
    expect_near("ensure leash max 6",
                hung != nullptr ? hung->max_leash_length : 0.0f, 6.0f);
    expect_true("ensure returns false when already present",
                !ensureFollowCamera(missing));
    expect_true("ensure follow is idempotent",
                missing.getCameraFollow(hung_cam) == hung);
    scenes->setActiveInstance(&scene);
  }

  {
    // Boot with dof=0 in settings.cfg before ensureFollowCamera creates the
    // follow Unique, then verify persisted DoF sticks on creation and updates
    // on later applySettings.
    const auto tmp =
        std::filesystem::temp_directory_path() / "blunder-follow-dof-boot-test";
    std::filesystem::remove_all(tmp);
    std::filesystem::create_directories(tmp);
    GameShell::setSaveDirectoryOverride(tmp.string().c_str());
    {
      std::ofstream cfg(GameShell::settingsPath().c_str(),
                        std::ios::binary | std::ios::trunc);
      cfg << "dof=0\n";
    }

    SceneInstance no_follow;
    scenes->setActiveInstance(&no_follow);
    const EntityId dog_id = no_follow.createEntity(
        "Chocomel", Vec3(1.0f, 2.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    no_follow.addGroup(dog_id, "Chocomel");
    const EntityId cam_no_follow = no_follow.createEntity(
        "Main Camera", Vec3(0.0f, 0.0f, 8.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    CameraComponent cam_comp{};
    cam_comp.is_main = true;
    cam_comp.dof_enabled = true;
    no_follow.setCamera(cam_no_follow, cam_comp);
    no_follow.ensureWorldMatrices();

    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    expect_true("boot loaded dof=0", !GameShell::instance().settings().dof_enabled);
    expect_true("no follow camera yet at boot",
                no_follow.getCameraFollow(cam_no_follow) == nullptr);

    const bool created = ensureFollowCamera(no_follow);
    expect_true("ensureFollowCamera creates missing follow", created);
    const CameraFollowComponent* created_follow =
        no_follow.getCameraFollow(cam_no_follow);
    expect_true("newly created follow inherits dof=0",
                created_follow != nullptr && !created_follow->dof_enabled);
    expect_true("camera component inherits dof=0 on create",
                no_follow.getCamera(cam_no_follow) != nullptr &&
                    !no_follow.getCamera(cam_no_follow)->dof_enabled);

    GameShell::instance().newGame();
    tickFollowCameras(no_follow, 1.0f / 60.0f);
    expect_true("tick keeps dof=0 after ensureFollowCamera",
                no_follow.getCamera(cam_no_follow) != nullptr &&
                    !no_follow.getCamera(cam_no_follow)->dof_enabled);

    GameShell::instance().settings().dof_enabled = true;
    GameShell::instance().applySettings();
    expect_true("later applySettings enables follow dof",
                no_follow.getCameraFollow(cam_no_follow) != nullptr &&
                    no_follow.getCameraFollow(cam_no_follow)->dof_enabled);
    expect_true("later applySettings enables camera dof",
                no_follow.getCamera(cam_no_follow) != nullptr &&
                    no_follow.getCamera(cam_no_follow)->dof_enabled);

    GameShell::instance().settings().dof_enabled = false;
    GameShell::instance().applySettings();
    expect_true("later applySettings disables follow dof",
                no_follow.getCameraFollow(cam_no_follow) != nullptr &&
                    !no_follow.getCameraFollow(cam_no_follow)->dof_enabled);
    expect_true("later applySettings disables camera dof",
                no_follow.getCamera(cam_no_follow) != nullptr &&
                    !no_follow.getCamera(cam_no_follow)->dof_enabled);

    GameShell::instance().reset();
    GameShell::setSaveDirectoryOverride(nullptr);
    std::filesystem::remove_all(tmp);
    scenes->setActiveInstance(&scene);
  }

  {
    GameShell::instance().reset();
    SceneInstance title;
    scenes->setActiveInstance(&title);
    const EntityId title_dog = title.createEntity(
        "Chocomel", Vec3(4.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    title.addGroup(title_dog, "Chocomel");
    const EntityId title_kid = title.createEntity(
        "PindaKid", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    title.addGroup(title_kid, "Pinda");
    const EntityId title_cam = title.createEntity(
        "Main Camera", Vec3(0.0f, 0.0f, 8.0f), glm::identity<Quat>(), Vec3(1.0f));
    CameraComponent title_camera{};
    title_camera.is_main = true;
    title.setCamera(title_cam, title_camera);
    CameraFollowComponent title_follow{};
    title_follow.primary_group = "Chocomel";
    title_follow.secondary_group = "Pinda";
    title_follow.hybrid_blend = 0.0f;
    title_follow.look_height = 0.0f;
    title.setCameraFollow(title_cam, title_follow);
    tickFollowCameras(title, 1.0f / 60.0f);
    Vec3 held_pos;
    Quat held_rot;
    Vec3 held_scale;
    expect_true("title camera readable",
                title.getTransform(title_cam, held_pos, held_rot, held_scale));
    expect_true("title screen stays on the menu camera",
                held_pos == Vec3(0.0f, 0.0f, 8.0f));

    GameShell::instance().newGame();
    tickFollowCameras(title, 1.0f / 60.0f);
    const CameraFollowComponent* followed = title.getCameraFollow(title_cam);
    expect_true("new game follow share",
                followed != nullptr && std::fabs(followed->lagged_look_at.x - 3.2f) < 0.05f);
    expect_true("new game clears the magnet",
                followed != nullptr && !followed->magnet.enabled);
    GameShell::instance().reset();
    scenes->setActiveInstance(&scene);
  }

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
    std::printf("follow_camera_rig_test: all passed\n");
  }
  return exit_code;
}
