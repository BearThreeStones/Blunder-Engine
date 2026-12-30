#pragma once

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/function/editor/authorship_system.h"
#include "runtime/function/render/scene_thumbnail/capture.h"
#include "runtime/function/script/scripts_builder.h"
#include "runtime/project/authorship_issue.h"
#include "runtime/project/editor_launch.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace Blunder {

class DotNetHost;
class EditorCamera;
class EditorSceneEditSystem;
class FileSystem;
class PhysicsManager;
class PlaySessionController;
class SceneInstance;
class SceneThumbnailRenderService;

inline constexpr const char* k_request_launch_scene_required =
    "launch.scene_required";
inline constexpr const char* k_request_cli_out_required = "cli.out_required";
inline constexpr const char* k_request_cli_save_required = "cli.save_required";
inline constexpr const char* k_request_cli_subject_required =
    "cli.subject_required";
inline constexpr const char* k_request_cli_save_unsupported =
    "cli.save_unsupported";
inline constexpr const char* k_request_play_not_playing = "play.not_playing";
inline constexpr const char* k_request_viewport_no_camera = "viewport.no_camera";
inline constexpr const char* k_request_viewport_lookat_required =
    "viewport.lookat_required";
inline constexpr const char* k_request_vrs_window_required =
    "vrs.window_required";
inline constexpr const char* k_request_select_name_required =
    "select.name_required";
inline constexpr const char* k_request_select_unknown = "select.unknown";
inline constexpr const char* k_request_scripts_project_root_required =
    "scripts.project_root_required";
inline constexpr const char* k_request_scripts_build_failed =
    "scripts.build_failed";
inline constexpr const char* k_request_scripts_missing_output =
    "scripts.missing_output";
inline constexpr const char* k_request_scripts_load_failed =
    "scripts.load_failed";
inline constexpr const char* k_request_scripts_play_ipc_failed =
    "scripts.play_ipc_failed";
inline constexpr const char* k_request_scripts_play_ipc_timeout =
    "scripts.play_ipc_timeout";

struct MachineScriptsReloadResult {
  bool built{false};
  bool catalog_refreshed{false};
  eastl::string dll_path;
  eastl::string target;  // "in_process" | "play_ipc" | "catalog_only"
  bool runtime_reloaded{false};
  bool old_alc_unloaded{true};
  uint32_t remounted_count{0};
  uint32_t skipped_count{0};
  eastl::vector<eastl::string> skipped_types;
};

struct MachineAdapterHost {
  std::filesystem::path project_root;
  AuthorshipSystem* authorship{nullptr};
  FileSystem* file_system{nullptr};
  SceneInstance* live_scene{nullptr};
  PlaySessionController* play{nullptr};
  SceneThumbnailRenderService* thumbs{nullptr};
  EditorSceneEditSystem* scene_edit{nullptr};
  EditorCamera* editor_camera{nullptr};
  PhysicsManager* physics{nullptr};
  DotNetHost* dotnet_host{nullptr};
  std::function<void()> pump;
  std::function<CaptureResult(const CaptureRequest&)> capture_override;
  std::function<bool()> save_live;
  std::function<ScriptsBuildResult(const std::filesystem::path&)>
      build_scripts_override;
};

struct MachineResult {
  bool ok{false};
  eastl::string failure_code;
  eastl::vector<Issue> issues;
  eastl::vector<eastl::string> names;
  AuthorshipEntityQuery entity{};
  bool has_entity{false};
  uint32_t width{0};
  uint32_t height{0};
  eastl::vector<uint8_t> png;
  eastl::string out_path;
  bool has_camera{false};
  Vec3 camera_eye{0.0f};
  Vec3 camera_target{0.0f};
  Vec3 camera_up{0.0f, 0.0f, 1.0f};
  Vec3 camera_forward{0.0f, 1.0f, 0.0f};
  float camera_yaw{0.0f};
  float camera_pitch{0.0f};
  float camera_distance{0.0f};
  float camera_fov{0.0f};
  float camera_near{0.0f};
  float camera_far{0.0f};
  bool has_vrs{false};
  bool vrs_extension{false};
  bool vrs_attachment{false};
  bool vrs_forced_off{false};
  bool vrs_rate_mask{false};
  bool viewport_deferred{false};
  bool software_vrs{false};
  bool camera_preview_visible{false};
  bool headless_host{false};
  uint32_t vrs_texel_w{0};
  uint32_t vrs_texel_h{0};
  eastl::string gpu_name;
  bool has_physics_hit{false};
  bool physics_hit{false};
  bool physics_is_area{false};
  float physics_distance{0.0f};
  Vec3 physics_point{0.0f};
  Vec3 physics_normal{0.0f, 0.0f, 1.0f};
  eastl::string physics_groups;
  eastl::string collider_shape;
  eastl::string collider_body;
  bool has_scripts_reload{false};
  MachineScriptsReloadResult scripts_reload;
  int exit_code{1};
};

bool encodeRgbaToPngFile(const uint8_t* rgba, uint32_t width, uint32_t height,
                         const std::filesystem::path& path);
bool encodeRgbaToPngBytes(const uint8_t* rgba, uint32_t width, uint32_t height,
                          eastl::vector<uint8_t>& out_png);
std::string base64Encode(const uint8_t* data, size_t size);
std::string machineResultJson(const MachineResult& result);
void dispatchMachineAdapter(const EditorSessionLaunch& launch,
                            MachineAdapterHost& host, MachineResult& out);

}  // namespace Blunder
