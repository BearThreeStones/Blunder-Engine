#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

#include <filesystem>

namespace Blunder {

struct ScriptsBuildResult {
  bool ok{false};
  eastl::string error;
  std::filesystem::path output_dll;
};

/// Invokes `dotnet build` on the Project `Scripts/*.csproj` and places
/// output under `<project>/.blunder/scripts_bin`. Passes
/// `-p:BlunderEngineDir=` pointing at the directory beside the running
/// executable (where `Blunder.Api.dll` is staged).
BLUNDER_CORE_API ScriptsBuildResult buildProjectScripts(
    const std::filesystem::path& project_root);

/// Resolves the built game assembly DLL under `<project>/.blunder/scripts_bin`
/// matching `Scripts/*.csproj` (or the first non-engine DLL in that folder).
BLUNDER_CORE_API std::filesystem::path findProjectGameAssemblyDll(
    const std::filesystem::path& project_root);

/// Regenerates `<project>/.blunder/behaviour_catalog.json` from `game_dll`
/// using `Blunder.ScriptsCatalog.dll`. Returns true when the catalog file was
/// written successfully.
BLUNDER_CORE_API bool refreshProjectBehaviourCatalog(
    const std::filesystem::path& project_root,
    const std::filesystem::path& game_dll);

/// Ensures `<project>/.blunder/behaviour_catalog.json` exists and is up to date
/// relative to `Scripts/*.cs` / `*.csproj`. Reuses an existing built game DLL
/// when possible, or invokes `buildProjectScripts` if none exists yet.
BLUNDER_CORE_API bool ensureProjectBehaviourCatalog(
    const std::filesystem::path& project_root);

}  // namespace Blunder
