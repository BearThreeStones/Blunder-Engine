#pragma once

#include "runtime/core/base/core_export.h"

#include <filesystem>
#include <functional>

#include "EASTL/string.h"
#include "EASTL/vector.h"

namespace Blunder {

struct ExternalEditorSettings {
  eastl::string executable{"code"};
  eastl::string args_template{"-g {file}:{line}"};
};

struct BehaviourScriptLocation {
  std::filesystem::path file;
  int line{1};
  bool found{false};
};

using ExternalEditorSpawnFn = std::function<bool(
    const eastl::string& executable, const eastl::vector<eastl::string>& args,
    eastl::string& out_error)>;

/// Load/save external code editor preferences under the user config directory
/// (e.g. %APPDATA%/Blunder/external_editor.yaml or ~/.config/Blunder/external_editor.yaml).
class BLUNDER_CORE_API ExternalEditorSettingsStore {
 public:
  static ExternalEditorSettings load();
  static void save(const ExternalEditorSettings& settings);
  static ExternalEditorSettings defaults() { return ExternalEditorSettings{}; }

  /// Override config path for tests; empty restores default store location.
  static void setStorePathForTest(const eastl::string& absolute_path);
};

/// Split `args_template` respecting single/double quotes and substitute
/// `{file}`, `{line}` (clamped >= 1), and `{project}` per argument token.
/// Never invokes a shell.
BLUNDER_CORE_API eastl::vector<eastl::string> buildExternalEditorArgv(
    const ExternalEditorSettings& settings, const std::filesystem::path& file,
    int line, const std::filesystem::path& project_root = {});

/// Resolve a C# Behaviour CLR type name (e.g. "MyGame.PlayerController" or
/// "PlayerController") to its source file and 1-based declaration line by
/// scanning `<project_root>/Scripts/` (skipping bin/obj) and `<project_root>/Assets/`.
BLUNDER_CORE_API BehaviourScriptLocation resolveBehaviourScriptLocation(
    const std::filesystem::path& project_root,
    const eastl::string& clr_type_name);

/// Launch the configured external editor directly without spawning a shell.
/// Provide `spawn_override` in unit tests to capture the exact executable and argv.
BLUNDER_CORE_API bool launchExternalEditor(
    const ExternalEditorSettings& settings, const std::filesystem::path& file,
    int line = 1, const std::filesystem::path& project_root = {},
    eastl::string* out_error = nullptr,
    ExternalEditorSpawnFn spawn_override = {});

}  // namespace Blunder
