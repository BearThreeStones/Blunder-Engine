#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/january_world_look.h"
#include "runtime/function/scene/light_area_component.h"
#include "runtime/function/scene/paper_look.h"
#include "runtime/function/scene/particle_draw.h"
#include "runtime/function/scene/scene_instance.h"

#include "EASTL/shared_ptr.h"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_near(const char* label, float actual, float expected,
                 float eps = 1e-3f) {
  if (std::fabs(actual - expected) > eps) {
    std::fprintf(stderr, "FAIL %s (got %f want %f)\n", label, actual, expected);
    ++g_failures;
  }
}

void ensureLogger() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

}  // namespace

int main() {
  using namespace Blunder;
  ensureLogger();

  {
    PaperLookGlobals globals;
    globals.chocomel_position = Vec3(0.0f, 0.0f, 0.0f);
    globals.pinda_position = Vec3(10.0f, 0.0f, 0.0f);
    expect_near("wear at chocomel",
                paperProximityWear(Vec3(0.0f, 0.0f, 1.0f), globals), 1.0f);
    expect_near("wear two metres out",
                paperProximityWear(Vec3(2.0f, 0.0f, 1.0f), globals), 0.0f);
    expect_near("wear one metre out",
                paperProximityWear(Vec3(1.0f, 0.0f, 1.0f), globals), 0.5f);
  }

  {
    LightAreaComponent area{};
    area.invert = false;
    area.fade_time = 1.0f;
    area.factor = 0.0f;
    tickLightAreaFactor(area, true, 0.5f);
    expect_near("fade half second", area.factor, 0.5f);
    expect_near("dim mix mid", dimmedLightEnergy(2.0f, 0.0f, 0.5f), 1.0f);
    LightAreaVolume volume{};
    volume.center = Vec3(0.0f, 0.0f, 1.0f);
    volume.radius = 2.0f;
    volume.half_height = 1.0f;
    area.volumes.push_back(volume);
    expect_true("inside cylinder",
                pointInLightArea(area, Vec3(0.5f, 0.5f, 1.2f)));
    expect_true("outside cylinder",
                !pointInLightArea(area, Vec3(3.0f, 0.0f, 1.0f)));
  }

  {
    resetJanuaryWorldLook();
    SceneInstance scene;
    const EntityId choc = scene.createEntity(
        "Chocomel", Vec3(-53.0f, -36.0f, 1.0f), glm::identity<Quat>(), Vec3(1));
    scene.addGroup(choc, "Chocomel");
    // Decoy dog skeleton empty named "Pinda" must never be picked over PindaKid.
    (void)scene.createEntity("Pinda", Vec3(999.0f, 999.0f, 0.0f),
                             glm::identity<Quat>(), Vec3(1));
    const EntityId pinda_kid = scene.createEntity(
        "PindaKid", Vec3(-51.0f, -36.0f, 1.0f), glm::identity<Quat>(), Vec3(1));
    scene.addGroup(pinda_kid, "Pinda");
    scene.tick(0.0f);
    ensureJanuaryWorldLook(scene);
    expect_true("marker", isValid(scene.findEntityByName("JanuaryWorldLook")));
    expect_true("environment Unique",
                pickEnvironment(scene) != nullptr &&
                    pickEnvironment(scene)->ssao_enabled &&
                    pickEnvironment(scene)->sky_enabled);
    int directionals = 0;
    int spots = 0;
    int negatives = 0;
    scene.forEachLight([&](EntityId, const LightComponent& light) {
      if (!light.enabled && light.type == LightType::directional) {
        return;
      }
      if (light.type == LightType::directional && light.enabled) {
        ++directionals;
      }
      if (light.type == LightType::spot) {
        ++spots;
        if (light.negative) {
          ++negatives;
        }
      }
    });
    expect_true("four directionals", directionals == 4);
    expect_true("138 spots", spots == 138);
    expect_true("negative spots present", negatives > 0);
    int areas = 0;
    scene.forEachLightArea([&](EntityId, const LightAreaComponent&) { ++areas; });
    expect_true("ten light areas", areas == 10);
    expect_true("sun entity", isValid(scene.findEntityByName("Sun")));
    expect_true("fog Unique",
                scene.getFog(scene.findEntityByName("JanuaryWorldLook")) !=
                    nullptr);
    expect_true("snow Unique",
                scene.getGpuParticle(scene.findEntityByName("JanuarySnow")) !=
                    nullptr);
    expect_true("pinda snow Unique",
                scene.getGpuParticle(
                    scene.findEntityByName("JanuarySnowPinda")) != nullptr);
    expect_true(
        "collision box",
        scene.getGpuParticleCollisionBox(
            scene.findEntityByName("JanuarySnowCollision")) != nullptr);
    expect_true("footprints Unique",
                scene.getMultiMesh(scene.findEntityByName("JanuaryFootprints")) !=
                    nullptr);

    GpuParticleCollisionBoxComponent box{};
    box.half_extents = Vec3(1.0f, 1.0f, 1.0f);
    GpuParticle particle{};
    particle.alive = true;
    particle.position = Vec3(0.0f, 0.0f, 0.0f);
    particle.velocity = Vec3(0.0f, 0.0f, -2.0f);
    resolveParticleBoxCollision(particle, Vec3(0.0f, 0.0f, 0.0f),
                                box.half_extents);
    expect_true("collision lifts particle", particle.position.z >= 0.99f);
    expect_true("collision bounces z", particle.velocity.z >= 0.0f);

    // Prime trackers, then walk both Chocomel and PindaKid forward across >0.35m.
    tickJanuaryWorldLook(scene, 0.016f, false);
    expect_near("paper pinda_position tracks PindaKid not skeleton empty",
                januaryPaperGlobals().pinda_position.x, -51.0f, 0.01f);
    scene.setTransform(choc, Vec3(-52.4f, -36.0f, 1.0f), glm::identity<Quat>(),
                       Vec3(1));
    scene.setTransform(pinda_kid, Vec3(-50.4f, -36.0f, 1.0f),
                       glm::identity<Quat>(), Vec3(1));
    scene.ensureWorldMatrices();
    tickJanuaryWorldLook(scene, 0.05f, false);
    int snow_alive = 0;
    int feet_active = 0;
    int collision_boxes = 0;
    queryJanuaryParticleStats(scene, snow_alive, feet_active, collision_boxes);
    expect_true("snow particles emitted while walking", snow_alive > 0);
    expect_true("footprints stamped for Chocomel and PindaKid",
                feet_active >= 2);
    expect_true("collision box present", collision_boxes >= 1);
    expect_true("particle stamps emitted to overlay", ParticleDraw::count() > 0);
    resetJanuaryWorldLook();
  }

  {
    const auto tmp =
        std::filesystem::temp_directory_path() / "blunder-january-shell-test";
    std::filesystem::create_directories(tmp);
    GameShell::setSaveDirectoryOverride(tmp.string().c_str());
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    expect_true("boot starts paused", GameShell::instance().gameplayPaused());
    expect_true("start overlay", GameShell::instance().startVisible());
    GameShell::instance().settings().master_volume = 0.4f;
    GameShell::instance().settings().window_mode = "BORDERLESS";
    GameShell::instance().applySettings();
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    expect_near("persist volume",
                GameShell::instance().settings().master_volume, 0.4f, 0.01f);
    expect_true("persist window mode",
                GameShell::instance().settings().window_mode == "BORDERLESS");
    GameShell::instance().newGame();
    expect_true("new game unpauses", !GameShell::instance().gameplayPaused());
    GameShell::instance().reset();
    g_runtime_global_context.setSkipGameShell(true);
    GameShell::instance().onPlayerBoot();
    expect_true("play-ipc skips start overlay", !GameShell::instance().startVisible());
    expect_true("play-ipc unpauses", !GameShell::instance().gameplayPaused());
    expect_true("play-ipc let's walk", GameShell::instance().subtitleVisible());
    g_runtime_global_context.setSkipGameShell(false);
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    expect_true("standalone keeps start overlay", GameShell::instance().startVisible());
    GameShell::instance().newGame();
    expect_true("standalone new game unpauses", !GameShell::instance().gameplayPaused());
    GameShell::instance().saveGame();
    expect_true("save exists", GameShell::saveExists());
    GameShell::instance().quitToMenu();
    expect_true("continue enabled after save",
                GameShell::instance().continueEnabled());
    GameShell::setSaveDirectoryOverride(nullptr);
    std::filesystem::remove_all(tmp);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("january_world_look_test: all passed\n");
  Blunder::g_runtime_global_context.m_logger_system.reset();
  return 0;
}
