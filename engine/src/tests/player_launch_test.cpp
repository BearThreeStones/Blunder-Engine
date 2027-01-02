#include "runtime/project/player_launch.h"

#include <cstdio>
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
  namespace fs = std::filesystem;

  {
    std::vector<std::string> args = {"engine_player"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("no-args fails", !opts.ok);
    expect_true("error mentions project-root",
                opts.error.find("project-root") != std::string::npos);
  }

  {
    std::vector<std::string> args = {"engine_player", "--project-root",
                                     "C:/Games/Demo"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("project-root alone fails without scene", !opts.ok);
    expect_true("error mentions scene",
                opts.error.find("scene") != std::string::npos);
  }

  {
    std::vector<std::string> args = {
        "engine_player", "--project-root", "C:/Games/Demo", "--scene",
        "assets/Scenes/main.scene.asset"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("project+scene ok", opts.ok);
    expect_true("root path set",
                opts.project_root == fs::path("C:/Games/Demo"));
    expect_true("scene set",
                opts.scene == "assets/Scenes/main.scene.asset");
    expect_true("play-ipc empty by default", opts.play_ipc.empty());
    expect_true("windowed by default", !opts.headless);
  }

  {
    std::vector<std::string> args = {
        "engine_player",
        "--project-root",
        "C:/Games/Demo",
        "--scene",
        "assets/Scenes/main.scene.asset",
        "--play-ipc",
        "127.0.0.1:54321"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("full cli ok", opts.ok);
    expect_true("play-ipc set", opts.play_ipc == "127.0.0.1:54321");
  }

  {
    std::vector<std::string> args = {
        "engine_player", "--scene", "assets/Scenes/main.scene.asset",
        "--project-root", "D:/Proj", "--play-ipc", "pipe:play"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("flag order ok", opts.ok);
    expect_true("root after scene", opts.project_root == fs::path("D:/Proj"));
    expect_true("scene before root",
                opts.scene == "assets/Scenes/main.scene.asset");
    expect_true("ipc last", opts.play_ipc == "pipe:play");
  }

  {
    std::vector<std::string> args = {
        "engine_player", "--project-root", "C:/Games/Demo", "--scene",
        "assets/Scenes/main.scene.asset", "--headless"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("headless player ok", opts.ok);
    expect_true("headless player flag", opts.headless);
    expect_true("headless still has scene",
                opts.scene == "assets/Scenes/main.scene.asset");
  }

  {
    std::vector<std::string> args = {
        "engine_player", "--project-root", "C:/Games/Demo", "--scene",
        "assets/Scenes/main.scene.asset", "--mcp"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("player mcp fails", !opts.ok);
    expect_true("player mcp mentions engine_editor",
                opts.error.find("engine_editor") != std::string::npos);
  }

  {
    std::vector<std::string> args = {
        "engine_player", "--project-root", "C:/Games/Demo", "--scene",
        "assets/Scenes/main.scene.asset", "--mcp-attach"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("player mcp-attach fails", !opts.ok);
    expect_true("player mcp-attach mentions engine_editor",
                opts.error.find("engine_editor") != std::string::npos);
  }

  {
    const fs::path tmp =
        fs::temp_directory_path() / "blunder_player_launch_spaced";
    fs::remove_all(tmp);
    const fs::path prefix = tmp / "Blunder";
    const fs::path full = tmp / "Blunder Projects" / "Test";
    fs::create_directories(prefix);
    fs::create_directories(full);

    std::vector<std::string> args = {
        "engine_player", "--project-root", prefix.generic_string(),
        "Projects/Test", "--scene", "assets/Scenes/main.scene.asset"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("unquoted spaced player root ok", opts.ok);
    expect_true("unquoted spaced player root joined",
                fs::equivalent(opts.project_root, full));
    expect_true("spaced player scene intact",
                opts.scene == "assets/Scenes/main.scene.asset");

    fs::remove_all(tmp);
  }

  {
    std::vector<std::string> args = {
        "engine_player",
        "--project-root", "C:/Games/Demo",
        "--scene", "assets/Scenes/main.scene.asset",
        "--resolution", "1280x720",
        "--save-dir", "C:/Tmp/save",
        "--replay-script", "C:/Tmp/script.json",
        "--replay-out", "C:/Tmp/out",
        "--replay-fixed-dt", "0.0166667",
        "--replay-capture-source", "offscreen"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("replay full cli ok", opts.ok);
    expect_true("resolution parsed",
                opts.resolution_w == 1280 && opts.resolution_h == 720);
    expect_true("save-dir parsed", opts.save_dir == "C:/Tmp/save");
    expect_true("replay-script parsed",
                opts.replay_script == "C:/Tmp/script.json");
    expect_true("replay-out parsed", opts.replay_out == "C:/Tmp/out");
    expect_true("replay-fixed-dt parsed",
                opts.replay_fixed_dt > 0.016f && opts.replay_fixed_dt < 0.017f);
    expect_true("capture source parsed",
                opts.replay_capture_source == "offscreen");
  }

  {
    std::vector<std::string> args = {
        "engine_player", "--project-root", "C:/Games/Demo", "--scene",
        "assets/Scenes/main.scene.asset", "--resolution", "bad"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("bad resolution rejected", !opts.ok);
  }

  {
    std::vector<std::string> args = {
        "engine_player", "--project-root", "C:/Games/Demo", "--scene",
        "assets/Scenes/main.scene.asset", "--replay-capture-source", "bogus"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("bad capture source rejected", !opts.ok);
  }

  {
    std::vector<std::string> args = {
        "engine_player", "--project-root", "C:/Games/Demo", "--scene",
        "assets/Scenes/main.scene.asset", "--replay-script", "C:/Tmp/s.json"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("replay-script without replay-out rejected", !opts.ok);
  }

  {
    std::vector<std::string> args = {
        "engine_player", "--project-root", "C:/Games/Demo", "--scene",
        "assets/Scenes/main.scene.asset", "--position", "1180,100"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("position parsed ok", opts.ok && opts.has_position &&
                                          opts.pos_x == 1180 &&
                                          opts.pos_y == 100);
  }

  {
    std::vector<std::string> args = {
        "engine_player", "--project-root", "C:/Games/Demo", "--scene",
        "assets/Scenes/main.scene.asset", "--position", "bad"};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("bad position rejected", !opts.ok);
  }

  {
    const fs::path tmp =
        fs::temp_directory_path() / "blunder_player_launch_startup_scene";
    fs::remove_all(tmp);
    fs::create_directories(tmp);
    {
      std::ofstream out(tmp / "project.blunder");
      out << "name: StartupGame\n"
          << "startup_scene: assets/Scenes/main.scene.asset\n";
    }
    std::vector<std::string> args = {"engine_player", "--project-root",
                                     tmp.generic_string()};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("project startup_scene resolves without --scene", opts.ok);
    expect_true("resolved startup_scene matches project.blunder",
                opts.scene == "assets/Scenes/main.scene.asset");
    fs::remove_all(tmp);
  }

  {
    const fs::path tmp =
        fs::temp_directory_path() / "blunder_player_launch_no_startup_scene";
    fs::remove_all(tmp);
    fs::create_directories(tmp);
    {
      std::ofstream out(tmp / "project.blunder");
      out << "name: NoStartupGame\n";
    }
    std::vector<std::string> args = {"engine_player", "--project-root",
                                     tmp.generic_string()};
    auto argv = makeArgv(args);
    const PlayerLaunch opts =
        parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
    expect_true("missing startup_scene fails cleanly", !opts.ok);
    expect_true("error mentions scene and startup_scene",
                opts.error.find("scene") != std::string::npos &&
                    opts.error.find("startup_scene") != std::string::npos);
    fs::remove_all(tmp);
  }

  {
    const fs::path tmp =
        fs::temp_directory_path() / "blunder_player_launch_sidecar_startup";
    fs::remove_all(tmp);
    const fs::path proj = tmp / "project";
    fs::create_directories(proj);
    {
      std::ofstream out(tmp / "player.json");
      out << "{ \"projectRoot\": \"project\" }\n";
    }
    const fs::path old_cwd = fs::current_path();
    fs::current_path(tmp);
    {
      std::ofstream out(proj / "project.blunder");
      out << "name: SidecarNoStartup\n";
    }
    {
      std::vector<std::string> args = {"engine_player"};
      auto argv = makeArgv(args);
      const PlayerLaunch opts =
          parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
      expect_true("sidecar without scene or startup_scene fails", !opts.ok);
      expect_true("sidecar error mentions startup_scene",
                  opts.error.find("startup_scene") != std::string::npos);
    }
    {
      std::ofstream out(proj / "project.blunder");
      out << "name: SidecarStartup\n"
          << "startup_scene: \"assets/Scenes/entry.scene.asset\"\n";
    }
    {
      std::vector<std::string> args = {"engine_player"};
      auto argv = makeArgv(args);
      const PlayerLaunch opts =
          parsePlayerLaunch(static_cast<int>(argv.size()), argv.data());
      expect_true("sidecar uses project.blunder startup_scene",
                  opts.ok && opts.scene == "assets/Scenes/entry.scene.asset");
    }
    fs::current_path(old_cwd);
    fs::remove_all(tmp);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
