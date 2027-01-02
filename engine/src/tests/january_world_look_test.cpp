#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/clustered/froxel_grid.h"
#include "runtime/function/render/slang/shader_resource_layout.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/ui/layout/player_shell_chrome.h"
#include "runtime/function/scene/scene_environment_particles.h"
#include "runtime/function/scene/light_area_component.h"
#include "runtime/function/scene/localization.h"
#include "runtime/function/scene/paper_look.h"
#include "runtime/function/scene/particle_draw.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/project/project_file.h"

#include "EASTL/shared_ptr.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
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
  expect_true("empty font family stays empty",
              resolveProjectUiFontFamily("").empty());
  expect_true("configured font family round-trips",
              resolveProjectUiFontFamily("CustomFamily") == "CustomFamily");
  expect_true("missing font path returns empty",
              resolveProjectUiFontPath("", "Resources/Fonts/missing.otf").empty());
  {
    const auto font_tmp =
        std::filesystem::temp_directory_path() / "blunder_project_font_test";
    std::filesystem::remove_all(font_tmp);
    const auto font_file = font_tmp / "Resources" / "Fonts" / "custom.otf";
    std::filesystem::create_directories(font_file.parent_path());
    {
      std::ofstream f(font_file, std::ios::binary);
      f << "OTF";
    }
    const std::string resolved =
        resolveProjectUiFontPath(font_tmp.string(), "Resources/Fonts/custom.otf");
    expect_true("existing relative font resolves",
                !resolved.empty() &&
                    resolved.find("Resources/Fonts/custom.otf") != std::string::npos);
    expect_true("missing relative font returns empty",
                resolveProjectUiFontPath(font_tmp.string(), "Resources/Fonts/none.otf").empty());
    std::filesystem::remove_all(font_tmp);
  }

  ShellChromeState state;
  state.screen = ShellChromeScreen::title;
  state.continue_enabled = false;
  state.wordmark_visible = true;
  state.cover_age = kShellCoverSeconds;
  ShellChromeView title = presentShellChrome(state, 960.0f, 640.0f);
  {
    ShellChromeState custom_cover;
    custom_cover.screen = ShellChromeScreen::cover;
    custom_cover.cover_seconds = 3.0f;
    custom_cover.cover_age = 2.9f;
    const ShellChromeView shown = presentShellChrome(custom_cover, 960.0f, 640.0f);
    expect_true("custom cover_seconds holds before elapsed", shown.cover_visible);
    expect_near("custom cover_seconds exported", shown.cover_seconds, 3.0f, 0.01f);
    custom_cover.cover_age = 3.1f;
    const ShellChromeView hidden = presentShellChrome(custom_cover, 960.0f, 640.0f);
    expect_true("custom cover_seconds hides after elapsed", !hidden.cover_visible);
  }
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
  expect_true("no bubble on the title", title.bubble_slot == kShellBubbleNone);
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
  expect_true("controls page default action label is Interact",
              shellSettingsLabels(state)[HudSettingsSlots::action_label] ==
                  "Interact");
  state.action_label = "Use / Speak";
  expect_true("controls page uses configured action label",
              shellSettingsLabels(state)[HudSettingsSlots::action_label] ==
                  "Use / Speak");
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
  ShellChromeView default_cover = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("neutral default cover hides immediately",
              !default_cover.cover_visible &&
                  std::fabs(default_cover.cover_seconds) < 0.01f);
  state.cover_seconds = 8.0f;
  state.cover_age = 7.9f;
  ShellChromeView cover = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("cover stays up before configured 8 seconds", cover.cover_visible && cover.controls.empty());
  expect_near("cover length", cover.cover_seconds, 8.0f, 0.01f);
  state.cover_age = 8.0f;
  cover = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("cover ends at configured 8 seconds", !cover.cover_visible);

  const std::vector<std::string> test_bubble_labels = {"Alpha", "Beta", "Gamma"};
  state = ShellChromeState{};
  state.screen = ShellChromeScreen::gameplay;
  state.bubble_slot = 1;
  state.bubble_labels = &test_bubble_labels;
  state.subtitle = true;
  state.wordmark_visible = true;
  state.wordmark_rising = true;
  state.walked = false;
  ShellChromeView intro = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("slot 1 bubble uses configured label",
              intro.bubble_slot == 1 && intro.bubble_name == "Alpha");
  expect_true("opening subtitle shows", intro.subtitle_visible);
  expect_true("wordmark rises on a new game", intro.wordmark_visible && intro.wordmark_rising);
  state.walked = true;
  state.wordmark_visible = false;
  state.wordmark_rising = false;
  state.bubble_slot = 2;
  state.subtitle = false;
  ShellChromeView walk = presentShellChrome(state, 960.0f, 640.0f);
  expect_true("slot 2 bubble uses configured label",
              walk.bubble_slot == 2 && walk.bubble_name == "Beta");
  expect_true("walk cursor hides the system arrow",
              walk.cursor_visible && walk.cursor_walk && walk.system_cursor_hidden);
  expect_true("wordmark is gone after the leash comes off", !walk.wordmark_visible);
  state.bubble_slot = 3;
  expect_true("slot 3 bubble uses configured label",
              presentShellChrome(state, 960.0f, 640.0f).bubble_slot == 3 &&
                  presentShellChrome(state, 960.0f, 640.0f).bubble_name == "Gamma");
  state.bubble_slot = 99;
  expect_true("out-of-range bubble slot resolves empty",
              presentShellChrome(state, 960.0f, 640.0f).bubble_name.empty());
  state.bubble_labels = nullptr;
  state.bubble_slot = 1;
  expect_true("unconfigured bubble labels resolve empty",
              presentShellChrome(state, 960.0f, 640.0f).bubble_name.empty());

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
  expect_near("neutral default credit slide length", credits.credit_slide_seconds, 4.0f, 0.01f);
  state.credit_slide_seconds = 4.3f;
  credits = presentShellChrome(state, 960.0f, 640.0f);
  expect_near("configured credit card keeps requested length", credits.credit_slide_seconds, 4.3f, 0.01f);
  expect_true("credit text fits 960x640", fits_window(credits));

  PaperLookGlobals paper;
  paper.wear_foci[0] = Vec3(0.0f, 0.0f, 0.0f);
  expect_near("paper wear is the existing proximity",
              paperProximityWear(Vec3(0.0f, 0.0f, 0.0f), paper), 1.0f, 0.01f);
  expect_near("paper wear falls off away from the cast",
              paperProximityWear(Vec3(10.0f, 0.0f, 0.0f), paper), 0.0f, 0.01f);

  const auto tmp = std::filesystem::temp_directory_path() / "blunder-original-screens";
  std::filesystem::remove_all(tmp);
  std::filesystem::create_directories(tmp);
  const auto prev_fs = g_runtime_global_context.m_file_system;
  {
    ProjectInfo cover_cfg;
    cover_cfg.name = "CoverProj";
    cover_cfg.root = tmp;
    cover_cfg.ui_theme.cover_seconds = 8.0f;
    cover_cfg.ui_theme.credit_slide_seconds = 4.3f;
    cover_cfg.ui_theme.support_url = "https://example.org/support";
    expect_true("write CoverProj config", writeProjectInfo(cover_cfg));
  }
  auto cover_fs = eastl::make_shared<FileSystem>();
  FileSystemInitInfo cover_fs_init;
  cover_fs_init.project_root = tmp;
  cover_fs->initialize(cover_fs_init);
  g_runtime_global_context.m_file_system = cover_fs;
  GameShell::setSaveDirectoryOverride(tmp.string().c_str());
  {
    std::ofstream save(GameShell::savePath().c_str(), std::ios::binary);
    save << "Actor pos=0,0,0\n";
  }
  GameShell::instance().reset();
  g_runtime_global_context.setSkipGameShell(true);
  GameShell::instance().onPlayerBoot();
  expect_true("play-ipc still opens on the cover", GameShell::instance().coverVisible());
  expect_true("play-ipc does not show the title yet", !GameShell::instance().startVisible());
  expect_true("play-ipc stays paused under the cover", GameShell::instance().gameplayPaused());
  GameShell::instance().tick(7.9f, true, false, 0.0f, 0.0f, 0.0f, 0.0f, 960, 640);
  expect_true("cover holds most of the configured 8 seconds", GameShell::instance().coverVisible());
  GameShell::instance().tick(0.2f, true, false, 0.0f, 0.0f, 0.0f, 0.0f, 960, 640);
  expect_true("cover finishes into the title", !GameShell::instance().coverVisible() &&
                                                   GameShell::instance().startVisible());
  expect_true("title stays paused", GameShell::instance().gameplayPaused());
  expect_true("cover does not start the walk line", !GameShell::instance().subtitleVisible());

  GameShell::instance().reset();
  GameShell::instance().setFlowHook(idle_flow);
  GameShell::instance().setScreen(GameShellScreen::pause);
  GameShell::instance().setScreen(GameShellScreen::settings);
  expect_true("setScreen(settings) from pause preserves settingsFromPause",
              GameShell::instance().settingsFromPause());
  expect_true("settings from pause freezes visual animations",
              !GameShell::instance().visualAnimationsActive());
  GameShell::instance().setScreen(GameShellScreen::start);
  GameShell::instance().setScreen(GameShellScreen::settings);
  expect_true("setScreen(settings) from start clears settingsFromPause",
              !GameShell::instance().settingsFromPause());
  expect_true("settings from start keeps visual animations active",
              GameShell::instance().visualAnimationsActive());
  GameShell::instance().playVideo("Assets/Videos/credits_making_of.mp4", false);
  expect_true("fullscreen video freezes visual animations",
              !GameShell::instance().visualAnimationsActive());
  GameShell::instance().stopVideo();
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
  expect_true("support records the configured url",
              GameShell::instance().supportNoted() &&
                  GameShell::instance().supportUrl() == "https://example.org/support");
  expect_true("support returns to a window",
              GameShell::instance().settings().window_mode == "WINDOWED");

  GameShell::instance().setFlowHook(nullptr);
  std::filesystem::remove(GameShell::savePath().c_str());
  expect_true("unhooked pause starts without a save", !GameShell::saveExists());
  GameShell::instance().pauseQuitAction();
  expect_true("unhooked pause still requests the save",
              GameShell::instance().hasPendingShellRequest(
                  GameShellRequest::ManualSave) &&
                  GameShell::instance().continueEnabled());
  GameShell::instance().ackShellRequest(
      static_cast<uint32_t>(GameShellRequest::ManualSave), true);
  GameShell::instance().setFlowHook(idle_flow);
  GameShell::instance().setScreen(GameShellScreen::pause);
  GameShell::instance().setScreen(GameShellScreen::settings);
  expect_true("setScreen(settings) from pause preserves settingsFromPause",
              GameShell::instance().settingsFromPause());
  expect_true("settings from pause freezes visual animations",
              !GameShell::instance().visualAnimationsActive());
  GameShell::instance().setScreen(GameShellScreen::start);
  GameShell::instance().setScreen(GameShellScreen::settings);
  expect_true("setScreen(settings) from start clears settingsFromPause",
              !GameShell::instance().settingsFromPause());
  expect_true("settings from start keeps visual animations active",
              GameShell::instance().visualAnimationsActive());
  GameShell::instance().playVideo("Assets/Videos/credits_making_of.mp4", false);
  expect_true("fullscreen video freezes visual animations",
              !GameShell::instance().visualAnimationsActive());
  GameShell::instance().stopVideo();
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
  g_runtime_global_context.m_file_system = prev_fs;
  std::filesystem::remove_all(tmp);
  expect_true("neutral default support url is empty",
              std::string(kShellSupportUrl).empty());
  expect_near("neutral default cover seconds is zero", kShellCoverSeconds, 0.0f, 0.01f);
  expect_near("neutral default credit slide seconds is four", kShellCreditSlideSeconds, 4.0f, 0.01f);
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
    globals.wear_foci[0] = Vec3(0.0f, 0.0f, 0.0f);
    globals.wear_foci[1] = Vec3(10.0f, 0.0f, 0.0f);
    expect_near("wear at primary focus",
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
    resetSceneEnvironmentAndParticles();
    const std::filesystem::path preset_tmp =
        std::filesystem::temp_directory_path() / "blunder-world-look-preset-test";
    std::filesystem::remove_all(preset_tmp);
    std::filesystem::create_directories(preset_tmp);
    const std::filesystem::path preset_path = preset_tmp / "preset.yaml";
    {
      std::ofstream preset_out(preset_path, std::ios::binary);
      preset_out << R"(environment:
  enabled: true
  sky_enabled: true
  ssao_enabled: true
  color_lut_path: "Resources/Textures/test_lut.png"
fog:
  enabled: true
  volumetric_enabled: true
  density: 0.015
  height_falloff: 0.25
  view_distance: 24.5
  albedo: [0.9, 0.7, 0.6]
  scattering_g: 0.2
light_areas:
  - name: "LightAreaEntrance"
    invert: false
    fade_time: 1.0
    dimming_target_factor: 0.0
  - name: "LightAreaGlobal"
    invert: true
    fade_time: 2.0
    dimming_target_factor: 0.5
area_volumes:
  - area_name: "LightAreaEntrance"
    center: [-56.07, -56.33, 1.84]
    radius: 3.0
    half_height: 2.5
  - area_name: "LightAreaGlobal"
    center: [0.0, 0.0, 1.0]
    radius: 2.0
    half_height: 2.0
directionals:
  - name: "MainSun"
    parent_area: "LightAreaGlobal"
    position: [0.0, 0.0, 5.0]
    emit: [0.5, 0.5, -0.7071]
    color: [1.0, 0.95, 0.8]
    energy: 1.2
    shadows: true
    illuminate_and_shadows: true
  - name: "FillDir"
    parent_area: "LightAreaGlobal"
    position: [1.0, 0.0, 4.0]
    emit: [-0.3, 0.5, -0.8]
    color: [0.5, 0.7, 1.0]
    energy: 0.4
    shadows: false
    illuminate_and_shadows: false
spots:
  - name: "EntranceSpot"
    parent_area: "LightAreaEntrance"
    position: [-54.88, -58.26, 4.08]
    emit: [0.0, -0.326, -0.945]
    color: [0.85, 0.6, 0.25]
    energy: 9.0
    range: 8.0
    outer_cone_degrees: 37.0
    negative: false
  - name: "DarkenSpot"
    parent_area: "LightAreaGlobal"
    position: [-55.8, -56.6, 5.8]
    emit: [0.0, 0.0, -1.0]
    color: [1.0, 1.0, 1.0]
    energy: 3.0
    range: 10.0
    outer_cone_degrees: 30.0
    negative: true
)";
    }

    WorldLookPreset missing_preset{};
    expect_true("missing preset file fails cleanly",
                !loadWorldLookPresetFile(
                    (preset_tmp / "does_not_exist.yaml").string().c_str(),
                    missing_preset));
    WorldLookPreset bad_preset{};
    expect_true("invalid yaml text fails cleanly",
                !loadWorldLookPresetFromText("environment: [unclosed", bad_preset));

    WorldLookPreset preset{};
    expect_true("valid preset yaml loads",
                loadWorldLookPresetFile(preset_path.string().c_str(), preset));
    expect_true("preset parsed environment and fog",
                preset.has_environment && preset.has_fog &&
                    preset.environment.color_lut_path ==
                        "Resources/Textures/test_lut.png");
    expect_near("preset fog view_distance", preset.fog.view_distance, 24.5f,
                1e-3f);
    expect_true("preset counts match",
                preset.directionals.size() == 2 && preset.spots.size() == 2 &&
                    preset.light_areas.size() == 2 &&
                    preset.area_volumes.size() == 2);

    SceneInstance scene;
    const EntityId old_dir = scene.createEntity(
        "OldDir", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    LightComponent old_light{};
    old_light.type = LightType::directional;
    old_light.enabled = true;
    scene.setLight(old_dir, old_light);

    const EntityId actor_primary = scene.createEntity(
        "ActorPrimary", Vec3(-53.0f, -36.0f, 1.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    scene.setCharacterController(actor_primary, CharacterControllerComponent{});
    // Entity without CharacterControllerComponent must be ignored as a focus.
    (void)scene.createEntity("DecoyActor", Vec3(999.0f, 999.0f, 0.0f),
                             glm::identity<Quat>(), Vec3(1.0f));
    const EntityId actor_secondary = scene.createEntity(
        "ActorSecondary", Vec3(-51.0f, -36.0f, 1.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    scene.setCharacterController(actor_secondary, CharacterControllerComponent{});
    scene.tick(0.0f);

    applyWorldLookPreset(scene, preset);
    const LightComponent* old_dir_after = scene.getLight(old_dir);
    expect_true("existing directional disabled by preset",
                old_dir_after != nullptr && !old_dir_after->enabled);
    expect_true("preset marker created",
                isValid(scene.findEntityByName("WorldLookPreset")));
    expect_true("environment picked",
                pickEnvironment(scene) != nullptr &&
                    pickEnvironment(scene)->ssao_enabled &&
                    pickEnvironment(scene)->sky_enabled);
    expect_true("fog attached to preset marker",
                scene.getFog(scene.findEntityByName("WorldLookPreset")) !=
                    nullptr);

    int directionals = 0;
    int spots = 0;
    int negatives = 0;
    scene.forEachLight([&](EntityId, const LightComponent& light) {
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
    expect_true("two active directionals from preset", directionals == 2);
    expect_true("two spots from preset", spots == 2);
    expect_true("negative spot preserved", negatives == 1);
    int areas = 0;
    scene.forEachLightArea([&](EntityId, const LightAreaComponent&) { ++areas; });
    expect_true("two light areas from preset", areas == 2);
    expect_true("sun entity created", isValid(scene.findEntityByName("MainSun")));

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

    // Tick drives wear foci from active CharacterControllerComponent entities,
    // ignoring DecoyActor without a controller.
    tickSceneEnvironmentAndParticles(scene, 0.016f, false);
    const PaperLookGlobals globals = scenePaperLookGlobals();
    const bool matches_pair =
        (std::fabs(globals.wear_foci[0].x - (-53.0f)) < 0.01f &&
         std::fabs(globals.wear_foci[1].x - (-51.0f)) < 0.01f) ||
        (std::fabs(globals.wear_foci[0].x - (-51.0f)) < 0.01f &&
         std::fabs(globals.wear_foci[1].x - (-53.0f)) < 0.01f);
    expect_true("paper wear foci track active character controllers only",
                matches_pair);

    // Explicit wear focus override persists across ticks until reset.
    setScenePaperWearFocus(1, Vec3(12.0f, 3.0f, 0.0f));
    tickSceneEnvironmentAndParticles(scene, 0.016f, false);
    expect_near("manual wear focus override preserved",
                scenePaperLookGlobals().wear_foci[1].x, 12.0f, 0.01f);
    resetScenePaperLookGlobals();
    expect_near("reset clears wear focus",
                scenePaperLookGlobals().wear_foci[1].x, 0.0f, 0.01f);

    // Generic GPU particle emitter + collision box + MultiMesh stats/overlay.
    const EntityId box_id = scene.createEntity(
        "SimBox", Vec3(0.0f, 0.0f, -0.9f), glm::identity<Quat>(), Vec3(1.0f));
    GpuParticleCollisionBoxComponent sim_box{};
    sim_box.half_extents = Vec3(50.0f, 50.0f, 1.0f);
    scene.setGpuParticleCollisionBox(box_id, sim_box);

    const EntityId mesh_id = scene.createEntity(
        "SimMultiMesh", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    MultiMeshComponent mesh{};
    mesh.capacity = 32;
    mesh.life_duration = 12.0f;
    mesh.y_offset = 0.05f;
    stampMultiMesh(mesh, Vec3(-52.4f, -36.0f, 1.0f), 0.35f);
    stampMultiMesh(mesh, Vec3(-50.4f, -36.0f, 1.0f), 0.28f);
    scene.setMultiMesh(mesh_id, eastl::move(mesh));

    const EntityId extra = scene.createEntity(
        "CustomEmitter", Vec3(5.0f, 6.0f, 1.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    GpuParticleComponent extra_sys{};
    extra_sys.amount = 8;
    extra_sys.lifetime = 1.0f;
    extra_sys.collision_base_size = 0.4f;
    extra_sys.emitting = true;
    extra_sys.amount_ratio = 1.0f;
    ensureGpuParticleCapacity(extra_sys);
    scene.setGpuParticle(extra, eastl::move(extra_sys));

    tickSceneEnvironmentAndParticles(scene, 0.05f, false);
    int alive = 0;
    int mm_active = 0;
    int collision_boxes = 0;
    querySceneParticleStats(scene, alive, mm_active, collision_boxes);
    expect_true("generic particles emitted", alive > 0);
    expect_true("generic multimesh active", mm_active == 2);
    expect_true("collision box present", collision_boxes == 1);
    expect_true("particle stamps emitted to overlay", ParticleDraw::count() > 0);

    const GpuParticleComponent* extra_after = scene.getGpuParticle(extra);
    bool extra_size_ok = false;
    float first_age_1 = -1.0f;
    if (extra_after != nullptr) {
      for (const GpuParticle& p : extra_after->particles) {
        if (p.alive) {
          if (first_age_1 < 0.0f) {
            first_age_1 = p.age;
          }
          if (std::fabs(p.size - 0.8f) < 1e-4f) {
            extra_size_ok = true;
          }
        }
      }
    }
    expect_true("generic emitter uses configured base size", extra_size_ok);

    bool overlay_has_custom_size = false;
    for (const ParticleStamp& stamp : ParticleDraw::stamps()) {
      if (stamp.kind == 0 && std::fabs(stamp.size - 0.8f) < 1e-4f) {
        overlay_has_custom_size = true;
        break;
      }
    }
    expect_true("generic emitter stamps appear in overlay with configured size",
                overlay_has_custom_size);

    // Next tick advances existing particles by single dt (not doubled).
    tickSceneEnvironmentAndParticles(scene, 0.05f, false);
    const GpuParticleComponent* extra_after_2 = scene.getGpuParticle(extra);
    float first_age_2 = -1.0f;
    if (extra_after_2 != nullptr) {
      for (const GpuParticle& p : extra_after_2->particles) {
        if (p.alive) {
          first_age_2 = p.age;
          break;
        }
      }
    }
    expect_near("generic emitter advances by single dt",
                first_age_2 - first_age_1, 0.05f, 1e-4f);

    // Paused tick does not advance particle age.
    tickSceneEnvironmentAndParticles(scene, 0.1f, true);
    const GpuParticleComponent* extra_paused = scene.getGpuParticle(extra);
    float age_paused = -1.0f;
    if (extra_paused != nullptr) {
      for (const GpuParticle& p : extra_paused->particles) {
        if (p.alive) {
          age_paused = p.age;
          break;
        }
      }
    }
    expect_near("paused tick freezes particle age", age_paused, first_age_2,
                1e-4f);

    // Runtime light_area zoning: outside dims spot off; inside brightens it
    // and keeps it in the clustered spot list for a 12m follow camera.
    const EntityId entrance_spot = scene.findEntityByName("EntranceSpot");
    expect_true("entrance spot exists", isValid(entrance_spot));
    if (isValid(entrance_spot)) {
      scene.setTransform(actor_primary, Vec3(0.0f, 0.0f, 1.0f),
                         glm::identity<Quat>(), Vec3(1.0f));
      scene.setTransform(actor_secondary, Vec3(1.0f, 0.0f, 1.0f),
                         glm::identity<Quat>(), Vec3(1.0f));
      scene.ensureWorldMatrices();
      for (int i = 0; i < 40; ++i) {
        tickSceneEnvironmentAndParticles(scene, 0.05f, false);
      }
      const LightComponent* outside_light = scene.getLight(entrance_spot);
      expect_true("spot dimmed off outside its light_area",
                  outside_light != nullptr && !outside_light->enabled &&
                      outside_light->intensity < 1e-3f);

      scene.setTransform(actor_primary, Vec3(-56.07f, -56.33f, 1.84f),
                         glm::identity<Quat>(), Vec3(1.0f));
      scene.ensureWorldMatrices();
      for (int i = 0; i < 30; ++i) {
        tickSceneEnvironmentAndParticles(scene, 0.05f, false);
      }
      const LightComponent* inside_light = scene.getLight(entrance_spot);
      expect_true("spot enabled and brightened inside its light_area",
                  inside_light != nullptr && inside_light->enabled &&
                      inside_light->intensity > 1.0f);

      const Vec3 follow_cam(-56.07f, -68.33f, 8.0f);
      EvaluatedLight clustered[k_max_clustered_lights];
      const size_t clustered_n = buildClusteredPointSpotList(
          scene, clustered, k_max_clustered_lights, &follow_cam);
      bool found_entrance = false;
      for (size_t i = 0; i < clustered_n; ++i) {
        if (clustered[i].entity_id == entrance_spot) {
          found_entrance = true;
          break;
        }
      }
      expect_true("follow camera 12m back keeps active entrance spot",
                  found_entrance);
    }

    resetSceneEnvironmentAndParticles();
    std::filesystem::remove_all(preset_tmp);
  }

  {
    Localization& loc = Localization::instance();
    loc.reset();
    expect_true("en table populated", loc.entryCount("en") >= 25);
    expect_true("en ui.title defaults to Blunder",
                std::string(loc.tr("ui.title")) == "Blunder");
    expect_true("en ui.new_game lookup",
                std::string(loc.tr("ui.new_game")) == "New Game");
    expect_true("en omits game-specific sub.item_shovel",
                !loc.hasKey("sub.item_shovel") && !loc.hasKey("sub.lets_walk"));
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
        std::filesystem::temp_directory_path() / "blunder-world-shell-test";
    std::filesystem::remove_all(tmp);
    std::filesystem::create_directories(tmp);
    const auto prev_shell_fs = g_runtime_global_context.m_file_system;
    GameShell::setSaveDirectoryOverride(tmp.string().c_str());
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    expect_true("boot starts paused", GameShell::instance().gameplayPaused());
    expect_true("boot without configured cover starts on start screen",
                !GameShell::instance().coverVisible() &&
                    GameShell::instance().startVisible());
    GameShell::instance().settings().master_volume = 0.4f;
    GameShell::instance().settings().window_mode = "BORDERLESS";
    GameShell::instance().settings().auto_save = false;
    GameShell::instance().settings().dof_enabled = false;
    GameShell::instance().settings().resolution_x = 1600;
    GameShell::instance().settings().resolution_y = 900;
    GameShell::instance().applySettings();
    expect_true("apply requests settings reload over C-ABI",
                GameShell::instance().hasPendingShellRequest(
                    GameShellRequest::SettingsReload));
    expect_true("apply writes no pending_settings_reload marker file",
                !std::filesystem::exists(
                    (tmp / "pending_settings_reload").c_str()));
    GameShell::instance().ackShellRequest(
        static_cast<uint32_t>(GameShellRequest::SettingsReload), true);
    expect_true("ack clears settings reload request",
                !GameShell::instance().hasPendingShellRequest(
                    GameShellRequest::SettingsReload));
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
    expect_true("reset defaults requests settings reload over C-ABI",
                GameShell::instance().hasPendingShellRequest(
                    GameShellRequest::SettingsReload));
    GameShell::instance().ackShellRequest(
        static_cast<uint32_t>(GameShellRequest::SettingsReload), true);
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
    {
      ProjectInfo shell_cfg;
      shell_cfg.name = "ShellTest";
      shell_cfg.root = tmp;
      shell_cfg.ui_theme.cover_seconds = 8.0f;
      expect_true("write ShellTest cover config", writeProjectInfo(shell_cfg));
    }
    auto shell_fs = eastl::make_shared<FileSystem>();
    FileSystemInitInfo shell_fs_init;
    shell_fs_init.project_root = tmp;
    shell_fs->initialize(shell_fs_init);
    g_runtime_global_context.m_file_system = shell_fs;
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
    expect_true("save requests manual save over C-ABI",
                GameShell::instance().hasPendingShellRequest(
                    GameShellRequest::ManualSave));
    expect_true("save writes no pending_manual_save marker file",
                !std::filesystem::exists((tmp / "pending_manual_save").c_str()));
    GameShell::instance().ackShellRequest(
        static_cast<uint32_t>(GameShellRequest::ManualSave), true);
    expect_true("ack clears manual save request",
                !GameShell::instance().hasPendingShellRequest(
                    GameShellRequest::ManualSave));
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
    expect_true("load requests continue load over C-ABI",
                GameShell::instance().hasPendingShellRequest(
                    GameShellRequest::ContinueLoad));
    expect_true("load writes no pending_continue marker file",
                !std::filesystem::exists((tmp / "pending_continue").c_str()));
    GameShell::instance().ackShellRequest(
        static_cast<uint32_t>(GameShellRequest::ContinueLoad), true);
    expect_true("ack clears continue load request",
                !GameShell::instance().hasPendingShellRequest(
                    GameShellRequest::ContinueLoad));
    GameShell::setSaveDirectoryOverride(nullptr);
    g_runtime_global_context.m_file_system = prev_shell_fs;
    std::filesystem::remove_all(tmp);
  }

  expect_original_screens();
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
      expect_true("finalizeWorldDisplay encodes ACES directly to sRGB",
                  body.find("linearToSrgb(tonemapAces(") != std::string::npos);
      expect_true("finalizeWorldDisplay supports Linear display mode",
                  body.find("linearToSrgb(clamp(safe, float3(0.0, 0.0, 0.0), float3(1.0, 1.0, 1.0)))") !=
                      std::string::npos);
      expect_true("finalizeWorldDisplay keeps lookFlags range unchanged",
                  body.find("ubo.lookFlags.x > 0.5 || ubo.glowLut.w > 0.5") !=
                      std::string::npos);
    }

    // ProjectInfo YAML round-trip for ProjectUiTheme (all 7 sizes + PopupMenu
    // divisor + colors) and ProjectInputSettings including follow_mouse mode.
    {
      const std::filesystem::path tmp =
          std::filesystem::temp_directory_path() / "blunder_project_theme_rt_test";
      std::filesystem::remove_all(tmp);
      std::filesystem::create_directories(tmp);
      ProjectInfo out;
      out.name = "ThemeTest";
      out.save_subdir = "ThemeTestSaves";
      out.root = tmp;
      out.ui_theme.font_file = "Resources/Fonts/test.otf";
      out.ui_theme.font_family = "TestFont";
      out.ui_theme.cover_seconds = 2.5f;
      out.ui_theme.credit_slide_seconds = 4.3f;
      out.ui_theme.support_url = "https://example.org/support";
      out.ui_theme.hud_slint_path = "Assets/UI/custom_hud.slint";
      out.ui_theme.controls_action_label = "Use / Speak";
      out.ui_theme.controls_action_hint = "Use / Speak — E";
      out.ui_theme.bubble_labels = {"Alpha", "Beta", "Gamma"};
      out.ui_theme.reference_width = 3840.0f;
      out.ui_theme.reference_height = 2160.0f;
      out.ui_theme.default_font_size = 120.0f;
      out.ui_theme.version_font_size = 92.0f;
      out.ui_theme.credits_title_font_size = 240.0f;
      out.ui_theme.pause_title_font_size = 240.0f;
      out.ui_theme.settings_title_font_size = 180.0f;
      out.ui_theme.settings_label_font_size = 96.0f;
      out.ui_theme.group_credits_title_font_size = 22.0f;
      out.ui_theme.group_credits_title_scale = 1.4f;
      out.ui_theme.popup_menu_scale_divisor = 2160.0f;
      out.ui_theme.menu_center_x_fraction = 0.314f;
      out.ui_theme.menu_return_center_x_fraction = 0.157f;
      out.ui_theme.text_color[0] = 0.51f;
      out.ui_theme.text_color[1] = 0.42f;
      out.ui_theme.text_color[2] = 0.28f;
      out.ui_theme.popup_bg_color[0] = 0.78f;
      out.input_settings.cursor_mode = "follow_mouse";
      out.input_settings.menu_cursor_texture = "Resources/UI/menu.png";
      out.input_settings.gameplay_cursor_texture = "Resources/UI/play.png";
      out.input_settings.virtual_stick_inner_deadzone = 0.12f;
      out.input_settings.virtual_stick_outer_deadzone = 0.82f;
      out.input_settings.mouse_sensitivity = 1.35f;
      out.input_settings.pan_smoothing = 6.5f;

      expect_true("writeProjectInfo succeeds", writeProjectInfo(out));
      ProjectInfo in;
      expect_true("readProjectFile succeeds", readProjectFile(tmp, in));
      expect_true("save_subdir round-trips", in.save_subdir == "ThemeTestSaves");
      expect_true("ui_theme font_file round-trips",
                  in.ui_theme.font_file == "Resources/Fonts/test.otf");
      expect_true("ui_theme font_family round-trips",
                  in.ui_theme.font_family == "TestFont");
      expect_near("ui_theme cover_seconds round-trips",
                  in.ui_theme.cover_seconds, 2.5f, 0.01f);
      expect_near("ui_theme credit_slide_seconds round-trips",
                  in.ui_theme.credit_slide_seconds, 4.3f, 0.01f);
      expect_true("ui_theme support_url round-trips",
                  in.ui_theme.support_url == "https://example.org/support");
      expect_true("ui_theme hud_slint_path round-trips",
                  in.ui_theme.hud_slint_path == "Assets/UI/custom_hud.slint");
      expect_true("ui_theme controls_action_label round-trips",
                  in.ui_theme.controls_action_label == "Use / Speak");
      expect_true("ui_theme controls_action_hint round-trips",
                  in.ui_theme.controls_action_hint == "Use / Speak — E");
      expect_true("ui_theme bubble_labels round-trips",
                  in.ui_theme.bubble_labels.size() == 3 &&
                      in.ui_theme.bubble_labels[0] == "Alpha" &&
                      in.ui_theme.bubble_labels[1] == "Beta" &&
                      in.ui_theme.bubble_labels[2] == "Gamma");
      expect_near("ui_theme default_font_size", in.ui_theme.default_font_size, 120.0f);
      expect_near("ui_theme version_font_size", in.ui_theme.version_font_size, 92.0f);
      expect_near("ui_theme credits_title_font_size",
                  in.ui_theme.credits_title_font_size, 240.0f);
      expect_near("ui_theme pause_title_font_size",
                  in.ui_theme.pause_title_font_size, 240.0f);
      expect_near("ui_theme settings_title_font_size",
                  in.ui_theme.settings_title_font_size, 180.0f);
      expect_near("ui_theme settings_label_font_size",
                  in.ui_theme.settings_label_font_size, 96.0f);
      expect_near("ui_theme group_credits_title_font_size",
                  in.ui_theme.group_credits_title_font_size, 22.0f);
      expect_near("ui_theme group_credits_title_scale",
                  in.ui_theme.group_credits_title_scale, 1.4f);
      expect_near("ui_theme popup_menu_scale_divisor",
                  in.ui_theme.popup_menu_scale_divisor, 2160.0f);
      expect_near("ui_theme menu_center_x_fraction",
                  in.ui_theme.menu_center_x_fraction, 0.314f);
      expect_near("ui_theme menu_return_center_x_fraction",
                  in.ui_theme.menu_return_center_x_fraction, 0.157f);
      expect_near("ui_theme text_color r", in.ui_theme.text_color[0], 0.51f);
      expect_near("ui_theme popup_bg_color r", in.ui_theme.popup_bg_color[0], 0.78f);
      expect_true("input_settings follow_mouse persisted",
                  in.input_settings.cursor_mode == "follow_mouse");
      expect_near("input_settings inner deadzone persisted in follow_mouse",
                  in.input_settings.virtual_stick_inner_deadzone, 0.12f);
      expect_near("input_settings outer deadzone persisted in follow_mouse",
                  in.input_settings.virtual_stick_outer_deadzone, 0.82f);
      expect_near("input_settings mouse sensitivity persisted in follow_mouse",
                  in.input_settings.mouse_sensitivity, 1.35f);
      expect_near("input_settings pan smoothing persisted in follow_mouse",
                  in.input_settings.pan_smoothing, 6.5f);

      // Omitted optional fields stay at backward-compatible defaults.
      const std::filesystem::path min_tmp =
          std::filesystem::temp_directory_path() / "blunder_project_min_rt_test";
      std::filesystem::remove_all(min_tmp);
      std::filesystem::create_directories(min_tmp);
      expect_true("write minimal project.blunder",
                  writeProjectFile(min_tmp, "LegacyGame"));
      ProjectInfo min_in;
      expect_true("read minimal project.blunder",
                  readProjectFile(min_tmp, min_in));
      expect_true("omitted save_subdir defaults empty", min_in.save_subdir.empty());
      expect_true("omitted cover_seconds defaults negative",
                  min_in.ui_theme.cover_seconds < 0.0f);
      expect_true("omitted credit_slide_seconds defaults negative",
                  min_in.ui_theme.credit_slide_seconds < 0.0f);
      expect_true("omitted support_url defaults empty",
                  min_in.ui_theme.support_url.empty());
      expect_true("omitted hud_slint_path defaults empty",
                  min_in.ui_theme.hud_slint_path.empty());
      expect_true("omitted controls_action_label defaults empty",
                  min_in.ui_theme.controls_action_label.empty());
      expect_true("omitted controls_action_hint defaults empty",
                  min_in.ui_theme.controls_action_hint.empty());
      expect_true("omitted bubble_labels defaults empty",
                  min_in.ui_theme.bubble_labels.empty());
      std::filesystem::remove_all(min_tmp);

      // GameShell::resolveSaveDirectory fallback + non-destructive migration.
      const std::filesystem::path save_base =
          std::filesystem::temp_directory_path() / "blunder_save_resolve_test";
      std::filesystem::remove_all(save_base);
      std::filesystem::create_directories(save_base);
      const eastl::string base_str(save_base.generic_string().c_str());
      expect_true("resolveSaveDirectory uses project_name when save_subdir empty",
                  GameShell::resolveSaveDirectory(base_str, "", "MyProj") ==
                      (base_str + "/MyProj"));
      expect_true("resolveSaveDirectory uses save_subdir when set",
                  GameShell::resolveSaveDirectory(base_str, "CustomDir", "MyProj") ==
                      (base_str + "/CustomDir"));
      expect_true("resolveSaveDirectory falls back to Default when both empty",
                  GameShell::resolveSaveDirectory(base_str, "..", "") ==
                      (base_str + "/Default"));
      const auto legacy_dir = save_base / "OldProj";
      std::filesystem::create_directories(legacy_dir);
      {
        std::ofstream legacy_save(legacy_dir / "savegame_0.save", std::ios::binary);
        legacy_save << "legacy";
      }
      const eastl::string migrated =
          GameShell::resolveSaveDirectory(base_str, "NewSubdir", "OldProj");
      expect_true("resolveSaveDirectory migrates into new subdir",
                  migrated == (base_str + "/NewSubdir"));
      expect_true("migrated save exists in new subdir",
                  std::filesystem::is_regular_file(save_base / "NewSubdir" / "savegame_0.save"));
      expect_true("legacy save remains intact (non-destructive)",
                  std::filesystem::is_regular_file(legacy_dir / "savegame_0.save"));
      std::filesystem::remove_all(save_base);

      // GameShell honors cover_seconds and support_url from project.blunder.
      const auto prev_fs = g_runtime_global_context.m_file_system;
      auto tmp_fs = eastl::make_shared<FileSystem>();
      FileSystemInitInfo fs_init;
      fs_init.project_root = tmp;
      tmp_fs->initialize(fs_init);
      g_runtime_global_context.m_file_system = tmp_fs;
      const std::filesystem::path shell_save =
          std::filesystem::temp_directory_path() / "blunder_shell_cfg_save";
      std::filesystem::remove_all(shell_save);
      std::filesystem::create_directories(shell_save);
      GameShell::setSaveDirectoryOverride(shell_save.string().c_str());
      GameShell::instance().reset();
      GameShell::instance().onPlayerBoot();
      expect_near("GameShell coverSeconds reads project.blunder",
                  GameShell::instance().coverSeconds(), 2.5f, 0.01f);
      expect_near("GameShell creditSlideSeconds reads project.blunder",
                  GameShell::instance().creditSlideSeconds(), 4.3f, 0.01f);
      expect_true("GameShell hudSlintPath reads project.blunder",
                  GameShell::instance().hudSlintPath() == "Assets/UI/custom_hud.slint");
      expect_true("GameShell saveSubdir reads project.blunder",
                  GameShell::instance().saveSubdir() == "ThemeTestSaves");
      GameShell::instance().tick(2.6f, true, false, 0.0f, 0.0f, 0.0f, 0.0f, 960, 640);
      expect_true("GameShell ends cover after configured cover_seconds",
                  !GameShell::instance().coverVisible());
      GameShell::instance().noteSupport();
      expect_true("GameShell noteSupport uses configured support_url",
                  GameShell::instance().supportUrl() == "https://example.org/support");
      // cover_seconds: 0 skips cover immediately on boot.
      out.ui_theme.cover_seconds = 0.0f;
      expect_true("writeProjectInfo cover_seconds=0", writeProjectInfo(out));
      GameShell::instance().reset();
      GameShell::instance().onPlayerBoot();
      expect_true("GameShell cover_seconds=0 skips cover",
                  !GameShell::instance().coverVisible() &&
                      GameShell::instance().startVisible());
      GameShell::instance().reset();
      GameShell::setSaveDirectoryOverride(nullptr);
      g_runtime_global_context.m_file_system = prev_fs;
      std::filesystem::remove_all(shell_save);
      std::filesystem::remove_all(tmp);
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
    const std::filesystem::path shaders_dir = shader_path.parent_path();
    const char* fade_vs_fs[] = {"gbuffer.slang", "gbuffer_gpu_driven.slang",
                                "gbuffer_skinned.slang", "pbr.slang",
                                "pbr_gpu_driven.slang", "pbr_skinned.slang"};
    for (const char* name : fade_vs_fs) {
      const auto compiled = compiler.compileGraphicsProgram(
          (shaders_dir / name).generic_string().c_str());
      expect_true((std::string(name) + " compiles with camera_near_dither").c_str(),
                  !compiled.vertex.spirv_code.empty() &&
                      !compiled.fragment.spirv_code.empty());
    }
    const char* fade_mesh[] = {"gbuffer_mesh.slang", "pbr_mesh.slang"};
    for (const char* name : fade_mesh) {
      const auto compiled = compiler.compileMeshProgram(
          (shaders_dir / name).generic_string().c_str());
      expect_true((std::string(name) + " compiles with camera_near_dither").c_str(),
                  !compiled.fragment.spirv_code.empty());
    }
    compiler.shutdown();
  }

  {
    using namespace Blunder;
    resetSceneEnvironmentAndParticles();
    SceneInstance scene;
    const EntityId env_id = scene.createEntity(
        "WorldEnvironment", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    EnvironmentComponent env{};
    env.enabled = true;
    scene.setEnvironment(env_id, env);

    const EntityId emitter_id = scene.createEntity(
        "GenericEmitter", Vec3(1.0f, 2.0f, 1.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    GpuParticleComponent emitter{};
    emitter.amount = 20;
    emitter.lifetime = 0.5f;
    emitter.emitting = true;
    emitter.amount_ratio = 0.8f;
    ensureGpuParticleCapacity(emitter);
    scene.setGpuParticle(emitter_id, eastl::move(emitter));

    const EntityId box_id = scene.createEntity(
        "GroundBox", Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    GpuParticleCollisionBoxComponent box{};
    box.half_extents = Vec3(50.0f, 50.0f, 1.0f);
    box.offset = Vec3(0.0f, 0.0f, -0.9f);
    scene.setGpuParticleCollisionBox(box_id, box);

    const EntityId decal_id = scene.createEntity(
        "DecalStamps", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    MultiMeshComponent decals{};
    decals.capacity = 32;
    decals.life_duration = 12.0f;
    decals.y_offset = 0.05f;
    stampMultiMesh(decals, Vec3(1.0f, 2.0f, 0.0f), 0.35f);
    scene.setMultiMesh(decal_id, eastl::move(decals));

    tickSceneEnvironmentAndParticles(scene, 0.05f, false);
    expect_true("authored environment stays intact without preset marker",
                !isValid(scene.findEntityByName("WorldLookPreset")));
    int particles_alive = 0;
    int decals_active = 0;
    int collision_boxes = 0;
    querySceneParticleStats(scene, particles_alive, decals_active,
                            collision_boxes);
    expect_true("generic scene particles emitted without preset marker",
                particles_alive > 0);
    expect_true("generic scene multimesh active", decals_active == 1);
    expect_true("generic scene collision box counted", collision_boxes == 1);
    resetSceneEnvironmentAndParticles();
  }

  {
    using namespace Blunder;
    // Configured collision_base_size scales spawned particle size (default 0.1f -> 0.2f).
    uint32_t rng = 123u;
    GpuParticleComponent default_sys{};
    default_sys.amount = 4;
    default_sys.lifetime = 1.0f;
    default_sys.emitting = true;
    default_sys.amount_ratio = 1.0f;
    tickGpuParticles(default_sys, 0.05f, Vec3(0.0f), true, rng);
    bool default_ok = false;
    for (const GpuParticle& p : default_sys.particles) {
      if (p.alive) {
        default_ok = std::fabs(p.size - 0.2f) < 1e-4f;
        break;
      }
    }
    expect_true("default collision_base_size 0.1 preserves 0.2 particle size",
                default_ok);

    GpuParticleComponent custom_sys{};
    custom_sys.amount = 4;
    custom_sys.lifetime = 1.0f;
    custom_sys.collision_base_size = 0.35f;
    custom_sys.emitting = true;
    custom_sys.amount_ratio = 1.0f;
    tickGpuParticles(custom_sys, 0.05f, Vec3(0.0f), true, rng);
    bool custom_ok = false;
    for (const GpuParticle& p : custom_sys.particles) {
      if (p.alive) {
        custom_ok = std::fabs(p.size - 0.7f) < 1e-4f;
        break;
      }
    }
    expect_true("custom collision_base_size 0.35 spawns 0.7 particle size",
                custom_ok);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    Blunder::g_runtime_global_context.m_logger_system.reset();
    return 1;
  }
  std::printf("january_world_look_test: all passed\n");
  Blunder::g_runtime_global_context.m_logger_system.reset();
  return 0;
}
