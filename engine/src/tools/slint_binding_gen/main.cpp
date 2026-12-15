#include "runtime/function/slint/slint_binding_generator.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

int main(int argc, char** argv) {
  std::filesystem::path cpp_dir;
  std::filesystem::path cs_dir;
  std::filesystem::path all_dir;
  bool umbrella = false;
  std::vector<std::filesystem::path> files;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--cpp-out" && i + 1 < argc) {
      cpp_dir = argv[++i];
    } else if (arg == "--cs-out" && i + 1 < argc) {
      cs_dir = argv[++i];
    } else if (arg == "--all" && i + 1 < argc) {
      all_dir = argv[++i];
      umbrella = true;
    } else if (arg == "--umbrella") {
      umbrella = true;
    } else {
      files.emplace_back(arg);
    }
  }

  if (!all_dir.empty()) {
    const std::vector<std::filesystem::path> defaults =
        Blunder::defaultSlintBindingFiles(all_dir);
    files.insert(files.end(), defaults.begin(), defaults.end());
  }

  if (files.empty()) {
    std::fprintf(stderr,
                 "Usage: slint_binding_gen [--cpp-out <dir>] [--cs-out <dir>] [--umbrella] "
                 "[--all <slint_dir>] [file1.slint ...]\n");
    return 2;
  }

  if (cpp_dir.empty() || cs_dir.empty()) {
    std::filesystem::path auto_cpp;
    std::filesystem::path auto_cs;
    Blunder::resolveSlintBindingOutputDirs(files.front(), auto_cpp, auto_cs);
    if (cpp_dir.empty()) {
      cpp_dir = auto_cpp;
    }
    if (cs_dir.empty()) {
      cs_dir = auto_cs;
    }
  }

  const Blunder::SlintGenerationResult result =
      Blunder::generateSlintBindingsForFiles(files, cpp_dir, cs_dir, umbrella);
  if (!result.ok) {
    std::fprintf(stderr, "slint_binding_gen failed: %s\n", result.error.c_str());
    return 1;
  }
  std::printf("Generated bindings for %zu component(s) (%zu file(s) updated).\n",
              result.components.size(), result.written_files.size());
  return 0;
}
