#pragma once

#include "runtime/core/base/core_export.h"

#include <filesystem>
#include <string>

namespace Blunder {

struct PlayerLaunch {
  bool ok{false};
  std::filesystem::path project_root;
  std::string scene;
  std::string play_ipc;
  bool headless{false};
  std::string replay_script;
  std::string replay_out;
  int resolution_w{0};
  int resolution_h{0};
  bool has_position{false};
  int pos_x{0};
  int pos_y{0};
  float replay_fixed_dt{0.0f};
  std::string replay_capture_source{"auto"};
  std::string save_dir;
  std::string error;
};

/// Parses `engine_player` CLI: `--project-root`, `--scene`, optional
/// `--play-ipc`, `--headless`, `--resolution <W>x<H>`, `--save-dir <dir>`,
/// `--replay-script <path>`, `--replay-out <dir>`, `--replay-fixed-dt <sec>`,
/// `--replay-capture-source auto|offscreen|window`.
BLUNDER_CORE_API PlayerLaunch parsePlayerLaunch(int argc, char** argv);

}  // namespace Blunder
