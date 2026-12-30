#include "runtime/project/external_editor.h"

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_eq_str(const char* label, const eastl::string& got,
                   const char* want) {
  if (got != want) {
    std::fprintf(stderr, "FAIL %s: got '%s' want '%s'\n", label, got.c_str(),
                 want);
    ++g_failures;
  }
}

fs::path makeTempDir(const char* prefix) {
  const fs::path root =
      fs::temp_directory_path() /
      (std::string(prefix) +
       std::to_string(static_cast<unsigned long long>(
           std::chrono::steady_clock::now().time_since_epoch().count())));
  fs::create_directories(root);
  return root;
}

}  // namespace

int main() {
  using namespace Blunder;

  const fs::path tmp = makeTempDir("blunder_external_editor_");

  // 1) Settings store defaults and YAML round-trip
  {
    const fs::path cfg_path = tmp / "config" / "external_editor.yaml";
    ExternalEditorSettingsStore::setStorePathForTest(
        eastl::string(cfg_path.string().c_str()));

    const ExternalEditorSettings def = ExternalEditorSettingsStore::load();
    expect_eq_str("default exe", def.executable, "code");
    expect_eq_str("default args", def.args_template, "-g {file}:{line}");

    ExternalEditorSettings custom{};
    custom.executable = "cursor";
    custom.args_template = "--reuse-window --goto \"{file}:{line}\" \"{project}\"";
    ExternalEditorSettingsStore::save(custom);

    const ExternalEditorSettings loaded = ExternalEditorSettingsStore::load();
    expect_eq_str("saved exe", loaded.executable, "cursor");
    expect_eq_str("saved args", loaded.args_template,
                  "--reuse-window --goto \"{file}:{line}\" \"{project}\"");

    ExternalEditorSettingsStore::setStorePathForTest(eastl::string());
  }

  // 2) Argv builder: placeholders, spaces, line clamp, and shell metacharacters
  {
    ExternalEditorSettings settings{};
    settings.executable = "code";
    settings.args_template = "-g \"{file}:{line}\" --folder-uri \"{project}\"";

    const fs::path tricky_file =
        tmp / "My Scripts" / "a;echo pwned&$(id).cs";
    const eastl::vector<eastl::string> argv =
        buildExternalEditorArgv(settings, tricky_file, 0, tmp);

    expect_true("argv count == 4", argv.size() == 4);
    if (argv.size() == 4) {
      expect_eq_str("argv[0]", argv[0], "-g");
      const std::string want_file = tricky_file.generic_string() + ":1";
      expect_eq_str("argv[1] preserves metachars and clamps line to 1",
                    argv[1], want_file.c_str());
      expect_eq_str("argv[2]", argv[2], "--folder-uri");
      expect_eq_str("argv[3]", argv[3], tmp.generic_string().c_str());
    }
  }

  // 3) resolveBehaviourScriptLocation: exact namespace+class, skip bin/obj,
  //    filename fallback, missing type
  {
    const fs::path proj = tmp / "proj";
    fs::create_directories(proj / "Scripts" / "Gameplay");
    fs::create_directories(proj / "Scripts" / "bin" / "Debug");
    fs::create_directories(proj / "Scripts" / "obj");
    fs::create_directories(proj / "Assets" / "Fallback");

    {
      std::ofstream out(proj / "Scripts" / "bin" / "Debug" / "Player.cs",
                        std::ios::binary);
      out << "namespace Demo;\nclass Player {}\n";
    }
    {
      std::ofstream out(proj / "Scripts" / "obj" / "Generated.cs",
                        std::ios::binary);
      out << "namespace Demo;\nclass OnlyInObj {}\n";
    }
    {
      std::ofstream out(proj / "Scripts" / "Gameplay" / "PlayerMove.cs",
                        std::ios::binary);
      out << "using Blunder;\n"
             "\n"
             "namespace Demo.Gameplay;\n"
             "\n"
             "public sealed class Player : Behaviour\n"
             "{\n"
             "}\n";
    }
    {
      std::ofstream out(proj / "Assets" / "Fallback" / "OtherNs.cs",
                        std::ios::binary);
      out << "namespace Other;\n"
             "public class Player {}\n";
    }
    {
      std::ofstream out(proj / "Scripts" / "NameOnly.cs", std::ios::binary);
      out << "// no class declaration here\n";
    }

    const BehaviourScriptLocation exact =
        resolveBehaviourScriptLocation(proj, "Demo.Gameplay.Player");
    expect_true("exact match found", exact.found);
    expect_true("exact match skips bin/",
                exact.file.filename() == "PlayerMove.cs");
    expect_true("exact match line == 5", exact.line == 5);

    const BehaviourScriptLocation skipped =
        resolveBehaviourScriptLocation(proj, "Demo.OnlyInObj");
    expect_true("obj/ file skipped", !skipped.found);

    const BehaviourScriptLocation fallback =
        resolveBehaviourScriptLocation(proj, "Unknown.NameOnly");
    expect_true("filename fallback found", fallback.found);
    expect_true("filename fallback file",
                fallback.file.filename() == "NameOnly.cs");
    expect_true("filename fallback line == 1", fallback.line == 1);

    const BehaviourScriptLocation missing =
        resolveBehaviourScriptLocation(proj, "Demo.DoesNotExist");
    expect_true("missing returns not found", !missing.found);
  }

  // 4) launchExternalEditor passes exact executable + argv to spawn override
  {
    ExternalEditorSettings settings{};
    settings.executable = "code";
    settings.args_template = "-g {file}:{line}";

    eastl::string captured_exe;
    eastl::vector<eastl::string> captured_args;
    eastl::string err;

    const fs::path target = tmp / "Hero.cs";
    const bool ok = launchExternalEditor(
        settings, target, 42, tmp, &err,
        [&](const eastl::string& exe, const eastl::vector<eastl::string>& args,
            eastl::string&) {
          captured_exe = exe;
          captured_args = args;
          return true;
        });

    expect_true("launch succeeded via mock", ok);
    expect_eq_str("mock exe", captured_exe, "code");
    expect_true("mock args size == 2", captured_args.size() == 2);
    if (captured_args.size() == 2) {
      expect_eq_str("mock args[0]", captured_args[0], "-g");
      const std::string want = target.generic_string() + ":42";
      expect_eq_str("mock args[1]", captured_args[1], want.c_str());
    }
  }

  fs::remove_all(tmp);

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("external_editor_test: all passed\n");
  return 0;
}
