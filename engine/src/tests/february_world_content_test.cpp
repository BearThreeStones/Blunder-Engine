#include "runtime/core/log/log_system.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/dogwalk_world_content_data.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/february_world_content.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/path3d_math.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/world_content_component.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/project/player_launch.h"
#include "runtime/resource/asset/asset_descriptor.h"
#include "runtime/resource/asset/asset_yaml.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/asset_registry/asset_registry.h"

#include "EASTL/shared_ptr.h"

#include <glm/gtc/quaternion.hpp>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void ensureLogger() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

std::vector<char*> makeArgv(std::vector<std::string>& storage) {
  std::vector<char*> argv;
  argv.reserve(storage.size());
  for (std::string& s : storage) {
    argv.push_back(s.data());
  }
  return argv;
}

}  // namespace

int main() {
  using namespace Blunder;
  ensureLogger();

  {
    eastl::vector<Vec3> samples;
    float length = 0.0f;
    bakeClosedBezierPath(k_dogwalk_carp_curve, k_dogwalk_carp_curve_count, 8,
                         samples, length);
    expect_true("carp curve bakes", samples.size() >= 8 && length > 1.0f);
    Vec3 tangent{0.0f};
    const Vec3 p = sampleBakedPath(samples, length, 0.0f, &tangent);
    expect_true("path sample finite", glm::length(p) >= 0.0f);
  }

  {
    SceneInstance scene;
    const EntityId choc = scene.createEntity(
        "Chocomel", Vec3(-2.0f, -2.5f, 0.0f), glm::identity<Quat>(), Vec3(1));
    scene.addGroup(choc, "Chocomel");
    const EntityId pinda = scene.createEntity(
        "Pinda", Vec3(-1.5f, -2.0f, 0.0f), glm::identity<Quat>(), Vec3(1));
    scene.addGroup(pinda, "Pinda");
    CameraComponent main{};
    main.is_main = true;
    main.vertical_fov_degrees = 42.0f;
    const EntityId cam = scene.createEntity(
        "PlayCamera", Vec3(0.0f, -8.0f, 6.0f), glm::identity<Quat>(), Vec3(1));
    scene.setCamera(cam, main);
    scene.tick(0.0f);
    ensureFebruaryWorldContent(scene);
    expect_true("marker", isValid(scene.findEntityByName("FebruaryWorldContent")));
    int birds = 0;
    int trees = 0;
    scene.forEachBird([&](EntityId id, BirdComponent&) {
      ++birds;
      Object* object = scene.findBoundObject(id);
      AnimationTree* tree =
          object != nullptr ? object->getAnimationTree() : nullptr;
      if (tree != nullptr && tree->getCurrentStateName() == "Idle Loops") {
        ++trees;
      }
    });
    expect_true("41 birds", birds == 41);
    expect_true("bird AnimationTrees", trees == 41);
    expect_true("bird types",
                scene.getBird(scene.findEntityByName("bird_02")) != nullptr &&
                    scene.getBird(scene.findEntityByName("bird_02"))->type == 2);
    expect_true("koi", isValid(scene.findEntityByName("Carp")) &&
                           isValid(scene.findEntityByName("Carp2")));
    expect_true("path Unique",
                scene.getPath3D(scene.findEntityByName("CarpPath")) != nullptr);
    expect_true(
        "collectibles",
        scene.getCollectible(scene.findEntityByName("PR-branch")) != nullptr &&
            scene.getCollectible(scene.findEntityByName("PR-tennis_ball")) !=
                nullptr &&
            scene.getCollectible(scene.findEntityByName("PR-shovel")) !=
                nullptr &&
            scene.getCollectible(scene.findEntityByName("PR-traffic_cone")) !=
                nullptr);
    expect_true("snowman group",
                scene.isInGroup(scene.findEntityByName("PR-snowman"), "Snowman"));
    expect_true("gate Unique",
                scene.getGate(scene.findEntityByName("PR-fence_gate")) !=
                    nullptr);
    expect_true("menu camera",
                scene.getCameraShot(scene.findEntityByName("MenuCamera")) !=
                    nullptr);
    expect_true("ending camera",
                scene.getCameraShot(scene.findEntityByName("EndingCamera")) !=
                    nullptr &&
                    scene.getCameraShot(scene.findEntityByName("EndingCamera"))
                        ->ending);
    Object* gate_object =
        scene.findBoundObject(scene.findEntityByName("PR-fence_gate"));
    expect_true("gate AnimationTree",
                gate_object != nullptr &&
                    gate_object->getAnimationTree() != nullptr &&
                    gate_object->getAnimationTree()->getCurrentStateName() ==
                        "default");

    for (int i = 0; i < 90; ++i) {
      tickFebruaryWorldContent(scene, 0.05f, false);
    }
    expect_true("birds idle after delay",
                scene.getBird(scene.findEntityByName("bird_03")) != nullptr &&
                    scene.getBird(scene.findEntityByName("bird_03"))->state ==
                        BirdAnimState::idle);

    scene.setTransform(choc, Vec3(46.88f, -6.49f, 0.04f), glm::identity<Quat>(),
                       Vec3(1.0f));
    scene.tick(0.0f);
    for (int i = 0; i < 5; ++i) {
      tickFebruaryWorldContent(scene, 0.05f, false);
    }
    expect_true("near bird flies",
                scene.getBird(scene.findEntityByName("bird_03"))->state ==
                    BirdAnimState::flying);

    const Vec3 carp_before =
        Vec3(scene.getWorldMatrix(scene.findEntityByName("Carp"))[3]);
    tickFebruaryWorldContent(scene, 0.5f, false);
    const Vec3 carp_after =
        Vec3(scene.getWorldMatrix(scene.findEntityByName("Carp"))[3]);
    expect_true("koi moved on path",
                glm::length(carp_after - carp_before) > 0.01f);

    scene.setTransform(pinda, Vec3(4.5383f, -4.83713f, 0.06f),
                       glm::identity<Quat>(), Vec3(1.0f));
    scene.tick(0.0f);
    tickFebruaryWorldContent(scene, 0.016f, false);
    expect_true("branch held",
                scene.getCollectible(scene.findEntityByName("PR-branch"))
                        ->state == CollectibleState::held);

    scene.setTransform(pinda, Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    scene.tick(0.0f);
    tickFebruaryWorldContent(scene, 0.016f, false);
    expect_true("branch placed",
                scene.getCollectible(scene.findEntityByName("PR-branch"))
                        ->state == CollectibleState::placed);
    expect_true("snowman arm",
                scene.getSnowman(scene.findEntityByName("PR-snowman"))->has_arm);

    scene.setTransform(pinda, k_dogwalk_gate_xform.position,
                       glm::identity<Quat>(), Vec3(1.0f));
    scene.tick(0.0f);
    tickFebruaryWorldContent(scene, 0.016f, false);
    expect_true("gate opened",
                scene.getGate(scene.findEntityByName("PR-fence_gate"))->opened);
    expect_true("gate travel opened",
                gate_object->getAnimationTree()->getCurrentStateName() ==
                    "opened");

    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    applyFebruaryCameraShots(scene, 0.016f);
    Vec3 cam_pos{0.0f};
    Quat cam_rot{};
    Vec3 cam_scale{1.0f};
    scene.getTransform(cam, cam_pos, cam_rot, cam_scale);
    expect_true("opening shot near MenuCamera",
                glm::length(cam_pos - k_dogwalk_camera_shots[0].xform.position) <
                    0.05f);

    GameShell::instance().newGame();
    GameShell::instance().triggerEnding();
    for (int i = 0; i < 40; ++i) {
      applyFebruaryCameraShots(scene, 0.1f);
    }
    scene.getTransform(cam, cam_pos, cam_rot, cam_scale);
    expect_true("ending shot near EndingCamera",
                glm::length(cam_pos - k_dogwalk_camera_shots[1].xform.position) <
                    0.2f);
    expect_true("ending subtitle", GameShell::instance().subtitleVisible());

    // Script bridge round-trip for collectibles, gate, and Label3D.
    expect_true("bridge reads branch placed",
                getFebruaryCollectibleState(scene, 11) == 2);
    expect_true("bridge sets shovel placed",
                setFebruaryCollectibleState(scene, 13, 2));
    expect_true("bridge reads shovel placed",
                getFebruaryCollectibleState(scene, 13) == 2);
    expect_true("snowman cane synced by bridge",
                scene.getSnowman(scene.findEntityByName("PR-snowman"))->has_cane);
    expect_true("bridge reads gate opened", getFebruaryGateOpened(scene));
    expect_true("bridge shows Label3D",
                showFebruaryLabel3D(scene, "PR-snowman", "HEART", 2.0f));
    expect_true("snowman label visible",
                scene.getLabel3D(scene.findEntityByName("PR-snowman"))->visible);

    scene.clear();
    ObjectDB::clear();
  }

  {
    // se-world fidelity test: decoy "Pinda" skeleton empty + pre-existing
    // PR-snowman and PR-fence_gate (with child COL- blocker) must be reused
    // rather than shadowed by duplicates.
    SceneInstance scene;
    const EntityId choc = scene.createEntity(
        "Chocomel", Vec3(-2.0f, -2.5f, 0.0f), glm::identity<Quat>(), Vec3(1));
    scene.addGroup(choc, "Chocomel");
    (void)scene.createEntity("Pinda", Vec3(999.0f, 999.0f, 0.0f),
                             glm::identity<Quat>(), Vec3(1));
    const EntityId pinda_kid = scene.createEntity(
        "PindaKid", Vec3(4.5383f, -4.83713f, 0.06f), glm::identity<Quat>(),
        Vec3(1));
    scene.addGroup(pinda_kid, "Pinda");
    const EntityId existing_snowman = scene.createEntity(
        "PR-snowman", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1));
    const EntityId existing_gate = scene.createEntity(
        "PR-fence_gate", Vec3(40.4614f, -29.3439f, 0.0f), glm::identity<Quat>(),
        Vec3(1));
    const EntityId gate_col = scene.createEntity(
        "COL-collision_primitive-OPEN", Vec3(0.0f, 0.0f, 0.6f),
        glm::identity<Quat>(), Vec3(1), existing_gate);
    scene.tick(0.0f);

    ensureFebruaryWorldContent(scene);
    expect_true("reused existing PR-snowman",
                scene.findEntityByName("PR-snowman") == existing_snowman &&
                    scene.getSnowman(existing_snowman) != nullptr);
    expect_true("reused existing PR-fence_gate",
                scene.findEntityByName("PR-fence_gate") == existing_gate &&
                    scene.getGate(existing_gate) != nullptr);

    tickFebruaryWorldContent(scene, 0.016f, false);
    expect_true("PindaKid picks up branch despite decoy Pinda",
                getFebruaryCollectibleState(scene, 11) == 1);

    expect_true("gate blocker active before open",
                scene.isActiveInHierarchy(gate_col));
    expect_true("bridge opens reused gate",
                setFebruaryGateOpened(scene, true));
    expect_true("gate blocker deactivated after open",
                !scene.isActiveInHierarchy(gate_col));

    scene.clear();
    ObjectDB::clear();
  }

  {
    // Real clip GUID bound via AssetRegistry: bird AnimationPlayer must have the
    // asset clip resolver wired so AnimationPlayer::resolveClip loads the clip.
    const auto tmp = std::filesystem::temp_directory_path() /
                     "blunder-february-bird-resolver";
    std::filesystem::remove_all(tmp);
    std::filesystem::create_directories(tmp / "Assets" / "Animations");

    const eastl::string clip_guid = "bird-eat-real-guid-0001";
    const eastl::string desc_vp = "assets/Animations/LOOP-bird-eat.animation.yaml";
    const eastl::string data_vp = "assets/Animations/LOOP-bird-eat.clip.yaml";

    AnimationClipAssetDescriptor desc{};
    desc.guid = clip_guid;
    desc.source = data_vp;
    {
      std::ofstream out(
          (tmp / "Assets" / "Animations" / "LOOP-bird-eat.animation.yaml")
              .string());
      out << AssetYaml::serializeAnimationClipDescriptor(desc).c_str();
    }

    AnimationClipData clip_data{};
    clip_data.name = "LOOP-bird-eat";
    clip_data.duration = 1.75f;
    {
      std::ofstream out(
          (tmp / "Assets" / "Animations" / "LOOP-bird-eat.clip.yaml").string());
      out << AssetYaml::serializeAnimationClipData(clip_data).c_str();
    }

    auto fs = eastl::make_shared<FileSystem>();
    FileSystemInitInfo fs_info{};
    fs_info.project_root = tmp;
    fs->initialize(fs_info);

    auto registry = eastl::make_shared<AssetRegistry>();
    registry->initialize(fs.get());
    expect_true("register real bird clip guid",
                registry->registerAsset(clip_guid, desc_vp));

    auto asset_manager = eastl::make_shared<AssetManager>();
    AssetManagerInitInfo am_info{};
    am_info.file_system = fs.get();
    asset_manager->initialize(am_info);

    g_runtime_global_context.m_file_system = fs;
    g_runtime_global_context.m_asset_registry = registry;
    g_runtime_global_context.m_asset_manager = asset_manager;

    SceneInstance scene;
    const EntityId choc = scene.createEntity(
        "Chocomel", Vec3(-2.0f, -2.5f, 0.0f), glm::identity<Quat>(), Vec3(1));
    scene.addGroup(choc, "Chocomel");
    scene.tick(0.0f);

    ensureFebruaryWorldContent(scene);

    const EntityId bird_id = scene.findEntityByName("bird_01");
    Object* bird_obj = isValid(bird_id) ? scene.findBoundObject(bird_id) : nullptr;
    AnimationPlayer* bird_player =
        bird_obj != nullptr ? bird_obj->getAnimationPlayer() : nullptr;
    expect_true("bird player exists for real asset test", bird_player != nullptr);
    if (bird_player != nullptr) {
      eastl::string bound_guid;
      expect_true("bird bound real registry guid",
                  bird_player->getClipGuid("LOOP-bird-eat", bound_guid) &&
                      bound_guid == clip_guid);
      const AnimationClipData* resolved =
          bird_player->resolveClipForName("LOOP-bird-eat");
      expect_true("bird player resolves real clip via wired resolver",
                  resolved != nullptr &&
                      resolved->duration > 1.74f && resolved->duration < 1.76f);
      expect_true("bird player can play resolved real clip",
                  bird_player->play("LOOP-bird-eat"));
    }

    scene.clear();
    ObjectDB::clear();
    asset_manager->shutdown();
    registry->shutdown();
    fs->shutdown();
    g_runtime_global_context.m_asset_manager.reset();
    g_runtime_global_context.m_asset_registry.reset();
    g_runtime_global_context.m_file_system.reset();
    std::filesystem::remove_all(tmp);
  }

  {
    const auto tmp =
        std::filesystem::temp_directory_path() / "blunder-february-sidecar";
    std::filesystem::remove_all(tmp);
    std::filesystem::create_directories(tmp / "project");
    {
      std::ofstream json((tmp / "player.json").string());
      json << "{\"projectRoot\":\"project\",\"scene\":\"assets/Scenes/"
              "se-world.scene.asset\"}\n";
    }
    const auto exe = tmp / "engine_player.exe";
    {
      std::ofstream out(exe.string());
      out << "x";
    }
    std::vector<std::string> args = {exe.string()};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("sidecar launch ok", opts.ok);
    expect_true("sidecar scene",
                opts.scene == "assets/Scenes/se-world.scene.asset");
    expect_true("sidecar root is project",
                opts.project_root.filename() == "project");
    std::filesystem::remove_all(tmp);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("february_world_content_test: all passed\n");
  Blunder::g_runtime_global_context.m_logger_system.reset();
  return 0;
}
