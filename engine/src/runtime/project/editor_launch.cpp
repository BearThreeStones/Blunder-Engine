#include "runtime/project/editor_launch.h"
#include "runtime/project/project_root_cli.h"

#include <cstdlib>
#include <cstring>
#include <utility>

namespace Blunder {

namespace {

bool eq(const char* a, const char* b) {
  return a != nullptr && b != nullptr && std::strcmp(a, b) == 0;
}

bool takeValue(int argc, char** argv, int& i, eastl::string& out) {
  if (i + 1 >= argc || argv[i + 1] == nullptr) {
    return false;
  }
  ++i;
  out = argv[i];
  return true;
}

float parseFloat(const eastl::string& text, float fallback) {
  if (text.empty()) {
    return fallback;
  }
  char* end = nullptr;
  const float v = std::strtof(text.c_str(), &end);
  if (end == text.c_str()) {
    return fallback;
  }
  return v;
}

uint32_t parseU32(const eastl::string& text) {
  if (text.empty()) {
    return 0;
  }
  char* end = nullptr;
  const unsigned long v = std::strtoul(text.c_str(), &end, 10);
  if (end == text.c_str()) {
    return 0;
  }
  return static_cast<uint32_t>(v);
}

EditorSessionLaunch failLaunch(const char* code, const char* message) {
  EditorSessionLaunch options;
  options.ok = false;
  options.failure_code = code;
  options.error = message;
  return options;
}

}  // namespace

bool isMachineCliVerb(const char* arg) {
  return eq(arg, "query") || eq(arg, "op") || eq(arg, "diagnose") ||
         eq(arg, "capture") || eq(arg, "play-frame") || eq(arg, "save") ||
         eq(arg, "ray") || eq(arg, "shapecast") || eq(arg, "group") ||
         eq(arg, "collider") || eq(arg, "scripts.reload");
}

EditorSessionLaunch resolveEditorSessionLaunch(
    int argc, char** argv, bool debug_build,
    const std::filesystem::path& compiled_project_root) {
  std::filesystem::path cli_root;
  bool headless = false;
  bool windowed = false;
  bool mcp = false;
  bool mcp_attach = false;
  eastl::string scene;
  MachineCliArgs cli;

  for (int i = 1; i < argc; ++i) {
    const char* arg = argv[i];
    if (arg == nullptr) {
      continue;
    }
    if (eq(arg, "--project-root")) {
      takeSpacedExistingPath(argc, argv, i, cli_root, isMachineCliVerb);
      continue;
    }
    if (eq(arg, "--headless")) {
      headless = true;
      continue;
    }
    if (eq(arg, "--windowed")) {
      windowed = true;
      continue;
    }
    if (eq(arg, "--mcp-attach")) {
      mcp_attach = true;
      continue;
    }
    if (eq(arg, "--mcp")) {
      mcp = true;
      continue;
    }
    if (eq(arg, "--scene")) {
      takeValue(argc, argv, i, scene);
      continue;
    }
    if (eq(arg, "--subject")) {
      takeValue(argc, argv, i, cli.subject);
      continue;
    }
    if (eq(arg, "--out")) {
      takeValue(argc, argv, i, cli.out_path);
      continue;
    }
    if (eq(arg, "--save")) {
      cli.save = true;
      continue;
    }
    if (eq(arg, "--steps")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.steps = parseU32(value);
      }
      continue;
    }
    if (eq(arg, "--name") || eq(arg, "--entity")) {
      takeValue(argc, argv, i, cli.entity);
      continue;
    }
    if (eq(arg, "--asset")) {
      takeValue(argc, argv, i, cli.asset);
      continue;
    }
    if (eq(arg, "--tx")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.tx = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--ty")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.ty = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--tz")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.tz = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--qx")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.qx = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--qy")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.qy = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--qz")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.qz = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--qw")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.qw = parseFloat(value, 1.0f);
      }
      continue;
    }
    if (eq(arg, "--sx")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.sx = parseFloat(value, 1.0f);
      }
      continue;
    }
    if (eq(arg, "--sy")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.sy = parseFloat(value, 1.0f);
      }
      continue;
    }
    if (eq(arg, "--sz")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.sz = parseFloat(value, 1.0f);
      }
      continue;
    }
    if (eq(arg, "--dx")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.dx = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--dy")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.dy = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--dz")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.dz = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--ox")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.ox = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--oy")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.oy = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--oz")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.oz = parseFloat(value, 0.0f);
      }
      continue;
    }
    if (eq(arg, "--max-distance")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.max_distance = parseFloat(value, 100.0f);
      }
      continue;
    }
    if (eq(arg, "--mask")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.mask = parseU32(value);
      }
      continue;
    }
    if (eq(arg, "--collide-with-areas")) {
      cli.collide_with_areas = true;
      continue;
    }
    if (eq(arg, "--shape")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.sweep_shape = value;
      }
      continue;
    }
    if (eq(arg, "--hx")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.hx = parseFloat(value, 0.5f);
      }
      continue;
    }
    if (eq(arg, "--hy")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.hy = parseFloat(value, 0.5f);
      }
      continue;
    }
    if (eq(arg, "--hz")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.hz = parseFloat(value, 0.5f);
      }
      continue;
    }
    if (eq(arg, "--sphere-radius")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.sphere_radius = parseFloat(value, 0.5f);
      }
      continue;
    }
    if (eq(arg, "--capsule-radius")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.capsule_radius = parseFloat(value, 0.5f);
      }
      continue;
    }
    if (eq(arg, "--capsule-half-height")) {
      eastl::string value;
      if (takeValue(argc, argv, i, value)) {
        cli.capsule_half_height = parseFloat(value, 0.5f);
      }
      continue;
    }
    if (eq(arg, "--no-build")) {
      cli.scripts_build = false;
      continue;
    }
    if (eq(arg, "--build")) {
      cli.scripts_build = true;
      continue;
    }
    if (eq(arg, "--dll")) {
      takeValue(argc, argv, i, cli.scripts_dll_path);
      continue;
    }
    if (arg[0] == '-') {
      continue;
    }
    if (cli.verb.empty() && isMachineCliVerb(arg)) {
      cli.verb = arg;
      continue;
    }
  }

  const bool cli_adapter = !cli.verb.empty();
  if (mcp && cli_adapter) {
    return failLaunch(k_request_launch_adapter_conflict,
                      "Pass --mcp or a CLI verb, not both.");
  }
  if (mcp_attach && (mcp || cli_adapter)) {
    return failLaunch(k_request_launch_adapter_conflict,
                      "Pass --mcp-attach alone, not with --mcp or a CLI verb.");
  }

  if (mcp_attach) {
    EditorSessionLaunch options;
    options.ok = true;
    options.headless = true;
    options.adapter = MachineAdapterKind::mcp_attach;
    options.project_root = cli_root;
    options.scene = scene;
    return options;
  }

  const bool adapter = mcp || cli_adapter;
  if (cli_adapter && windowed) {
    return failLaunch(k_request_adapter_windowed_forbidden,
                      "CLI Editor Session cannot be windowed.");
  }

  if (mcp && windowed) {
    headless = false;
  } else if (adapter) {
    headless = true;
  }

  EditorSessionLaunch options;
  if (!cli_root.empty()) {
    options.ok = true;
    options.project_root = cli_root;
  } else if (!adapter && debug_build && !compiled_project_root.empty()) {
    options.ok = true;
    options.project_root = compiled_project_root;
  } else if (adapter) {
    return failLaunch(k_request_launch_project_root_required,
                      "CLI/MCP requires --project-root <path>.");
  } else {
    options.ok = false;
    options.error =
        "No project root. Launch project_manager.exe, or pass "
        "--project-root <path>.";
    return options;
  }

  options.headless = headless;
  options.scene = scene;
  options.cli = std::move(cli);
  if (mcp) {
    options.adapter = MachineAdapterKind::mcp;
  } else if (cli_adapter) {
    options.adapter = MachineAdapterKind::cli;
  }
  return options;
}

bool mcpShouldListenOnLaunch(const EditorSessionLaunch& launch) {
  return launch.ok && !launch.headless &&
         launch.adapter == MachineAdapterKind::none;
}

}  // namespace Blunder
