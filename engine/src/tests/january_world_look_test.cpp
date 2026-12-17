#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/clustered/froxel_grid.h"
#include "runtime/function/render/slang/shader_resource_layout.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/january_world_look.h"
#include "runtime/function/scene/light_area_component.h"
#include "runtime/function/scene/localization.h"
#include "runtime/function/scene/paper_look.h"
#include "runtime/function/scene/particle_draw.h"
#include "runtime/function/scene/scene_instance.h"

#include "EASTL/shared_ptr.h"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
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
    Vec3 near_albedo{0.0f};
    float near_rough = 0.0f;
    Vec3 far_albedo{0.0f};
    float far_rough = 0.0f;
    applyPaperSurfaceLook(Vec3(0.25f, 0.35f, 0.45f), 0.4f,
                          Vec3(0.0f, 0.0f, 0.5f), globals, near_albedo,
                          near_rough);
    applyPaperSurfaceLook(Vec3(0.25f, 0.35f, 0.45f), 0.4f,
                          Vec3(5.0f, 0.0f, 0.5f), globals, far_albedo,
                          far_rough);
    expect_true("paper wear lifts roughness near actor",
                near_rough > far_rough + 0.12f);
    expect_true("paper wear shifts albedo toward cream fiber near actor",
                near_albedo.r > far_albedo.r + 0.08f);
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

    // Runtime light_area zoning apply path: entering LightAreaClearingEntrance
    // must turn on and brighten its child spots, and leaving must dim them off.
    const EntityId clearing_spot = scene.findEntityByName("LightClearingEntrance");
    expect_true("clearing entrance spot exists", isValid(clearing_spot));
    if (isValid(clearing_spot)) {
      // Move both actors far outside LightAreaClearingEntrance and drain fade.
      scene.setTransform(choc, Vec3(0.0f, 0.0f, 1.0f), glm::identity<Quat>(),
                         Vec3(1));
      scene.setTransform(pinda_kid, Vec3(1.0f, 0.0f, 1.0f),
                         glm::identity<Quat>(), Vec3(1));
      scene.ensureWorldMatrices();
      for (int i = 0; i < 40; ++i) {
        tickJanuaryWorldLook(scene, 0.05f, false);
      }
      const LightComponent* outside_light = scene.getLight(clearing_spot);
      expect_true("spot dimmed off outside its light_area",
                  outside_light != nullptr && !outside_light->enabled &&
                      outside_light->intensity < 1e-3f);

      // Move Chocomel into LightAreaClearingEntrance volume (-56.07, -56.33, 1.84).
      scene.setTransform(choc, Vec3(-56.07f, -56.33f, 1.84f),
                         glm::identity<Quat>(), Vec3(1));
      scene.ensureWorldMatrices();
      for (int i = 0; i < 30; ++i) {
        tickJanuaryWorldLook(scene, 0.05f, false);
      }
      const LightComponent* inside_light = scene.getLight(clearing_spot);
      expect_true("spot enabled and brightened inside its light_area",
                  inside_light != nullptr && inside_light->enabled &&
                      inside_light->intensity > 1.0f);

      // Verify a follow camera 12m away keeps active nearby spots in clustered list.
      const Vec3 follow_cam(-56.07f, -68.33f, 8.0f);
      EvaluatedLight clustered[k_max_clustered_lights];
      const size_t clustered_n = buildClusteredPointSpotList(
          scene, clustered, k_max_clustered_lights, &follow_cam);
      bool found_clearing = false;
      for (size_t i = 0; i < clustered_n; ++i) {
        if (clustered[i].entity_id == clearing_spot) {
          found_clearing = true;
          break;
        }
      }
      expect_true("follow camera 12m back keeps active clearing spot",
                  found_clearing);
    }
    resetJanuaryWorldLook();
  }

  {
    Localization& loc = Localization::instance();
    loc.reset();
    expect_true("en table populated", loc.entryCount("en") >= 25);
    expect_true("en ui.new_game lookup",
                std::string(loc.tr("ui.new_game")) == "New Game");
    expect_true("en sub.lets_walk lookup",
                std::string(loc.tr("sub.lets_walk")) == "Let's walk.");
    expect_true("load custom table",
                loc.loadTableFromText("test_loc",
                                      "# comment\nui.new_game = Start Walk\n"));
    loc.setLocale("test_loc");
    expect_true("custom locale overrides key",
                std::string(loc.tr("ui.new_game")) == "Start Walk");
    expect_true("custom locale falls back to en",
                std::string(loc.tr("ui.settings")) == "Settings");
    expect_true("unknown key passes through",
                std::string(loc.tr("missing.key")) == "missing.key");
    loc.reset();
  }

  {
    const auto tmp =
        std::filesystem::temp_directory_path() / "blunder-january-shell-test";
    std::filesystem::remove_all(tmp);
    std::filesystem::create_directories(tmp);
    GameShell::setSaveDirectoryOverride(tmp.string().c_str());
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    expect_true("boot starts paused", GameShell::instance().gameplayPaused());
    expect_true("start overlay", GameShell::instance().startVisible());
    GameShell::instance().settings().master_volume = 0.4f;
    GameShell::instance().settings().window_mode = "BORDERLESS";
    GameShell::instance().settings().auto_save = false;
    GameShell::instance().settings().dof_enabled = false;
    GameShell::instance().settings().resolution_x = 1600;
    GameShell::instance().settings().resolution_y = 900;
    GameShell::instance().applySettings();
    expect_true("apply writes pending_settings_reload marker",
                std::filesystem::exists(
                    GameShell::pendingSettingsReloadPath().c_str()));
    std::filesystem::remove(GameShell::pendingSettingsReloadPath().c_str());
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    expect_near("persist volume",
                GameShell::instance().settings().master_volume, 0.4f, 0.01f);
    expect_true("persist window mode",
                GameShell::instance().settings().window_mode == "BORDERLESS");
    expect_true("persist auto_save", !GameShell::instance().settings().auto_save);
    expect_true("persist dof_enabled", !GameShell::instance().settings().dof_enabled);
    expect_true("persist resolution",
                GameShell::instance().settings().resolution_x == 1600 &&
                    GameShell::instance().settings().resolution_y == 900);
    GameShell::instance().resetSettingsToDefaults();
    expect_true("reset defaults writes pending_settings_reload marker",
                std::filesystem::exists(
                    GameShell::pendingSettingsReloadPath().c_str()));
    expect_true("reset defaults restores dof and auto_save",
                GameShell::instance().settings().auto_save &&
                    GameShell::instance().settings().dof_enabled);
    // CRLF settings.cfg written by managed GameSettings.Save() on Windows.
    {
      std::ofstream crlf_out(GameShell::settingsPath().c_str(),
                             std::ios::binary | std::ios::trunc);
      crlf_out << "auto_save=0\r\ndof=0\r\nwindow_mode=FULLSCREEN\r\n";
    }
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    expect_true("crlf auto_save=0 parsed",
                !GameShell::instance().settings().auto_save);
    expect_true("crlf dof=0 parsed",
                !GameShell::instance().settings().dof_enabled);
    expect_true("crlf window_mode parsed",
                GameShell::instance().settings().window_mode == "FULLSCREEN");
    GameShell::instance().resetSettingsToDefaults();
    GameShell::instance().newGame();
    expect_true("new game unpauses", !GameShell::instance().gameplayPaused());
    GameShell::instance().tick(0.5f, true, false, 0.0f, 0.0f, 100.0f, 200.0f,
                               1280, 720);
    expect_true("cursor animates on tick",
                GameShell::instance().cursorX() == 100.0f &&
                    GameShell::instance().cursorY() == 200.0f &&
                    GameShell::instance().cursorFrame() >= 0 &&
                    GameShell::instance().cursorFrame() <= 3);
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
    expect_true("save writes pending_manual_save marker",
                std::filesystem::exists(
                    GameShell::pendingManualSavePath().c_str()));
    expect_true("save subtitle visible",
                GameShell::instance().subtitleVisible());
    // Simulate managed Persist writing savegame_0.save so saveExists/loadGame work.
    {
      std::ofstream save_out(GameShell::savePath().c_str());
      save_out << "GameStatus gate=0\n";
    }
    expect_true("save exists after managed write", GameShell::saveExists());
    GameShell::instance().quitToMenu();
    expect_true("continue enabled after save",
                GameShell::instance().continueEnabled());
    GameShell::instance().loadGame();
    expect_true("load writes pending_continue marker",
                std::filesystem::exists(
                    GameShell::pendingContinuePath().c_str()));
    GameShell::setSaveDirectoryOverride(nullptr);
    std::filesystem::remove_all(tmp);
  }

  {
    // Deferred world display transform: tonemapAgx outputs linear color, so
    // finalizeWorldDisplay must apply linearToSrgb before sampleWorldLut3D
    // and return display sRGB without double-encoding the Reinhard path or
    // altering lookFlags ranges.
    const std::filesystem::path shader_path =
        std::filesystem::exists("engine/shaders/deferred_lighting.slang")
            ? std::filesystem::path("engine/shaders/deferred_lighting.slang")
            : (std::filesystem::path(__FILE__)
                   .parent_path()
                   .parent_path()
                   .parent_path() /
               "shaders" / "deferred_lighting.slang");
    std::ifstream shader_in(shader_path);
    std::ostringstream shader_buf;
    shader_buf << shader_in.rdbuf();
    const std::string shader_src = shader_buf.str();
    const std::size_t fn_pos = shader_src.find("float3 finalizeWorldDisplay(");
    const std::size_t fn_end = fn_pos != std::string::npos
                                   ? shader_src.find("\n}", fn_pos)
                                   : std::string::npos;
    expect_true("deferred_lighting.slang defines finalizeWorldDisplay",
                fn_pos != std::string::npos && fn_end != std::string::npos);
    if (fn_pos != std::string::npos && fn_end != std::string::npos) {
      const std::string body = shader_src.substr(fn_pos, fn_end - fn_pos + 2);
      const std::size_t agx_srgb_pos = body.find("linearToSrgb(tonemapAgx(");
      const std::size_t reinhard_srgb_pos =
          body.find("linearToSrgb(tonemapReinhard(");
      const std::size_t lut_pos = body.find("sampleWorldLut3D(");
      expect_true("finalizeWorldDisplay encodes AgX to sRGB before LUT",
                  agx_srgb_pos != std::string::npos &&
                      lut_pos != std::string::npos && agx_srgb_pos < lut_pos);
      expect_true("finalizeWorldDisplay encodes Reinhard once without double-encoding",
                  reinhard_srgb_pos != std::string::npos &&
                      body.find("linearToSrgb(linearToSrgb(") ==
                          std::string::npos);
      expect_true("finalizeWorldDisplay keeps lookFlags range unchanged",
                  body.find("ubo.lookFlags.x > 0.5 || ubo.glowLut.w > 0.5") !=
                      std::string::npos);
    }

    SlangCompiler compiler;
    compiler.initialize();
    const SlangCompiler::GraphicsProgramResult lighting =
        compiler.compileGraphicsProgram(shader_path.generic_string().c_str());
    expect_true("deferred_lighting.slang compiles VS and FS SPIR-V",
                !lighting.vertex.spirv_code.empty() &&
                    !lighting.fragment.spirv_code.empty());
    uint32_t bindings[k_max_expected_descriptor_bindings];
    uint32_t sets[k_max_expected_descriptor_bindings];
    ShaderDescriptorKind kinds[k_max_expected_descriptor_bindings]{};
    uint32_t count = 0;
    fillDeferredLightingExpectedBindings(bindings, sets, &count, kinds);
    expect_true("deferred_lighting.slang descriptor layout intact",
                shaderResourceBindingsMatch(lighting.layout, bindings, count,
                                            sets, kinds));
    compiler.shutdown();
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("january_world_look_test: all passed\n");
  Blunder::g_runtime_global_context.m_logger_system.reset();
  return 0;
}
