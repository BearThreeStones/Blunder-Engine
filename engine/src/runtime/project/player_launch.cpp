#include "runtime/project/player_launch.h"
#include "runtime/project/project_root_cli.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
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

std::string readProjectStartupScene(const std::filesystem::path& project_root) {
  std::error_code ec;
  const std::filesystem::path file = project_root / "project.blunder";
  if (!std::filesystem::is_regular_file(file, ec)) {
    return {};
  }
  std::ifstream in(file);
  if (!in) {
    return {};
  }
  auto trim = [](std::string s) {
    while (!s.empty() &&
           std::isspace(static_cast<unsigned char>(s.front()))) {
      s.erase(s.begin());
    }
    while (!s.empty() &&
           std::isspace(static_cast<unsigned char>(s.back()))) {
      s.pop_back();
    }
    return s;
  };
  std::string line;
  while (std::getline(in, line)) {
    // Only match top-level keys (no leading indentation).
    if (line.empty() || std::isspace(static_cast<unsigned char>(line.front())) ||
        line.front() == '#') {
      continue;
    }
    constexpr const char* kKey = "startup_scene:";
    constexpr size_t kKeyLen = 14;
    if (line.compare(0, kKeyLen, kKey) != 0) {
      continue;
    }
    std::string value = trim(line.substr(kKeyLen));
    if (value.empty()) {
      return {};
    }
    if ((value.front() == '"' || value.front() == '\'') && value.size() >= 2) {
      const char quote = value.front();
      const size_t close = value.find(quote, 1);
      if (close != std::string::npos) {
        return value.substr(1, close - 1);
      }
    }
    const size_t hash = value.find(" #");
    if (hash != std::string::npos) {
      value = trim(value.substr(0, hash));
    }
    return value;
  }
  return {};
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
  return true;
}

bool parseResolutionString(const std::string& text, int& out_w, int& out_h) {
  const size_t sep = text.find_first_of("xX");
  if (sep == std::string::npos || sep == 0 || sep + 1 >= text.size()) {
    return false;
  }
  const std::string w_str = text.substr(0, sep);
  const std::string h_str = text.substr(sep + 1);
  auto all_digits = [](const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) {
      return c >= '0' && c <= '9';
    });
  };
  if (!all_digits(w_str) || !all_digits(h_str)) {
    return false;
  }
  const long w = std::strtol(w_str.c_str(), nullptr, 10);
  const long h = std::strtol(h_str.c_str(), nullptr, 10);
  if (w < 16 || h < 16 || w > 16384 || h > 16384) {
    return false;
  }
  out_w = static_cast<int>(w);
  out_h = static_cast<int>(h);
  return true;
}

std::string toLowerAscii(std::string s) {
  for (char& c : s) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return s;
}

bool parsePositionString(const std::string& text, int& out_x, int& out_y) {
  const size_t sep = text.find(',');
  if (sep == std::string::npos || sep == 0 || sep + 1 >= text.size()) {
    return false;
  }
  const std::string xs = text.substr(0, sep);
  const std::string ys = text.substr(sep + 1);
  char* end_x = nullptr;
  char* end_y = nullptr;
  const long x = std::strtol(xs.c_str(), &end_x, 10);
  const long y = std::strtol(ys.c_str(), &end_y, 10);
  if (end_x != xs.c_str() + xs.size() || end_y != ys.c_str() + ys.size()) {
    return false;
  }
  if (x < -32768 || x > 32768 || y < -32768 || y > 32768) {
    return false;
  }
  out_x = static_cast<int>(x);
  out_y = static_cast<int>(y);
  return true;
}

bool isValidCaptureSource(const std::string& source) {
  const std::string lower = toLowerAscii(source);
  return lower == "auto" || lower == "offscreen" || lower == "window";
}

}  // namespace

