#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/vector.h"

#include <filesystem>

#include "runtime/project/authorship_issue.h"

namespace Blunder {

class Scene;
class SceneInstance;

/// Play-rule Diagnose: Camera + Scripts dirtiness. Never compiles or Cooks.
BLUNDER_CORE_API void diagnosePlayRuleSet(const Scene& scene,
                         const std::filesystem::path& project_root,
                         eastl::vector<Issue>& out_issues);

BLUNDER_CORE_API void diagnosePlayRuleSet(const SceneInstance& scene,
                         const std::filesystem::path& project_root,
                         eastl::vector<Issue>& out_issues);

BLUNDER_CORE_API void appendPlayCameraIssues(const Scene& scene, eastl::vector<Issue>& out_issues);
BLUNDER_CORE_API void appendPlayCameraIssues(const SceneInstance& scene,
                            eastl::vector<Issue>& out_issues);
BLUNDER_CORE_API void appendPlayScriptsIssues(const std::filesystem::path& project_root,
                             eastl::vector<Issue>& out_issues);

}  // namespace Blunder
