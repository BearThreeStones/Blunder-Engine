#include "runtime/project/player_launch.h"
#include "runtime/project/project_root_cli.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Blunder {
namespace {

std::string jsonStringField(const std::string& body, const char* key) {
  const std::string needle = std::string("\"") + key + "\"";
  const auto at = body.find(needle);
  if (at == std::string::npos) {
    return {};
  }
  const auto colon = body.find(':', at + needle.size());
  if (colon == std::string::npos) {
    return {};
  }
  const auto q1 = body.find('"', colon + 1);
  if (q1 == std::string::npos) {
    return {};
  }
  const auto q2 = body.find('"', q1 + 1);
  if (q2 == std::string::npos) {
    return {};
  }
  return body.substr(q1 + 1, q2 - q1 - 1);
}

bool loadPlayerSidecar(const std::filesystem::path& exe_dir,
                       std::filesystem::path& project_root,
                       std::string& scene) {
  std::error_code ec;
  if (exe_dir.empty()) {
    return false;
  }
  std::string project_rel;
  const auto json_path = exe_dir / "player.json";
  if (std::filesystem::exists(json_path, ec)) {
    std::ifstream in(json_path, std::ios::binary);
    const std::string body((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    project_rel = jsonStringField(body, "projectRoot");
    const std::string scene_field = jsonStringField(body, "scene");
    if (!scene_field.empty()) {
      scene = scene_field;
    }
  }
  if (project_rel.empty() &&
      std::filesystem::exists(exe_dir / "project", ec)) {
    project_rel = "project";
  }
  if (project_rel.empty()) {
    return false;
  }
  std::filesystem::path root = project_rel;
  if (root.is_relative()) {
    root = exe_dir / root;
  }
  if (!std::filesystem::exists(root, ec)) {
    return false;
  }
  project_root = root;
  if (scene.empty()) {
    scene = "assets/Scenes/se-world.scene.asset";
  }
  return true;
}

}  // namespace

PlayerLaunch parsePlayerLaunch(int argc, char** argv) {
  PlayerLaunch options;
  std::filesystem::path project_root;
  std::string scene;
  std::string play_ipc;
  bool headless = false;

  for (int i = 1; i < argc; ++i) {
    const char* arg = argv[i];
    if (arg == nullptr) {
      continue;
    }
    if (std::strcmp(arg, "--project-root") == 0) {
      takeSpacedExistingPath(argc, argv, i, project_root, nullptr);
      continue;
    }
    if (std::strcmp(arg, "--scene") == 0) {
      if (i + 1 < argc && argv[i + 1] != nullptr) {
        scene = argv[++i];
      }
      continue;
    }
    if (std::strcmp(arg, "--play-ipc") == 0) {
      if (i + 1 < argc && argv[i + 1] != nullptr) {
        play_ipc = argv[++i];
      }
      continue;
    }
    if (std::strcmp(arg, "--headless") == 0) {
      headless = true;
      continue;
    }
    if (std::strcmp(arg, "--mcp") == 0 ||
        std::strcmp(arg, "--mcp-attach") == 0) {
      options.ok = false;
      options.error =
          "engine_player does not host CLI or MCP. Use engine_editor.";
      return options;
    }
  }

  if (project_root.empty()) {
    std::filesystem::path exe_dir;
    if (argc > 0 && argv != nullptr && argv[0] != nullptr) {
      exe_dir = std::filesystem::path(argv[0]).parent_path();
    }
    auto try_sidecar = [&](const std::filesystem::path& dir) {
      return !dir.empty() && loadPlayerSidecar(dir, project_root, scene);
    };
    bool loaded = try_sidecar(exe_dir);
#ifdef _WIN32
    if (!loaded) {
      wchar_t buffer[MAX_PATH];
      const DWORD len = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
      if (len > 0 && len < MAX_PATH) {
        loaded = try_sidecar(std::filesystem::path(buffer).parent_path());
      }
    }
#endif
    if (!loaded) {
      std::error_code ec;
      loaded = try_sidecar(std::filesystem::current_path(ec));
    }
    if (!loaded) {
      options.ok = false;
      options.error =
          "Missing --project-root <path>. Launch engine_player with a Project "
          "root, or place player.json next to the exe.";
      return options;
    }
  }
  if (scene.empty()) {
    options.ok = false;
    options.error =
        "Missing --scene <virtual-path-or-guid>. Pass the Play entry scene "
        "asset.";
    return options;
  }

  options.ok = true;
  options.project_root = std::move(project_root);
  options.scene = std::move(scene);
  options.play_ipc = std::move(play_ipc);
  options.headless = headless;
  return options;
}

}  // namespace Blunder
