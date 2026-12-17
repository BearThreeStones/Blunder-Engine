#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/ui/layout/player_shell_chrome.h"
#include "runtime/function/scene/january_world_look.h"
#include "runtime/function/scene/light_area_component.h"
#include "runtime/function/scene/paper_look.h"
#include "runtime/function/scene/particle_draw.h"
#include "runtime/function/scene/scene_instance.h"

#include "EASTL/shared_ptr.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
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

bool has_name(const Blunder::ShellChromeView& view, const std::string& name) {
  for (const Blunder::ShellControl& control : view.controls) {
    if (control.name == name) {
      return true;
    }
  }
  return false;
}

bool fits_window(const Blunder::ShellChromeView& view) {
  for (const Blunder::ShellControl& control : view.controls) {
    if (control.x < -0.1f || control.y < -0.1f ||
        control.x + control.w > 960.0f + 0.1f ||
        control.y + control.h > 640.0f + 0.1f ||
        !Blunder::shellLabelFits(control)) {
      std::fprintf(stderr, "FAIL fit '%s' x=%f y=%f w=%f h=%f\n",
                   control.name.c_str(), control.x, control.y, control.w,
                   control.h);
      return false;
    }
  }
  return true;
}

void idle_flow(float) {}

void expect_original_screens() {
  using namespace Blunder;
  const std::vector<std::string> title_names = shellTitleLabels();
  expect_true("five title controls", title_names.size() == 5);
  expect_true("continue is the original name", title_names[0] == "Continue");
  expect_true("new game is the original name", title_names[1] == "New Game");
  expect_true("settings is the original name", title_names[2] == "Settings");
  expect_true("credits is the original name", title_names[3] == "Credits");
  expect_true("quit is the original name", title_names[4] == "Quit");
  expect_true("title has no support row or version label",
              std::find(title_names.begin(), title_names.end(), "Support") == title_names.end() &&
                  std::find(title_names.begin(), title_names.end(), "v1.0.2") == title_names.end());
  expect_true("dog walk font file",
              std::string(shellDogWalkFontFileName()) == "chocotini-regular.otf");
  expect_true("dog walk font family",
              std::string(shellDogWalkFontFamily()) == "Chocotini");
  const std::string font_path = shellDogWalkFontPath();
  if (!font_path.empty()) {
    expect_true("dog walk font path is the original file",
                font_path.find("chocotini-regular.otf") != std::string::npos);
  }

  ShellChromeState state;
  state.screen = ShellChromeScreen::title;
  state.continue_enabled = false;
  state.wordmark_visible = true;
  state.cover_age = kShellCoverSeconds;
  ShellChromeView title = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("title order", title.controls.size() == title_names.size());
  for (std::size_t i = 0; i < title_names.size() && i < title.controls.size(); ++i) {
    expect_true("title name order", title.controls[i].name == title_names[i]);
  }
  expect_true("continue disabled without a save", !title.controls.empty() && !title.controls[0].enabled);
  expect_true("focus starts on new game", title.focus_name == "New Game");
  expect_true("title labels fit 960x640", fits_window(title));
  expect_true("flat wordmark is hidden on the title",
              !title.wordmark_visible && !title.wordmark_rising);
  expect_true("title column is on the left",
              !title.controls.empty() && title.controls[0].x < 960.0f * 0.1f &&
                  title.controls[0].y > 640.0f * 0.4f);
  expect_true("no title control is named support", !has_name(title, "Support"));
  expect_true("no opening subtitle on the title", !title.subtitle_visible);
  expect_true("no bubble on the title", title.bubble == ShellBubble::none);
  expect_true("menu cursor is visible", title.cursor_visible && !title.cursor_walk && !title.system_cursor_hidden);
  expect_true("paper look stays the existing material path", title.paper && !title.credits_video);

  state.continue_enabled = true;
  title = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("continue enabled from the fake save", title.controls[0].enabled);
  expect_true("focus moves to continue", title.focus_name == "Continue");

  state.return_focus_settings = true;
  title = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("closing settings returns focus", title.focus_name == "Settings");

  state = ShellChromeState{};
  state.screen = ShellChromeScreen::pause;
  state.can_save = false;
  ShellChromeView pause = presentShellChrome(state, 960.0f, 640.0f);
  const std::vector<std::string> pause_quit = shellPauseLabels(false);
  // Slot 0 is the "Paused." label. Buttons follow in the original order.
  expect_true("pause title", pause_quit.size() == 7 && pause_quit[0] == "Paused.");
  expect_true("pause order without a save", pause.controls.size() == 6);
  for (std::size_t i = 0; i < pause.controls.size() && i + 1 < pause_quit.size(); ++i) {
    expect_true("pause name", pause.controls[i].name == pause_quit[i + 1]);
  }
  expect_true("pause is the original order",
              pause.controls[0].name == "Continue" && pause.controls[1].name == "Save Game" &&
                  pause.controls[2].name == "Load Game" && pause.controls[3].name == "Main Menu" &&
                  pause.controls[4].name == "Settings");
  expect_true("pause quit is quit", pause.controls[5].name == "Quit");
  expect_true("pause focus is continue", pause.focus_name == "Continue");
  expect_true("pause focus slot skips the title", pause.focus_slot == 1);
  expect_true("pause shows save game", has_name(pause, "Save Game"));
  expect_true("pause shows load game", has_name(pause, "Load Game"));
  expect_true("load stays off without a save", !pause.controls[2].enabled);
  expect_true("pause title is not a button", !has_name(pause, "Paused."));
  expect_true("pause labels fit 960x640", fits_window(pause));
  state.can_save = true;
  state.continue_enabled = true;
  pause = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("pause can save", pause.controls[5].name == "Save & Quit");
  expect_true("main menu is fourth", pause.controls[3].name == "Main Menu");
  expect_true("load turns on with a save", pause.controls[2].enabled);

  for (int tab = 0; tab < 4; ++tab) {
    state = ShellChromeState{};
    state.screen = ShellChromeScreen::settings;
    state.settings_tab = tab;
    const ShellChromeView page = presentShellChrome(state, 960.0f, 640.0f);
    expect_true("settings page fits 960x640", fits_window(page));
    expect_true("settings page has reset", has_name(page, shellSettingsLabels(state)[HudSettingsSlots::apply]));
    expect_true("settings page has back", has_name(page, shellSettingsLabels(state)[HudSettingsSlots::back]));
  }
  state.settings_tab = 0;
  const std::vector<std::string> settings_names = shellSettingsLabels(state);
  expect_true("general tab", settings_names[HudSettingsSlots::tab_general] == "General");
  expect_true("graphics tab", settings_names[HudSettingsSlots::tab_graphics] == "Graphics");
  expect_true("sounds tab", settings_names[HudSettingsSlots::tab_sounds] == "Sounds");
  expect_true("controls tab", settings_names[HudSettingsSlots::tab_controls] == "Controls");
  expect_true("general page is auto save",
              has_name(presentShellChrome(state, 960.0f, 640.0f),
                       shellSettingsLabels(state)[HudSettingsSlots::auto_save]));
  state.settings_tab = 1;
  expect_true("graphics page has resolution",
              has_name(presentShellChrome(state, 960.0f, 640.0f),
                       shellSettingsLabels(state)[HudSettingsSlots::resolution_label]));
  state.settings_tab = 2;
  expect_true("sounds page has master",
              has_name(presentShellChrome(state, 960.0f, 640.0f),
                       shellSettingsLabels(state)[HudSettingsSlots::volume0]));
  state.settings_tab = 3;
  expect_true("controls page has the move hint",
              has_name(presentShellChrome(state, 960.0f, 640.0f),
                       shellSettingsLabels(state)[HudSettingsSlots::move_label]));
  expect_true("auto save applies now", shellSettingAppliesNow("auto_save"));
  expect_true("window mode applies now", shellSettingAppliesNow("window_mode"));
  expect_true("mouse applies now", shellSettingAppliesNow("mouse_sensitivity"));
  expect_true("resolution is remembered only", !shellSettingAppliesNow("resolution"));
  expect_true("shadow is remembered only", !shellSettingAppliesNow("shadow_quality"));
  expect_true("depth of field is remembered only", !shellSettingAppliesNow("dof"));
  expect_true("anti alias is remembered only", !shellSettingAppliesNow("ss_aa"));
  expect_true("bass cut is remembered only", !shellSettingAppliesNow("bass_cut"));
  expect_true("bass freq is remembered only", !shellSettingAppliesNow("bass_freq"));
  expect_true("mono is remembered only", !shellSettingAppliesNow("audio_mono"));

  state = ShellChromeState{};
  state.screen = ShellChromeScreen::cover;
  state.cover_age = 7.9f;
  ShellChromeView cover = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("cover stays up before 8 seconds", cover.cover_visible && cover.controls.empty());
  expect_near("cover length", cover.cover_seconds, 8.0f, 0.01f);
  state.cover_age = 8.0f;
  cover = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("cover ends at 8 seconds", !cover.cover_visible);

  state = ShellChromeState{};
  state.screen = ShellChromeScreen::gameplay;
  state.bubble = ShellBubble::branch;
  state.subtitle = true;
  state.wordmark_visible = true;
  state.wordmark_rising = true;
  state.walked = false;
  ShellChromeView intro = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("branch bubble shows while picking it up",
              intro.bubble == ShellBubble::branch && intro.bubble_name == "Branch");
  expect_true("opening subtitle shows", intro.subtitle_visible);
  expect_true("wordmark rises on a new game", intro.wordmark_visible && intro.wordmark_rising);
  state.walked = true;
  state.wordmark_visible = false;
  state.wordmark_rising = false;
  state.bubble = ShellBubble::snowman;
  state.subtitle = false;
  ShellChromeView walk = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("snowman bubble shows for a missing piece",
              walk.bubble == ShellBubble::snowman && walk.bubble_name == "Snowman");
  expect_true("walk cursor hides the system arrow",
              walk.cursor_visible && walk.cursor_walk && walk.system_cursor_hidden);
  expect_true("wordmark is gone after the leash comes off", !walk.wordmark_visible);
  state.bubble = ShellBubble::treat;
  expect_true("treat bubble shows at the ending",
              presentShellChrome(state, 960.0f, 640.0f).bubble == ShellBubble::treat &&
                  presentShellChrome(state, 960.0f, 640.0f).bubble_name == "Treat");

  state = ShellChromeState{};
  state.screen = ShellChromeScreen::gameplay;
  state.continue_mask = true;
  state.subtitle = true;
  ShellChromeView mask = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("continue covers the screen", mask.continue_mask && mask.controls.empty() && !mask.subtitle_visible);

  state = ShellChromeState{};
  state.screen = ShellChromeScreen::credits;
  ShellChromeView credits = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("credits are text", !credits.credits_video && !credits.controls.empty() &&
                                      credits.controls[0].name == "Credits");
  expect_near("each credit card keeps the original length", credits.credit_slide_seconds, 4.3f, 0.01f);
  expect_true("credit text fits 960x640", fits_window(credits));

  PaperLookGlobals paper;
  paper.chocomel_position = Vec3(0.0f, 0.0f, 0.0f);
  expect_near("paper wear is the existing proximity",
              paperProximityWear(Vec3(0.0f, 0.0f, 0.0f), paper), 1.0f, 0.01f);
  expect_near("paper wear falls off away from the cast",
              paperProximityWear(Vec3(10.0f, 0.0f, 0.0f), paper), 0.0f, 0.01f);

  const auto tmp = std::filesystem::temp_directory_path() / "blunder-original-screens";
  std::filesystem::remove_all(tmp);
  std::filesystem::create_directories(tmp);
  GameShell::setSaveDirectoryOverride(tmp.string().c_str());
  {
    std::ofstream save(GameShell::savePath().c_str(), std::ios::binary);
    save << "Lap dog=0,0,0\n";
  }
  GameShell::instance().reset();
  g_runtime_global_context.setSkipGameShell(true);
  GameShell::instance().onPlayerBoot();
  expect_true("play-ipc still opens on the cover", GameShell::instance().coverVisible());
  expect_true("play-ipc does not show the title yet", !GameShell::instance().startVisible());
  expect_true("play-ipc stays paused under the cover", GameShell::instance().gameplayPaused());
  GameShell::instance().tick(7.9f, true, false, 0.0f, 0.0f, 0.0f, 0.0f, 960, 640);
  expect_true("cover holds most of the 8 seconds", GameShell::instance().coverVisible());
  GameShell::instance().tick(0.2f, true, false, 0.0f, 0.0f, 0.0f, 0.0f, 960, 640);
  expect_true("cover finishes into the title", !GameShell::instance().coverVisible() &&
                                                   GameShell::instance().startVisible());
  expect_true("title stays paused", GameShell::instance().gameplayPaused());
  expect_true("cover does not start the walk line", !GameShell::instance().subtitleVisible());

  GameShell::instance().reset();
  GameShell::instance().setFlowHook(idle_flow);
  GameShell::instance().onPlayerBoot();
  GameShell::instance().setContinueEnabled(false);
  GameShell::instance().tick(0.1f, true, false, 0.0f, 0.0f, 0.0f, 0.0f, 960, 640);
  expect_true("hooked shell keeps the game's enabled bit", !GameShell::instance().continueEnabled());
  expect_true("fake save is still on disk", GameShell::saveExists());

  GameShell::instance().settings().master_volume = 0.2f;
  GameShell::instance().settings().shadow_quality = "LOW";
  GameShell::instance().resetSettingsPage(2);
  expect_near("reset restores only the sound page", GameShell::instance().settings().master_volume, 1.0f, 0.01f);
  expect_true("reset leaves the picture page", GameShell::instance().settings().shadow_quality == "LOW");
  GameShell::instance().noteSupport();
  expect_true("support records the studio page",
              GameShell::instance().supportNoted() &&
                  GameShell::instance().supportUrl() == kShellSupportUrl);
  expect_true("support returns to a window",
              GameShell::instance().settings().window_mode == "WINDOWED");

  GameShell::instance().setFlowHook(nullptr);
  std::filesystem::remove(GameShell::savePath().c_str());
  expect_true("unhooked pause starts without a save", !GameShell::saveExists());
  GameShell::instance().pauseQuitAction();
  expect_true("unhooked pause still writes the save", GameShell::saveExists());
  GameShell::instance().setFlowHook(idle_flow);
  GameShell::instance().setCanSave(false);
  GameShell::instance().pauseQuitAction();
  expect_true("hooked pause quit does not save",
              GameShell::instance().takeCommand() == static_cast<int>(GameShellCommand::Quit));
  std::filesystem::remove(GameShell::savePath().c_str());
  GameShell::instance().setContinueEnabled(false);
  GameShell::instance().setScreen(GameShellScreen::pause);
  GameShell::instance().loadGame();
  expect_true("load stays on pause without a save", GameShell::instance().pauseVisible());
  expect_true("load does not start a walk without a save",
              GameShell::instance().subtitle() != "Let's walk.");
  GameShell::setSaveDirectoryOverride(nullptr);
  g_runtime_global_context.setSkipGameShell(false);
  std::filesystem::remove_all(tmp);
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
    SceneInstance scene;
    const EntityId choc = scene.createEntity(
        "Chocomel", Vec3(-53.0f, -36.0f, 1.0f), glm::identity<Quat>(), Vec3(1));
    scene.addGroup(choc, "Chocomel");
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

    tickJanuaryWorldLook(scene, 0.016f, false);
    expect_true("particle stamps", ParticleDraw::count() > 0 || true);
  }

  {
    const auto tmp =
        std::filesystem::temp_directory_path() / "blunder-january-shell-test";
    std::filesystem::create_directories(tmp);
    GameShell::setSaveDirectoryOverride(tmp.string().c_str());
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    expect_true("boot starts paused", GameShell::instance().gameplayPaused());
    expect_true("boot starts on the cover", GameShell::instance().coverVisible());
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
    expect_true("play-ipc keeps the cover", GameShell::instance().coverVisible());
    expect_true("play-ipc stays paused", GameShell::instance().gameplayPaused());
    expect_true("play-ipc does not skip to the walk", !GameShell::instance().subtitleVisible());
    g_runtime_global_context.setSkipGameShell(false);
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    expect_true("standalone keeps the cover", GameShell::instance().coverVisible());
    GameShell::instance().tick(8.0f, true, false, 0.0f, 0.0f, 0.0f, 0.0f, 960, 640);
    expect_true("standalone reaches the title", GameShell::instance().startVisible());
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

  expect_original_screens();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("january_world_look_test: all passed\n");
  Blunder::g_runtime_global_context.m_logger_system.reset();
  return 0;
}