PlayerLaunch parsePlayerLaunch(int argc, char** argv) {
  PlayerLaunch options;
  std::filesystem::path project_root;
  std::string scene;
  std::string play_ipc;
  bool headless = false;
  std::string replay_script;
  std::string replay_out;
  int resolution_w = 0;
  int resolution_h = 0;
  bool has_position = false;
  int pos_x = 0;
  int pos_y = 0;
  float replay_fixed_dt = 0.0f;
  std::string replay_capture_source = "auto";
  std::string save_dir;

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
    if (std::strcmp(arg, "--replay-script") == 0) {
      if (i + 1 >= argc || argv[i + 1] == nullptr) {
        options.ok = false;
        options.error = "Missing value for --replay-script <path>.";
        return options;
      }
      replay_script = argv[++i];
      continue;
    }
    if (std::strcmp(arg, "--replay-out") == 0) {
      if (i + 1 >= argc || argv[i + 1] == nullptr) {
        options.ok = false;
        options.error = "Missing value for --replay-out <dir>.";
        return options;
      }
      replay_out = argv[++i];
      continue;
    }
    if (std::strcmp(arg, "--resolution") == 0) {
      if (i + 1 >= argc || argv[i + 1] == nullptr) {
        options.ok = false;
        options.error = "Missing value for --resolution <W>x<H>.";
        return options;
      }
      const std::string res_str = argv[++i];
      if (!parseResolutionString(res_str, resolution_w, resolution_h)) {
        options.ok = false;
        options.error = "Invalid --resolution '" + res_str +
                        "'. Expected <W>x<H> (e.g. 1280x720).";
        return options;
      }
      continue;
    }
    if (std::strcmp(arg, "--position") == 0) {
      if (i + 1 >= argc || argv[i + 1] == nullptr) {
        options.ok = false;
        options.error = "Missing value for --position <X>,<Y>.";
        return options;
      }
      const std::string pos_str = argv[++i];
      if (!parsePositionString(pos_str, pos_x, pos_y)) {
        options.ok = false;
        options.error = "Invalid --position '" + pos_str +
                        "'. Expected <X>,<Y> (e.g. 1180,100).";
        return options;
      }
      has_position = true;
      continue;
    }
    if (std::strcmp(arg, "--replay-fixed-dt") == 0) {
      if (i + 1 >= argc || argv[i + 1] == nullptr) {
        options.ok = false;
        options.error = "Missing value for --replay-fixed-dt <seconds>.";
        return options;
      }
      const std::string dt_str = argv[++i];
      char* endptr = nullptr;
      const double val = std::strtod(dt_str.c_str(), &endptr);
      if (endptr != dt_str.c_str() + dt_str.size() || !std::isfinite(val) ||
          val <= 0.0 || val > 1.0) {
        options.ok = false;
        options.error = "Invalid --replay-fixed-dt '" + dt_str +
                        "'. Expected a positive number in (0, 1].";
        return options;
      }
      replay_fixed_dt = static_cast<float>(val);
      continue;
    }
    if (std::strcmp(arg, "--replay-capture-source") == 0) {
      if (i + 1 >= argc || argv[i + 1] == nullptr) {
        options.ok = false;
        options.error =
            "Missing value for --replay-capture-source <auto|offscreen|window>.";
        return options;
      }
      replay_capture_source = toLowerAscii(argv[++i]);
      if (!isValidCaptureSource(replay_capture_source)) {
        options.ok = false;
        options.error = "Invalid --replay-capture-source '" +
                        replay_capture_source +
                        "'. Expected auto, offscreen, or window.";
        return options;
      }
      continue;
    }
    if (std::strcmp(arg, "--save-dir") == 0) {
      if (i + 1 >= argc || argv[i + 1] == nullptr) {
        options.ok = false;
        options.error = "Missing value for --save-dir <dir>.";
        return options;
      }
      save_dir = argv[++i];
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

  if (replay_script.empty()) {
    if (const char* env = std::getenv("BLUNDER_REPLAY_SCRIPT");
        env != nullptr && env[0] != '\0') {
      replay_script = env;
    }
  }
  if (replay_out.empty()) {
    if (const char* env = std::getenv("BLUNDER_REPLAY_OUT");
        env != nullptr && env[0] != '\0') {
      replay_out = env;
    }
  }
  if (resolution_w == 0 && resolution_h == 0) {
    if (const char* env = std::getenv("BLUNDER_PLAYER_RESOLUTION");
        env != nullptr && env[0] != '\0') {
      if (!parseResolutionString(env, resolution_w, resolution_h)) {
        options.ok = false;
        options.error = std::string("Invalid BLUNDER_PLAYER_RESOLUTION '") +
                        env + "'. Expected <W>x<H>.";
        return options;
      }
    }
  }
  if (save_dir.empty()) {
    if (const char* env = std::getenv("BLUNDER_SAVE_DIR");
        env != nullptr && env[0] != '\0') {
      save_dir = env;
    }
  }

  if (!replay_script.empty() && replay_out.empty()) {
    options.ok = false;
    options.error =
        "Missing --replay-out <dir> when --replay-script is specified.";
    return options;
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
    scene = readProjectStartupScene(project_root);
  }
  if (scene.empty()) {
    options.ok = false;
    options.error =
        "Missing --scene <virtual-path-or-guid>. Pass --scene, set \"scene\" "
        "in player.json, or configure startup_scene in project.blunder.";
    return options;
  }

  if (!has_position) {
    if (const char* env = std::getenv("BLUNDER_PLAYER_POSITION");
        env != nullptr && env[0] != '\0') {
      if (!parsePositionString(env, pos_x, pos_y)) {
        options.ok = false;
        options.error = std::string("Invalid BLUNDER_PLAYER_POSITION '") + env +
                        "'. Expected <X>,<Y>.";
        return options;
      }
      has_position = true;
    }
  }
  options.ok = true;
  options.project_root = std::move(project_root);
  options.scene = std::move(scene);
  options.play_ipc = std::move(play_ipc);
  options.headless = headless;
  options.replay_script = std::move(replay_script);
  options.replay_out = std::move(replay_out);
  options.resolution_w = resolution_w;
  options.resolution_h = resolution_h;
  options.has_position = has_position;
  options.pos_x = pos_x;
  options.pos_y = pos_y;
  options.replay_fixed_dt = replay_fixed_dt;
  options.replay_capture_source = std::move(replay_capture_source);
  options.save_dir = std::move(save_dir);
  return options;
}

}  // namespace Blunder
