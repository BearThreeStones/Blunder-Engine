#pragma once

#include "EASTL/string.h"

#include <cstdint>
#include <filesystem>

namespace Blunder {

inline constexpr const char* k_request_launch_project_root_required =
    "launch.project_root_required";
inline constexpr const char* k_request_launch_adapter_conflict =
    "launch.adapter_conflict";
inline constexpr const char* k_request_adapter_windowed_forbidden =
    "adapter.windowed_forbidden";

enum class MachineAdapterKind : uint8_t {
  none = 0,
  mcp,
  cli,
  mcp_attach,
};

struct MachineCliArgs {
  eastl::string verb;
  eastl::string subject;
  eastl::string out_path;
  eastl::string entity;
  eastl::string asset;
  bool save{false};
  uint32_t steps{0};
  float tx{0.0f};
  float ty{0.0f};
  float tz{0.0f};
  float qx{0.0f};
  float qy{0.0f};
  float qz{0.0f};
  float qw{1.0f};
  float sx{1.0f};
  float sy{1.0f};
  float sz{1.0f};
  float dx{0.0f};
  float dy{0.0f};
  float wheel{0.0f};
  float eye_x{0.0f};
  float eye_y{0.0f};
  float eye_z{0.0f};
  float target_x{0.0f};
  float target_y{0.0f};
  float target_z{0.0f};
  bool has_eye{false};
  bool has_target{false};
  bool enabled{false};
  bool has_enabled{false};
  float ox{0.0f};
  float oy{0.0f};
  float oz{0.0f};
  float dz{0.0f};
  float max_distance{100.0f};
  uint32_t mask{0xFFFFFFFFu};
  bool collide_with_areas{false};
  eastl::string sweep_shape;
  float hx{0.5f};
  float hy{0.5f};
  float hz{0.5f};
  float sphere_radius{0.5f};
  float capsule_radius{0.5f};
  float capsule_half_height{0.5f};
  eastl::string primary_group;
  float leash_length{0.0f};
  bool has_leash_length{false};
  bool magnet_enabled{false};
  bool has_magnet{false};
  float magnet_x{0.0f};
  float magnet_y{0.0f};
  float magnet_z{0.0f};
  float magnet_radius{3.0f};
  eastl::string dog_group;
  eastl::string handler_group;
  eastl::string pivot_group;
  float max_length{6.0f};
  bool has_max_length{false};
};

struct EditorSessionLaunch {
  bool ok{false};
  std::filesystem::path project_root;
  bool headless{false};
  eastl::string error;
  eastl::string failure_code;
  MachineAdapterKind adapter{MachineAdapterKind::none};
  eastl::string scene;
  MachineCliArgs cli;
};

bool isMachineCliVerb(const char* arg);

/// Resolves the Editor Session project root for `engine_editor`.
/// Prefer `--project-root` (unquoted paths with spaces are rejoined while
/// the joined path exists); else Debug `compiled_project_root` when allowed
/// and this is not a CLI/MCP adapter launch.
/// `--mcp` or a CLI verb implies Headless unless `--mcp --windowed`.
/// `--mcp-attach` is a stdio bridge to the windowed editor pipe; it does not
/// open a Session and does not require `--project-root`.
/// Adapters require `--project-root`. CLI + `--windowed` stays forbidden.
EditorSessionLaunch resolveEditorSessionLaunch(
    int argc, char** argv, bool debug_build,
    const std::filesystem::path& compiled_project_root);

/// Windowed `engine_editor` (double-click, Project Manager, `--project-root`)
/// hosts the local MCP named-pipe / Unix-socket server. Headless, `--mcp`
/// stdio, CLI, and `--mcp-attach` do not.
bool mcpShouldListenOnLaunch(const EditorSessionLaunch& launch);

}  // namespace Blunder
