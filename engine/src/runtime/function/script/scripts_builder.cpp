#include "runtime/function/script/scripts_builder.h"

#include "runtime/project/project_file.h"

#include <cstdio>
#include <cstdlib>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Blunder {

namespace {

namespace fs = std::filesystem;

fs::path queryExecutableDir() {
#ifdef _WIN32
  wchar_t buffer[MAX_PATH];
  const DWORD len = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
  if (len == 0 || len >= MAX_PATH) {
    return {};
  }
  return fs::path(buffer).parent_path();
#else
  std::error_code ec;
  return fs::current_path(ec);
#endif
}

fs::path findScriptsCsproj(const fs::path& project_root) {
  const fs::path scripts = project_root / "Scripts";
  std::error_code ec;
  if (!fs::is_directory(scripts, ec)) {
    return {};
  }
  for (const fs::directory_entry& entry : fs::directory_iterator(scripts, ec)) {
    if (ec) {
      break;
    }
    if (!entry.is_regular_file(ec)) {
      continue;
    }
    if (entry.path().extension() == ".csproj") {
      return entry.path();
    }
  }
  return {};
}

fs::path findBuiltDll(const fs::path& out_dir, const fs::path& csproj) {
  const fs::path expected = out_dir / (csproj.stem().string() + ".dll");
  std::error_code ec;
  if (fs::is_regular_file(expected, ec)) {
    return expected;
  }
  if (!fs::is_directory(out_dir, ec)) {
    return {};
  }
  for (const fs::directory_entry& entry : fs::directory_iterator(out_dir, ec)) {
    if (ec) {
      break;
    }
    if (!entry.is_regular_file(ec)) {
      continue;
    }
    if (entry.path().extension() != ".dll") {
      continue;
    }
    const std::string name = entry.path().filename().string();
    if (name == "Blunder.Api.dll" || name == "Blunder.ScriptHost.dll") {
      continue;
    }
    return entry.path();
  }
  return {};
}

#ifdef _WIN32
std::wstring quoteWindowsArg(const std::wstring& arg) {
  if (arg.find_first_of(L" \t\"") == std::wstring::npos) {
    return arg;
  }
  std::wstring out = L"\"";
  for (wchar_t c : arg) {
    if (c == L'"') {
      out += L"\\\"";
    } else {
      out += c;
    }
  }
  out += L'"';
  return out;
}

bool runDotnetBuild(const fs::path& csproj, const fs::path& out_dir,
                    const fs::path& engine_dir, eastl::string& out_error) {
  std::wstring command_line = L"dotnet build ";
  command_line += quoteWindowsArg(csproj.wstring());
  // `--no-incremental` is required. A prior `dotnet build` into Scripts/bin
  // marks the project up to date and then `dotnet build -o scripts_bin`
  // exits 0 without writing the DLL Play actually loads.
  command_line += L" -c Debug --no-incremental -o ";
  command_line += quoteWindowsArg(out_dir.wstring());
  if (!engine_dir.empty()) {
    command_line += L" -p:BlunderEngineDir=";
    // Trailing separator so $(BlunderEngineDir)Blunder.Api.dll concatenates.
    fs::path dir = engine_dir;
    std::wstring dir_str = dir.wstring();
    if (!dir_str.empty() && dir_str.back() != L'\\' && dir_str.back() != L'/') {
      dir_str.push_back(L'\\');
    }
    command_line += quoteWindowsArg(dir_str);
  }

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::wstring mutable_cmd = command_line;
  const BOOL ok =
      CreateProcessW(nullptr, mutable_cmd.data(), nullptr, nullptr, FALSE,
                     CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  if (!ok) {
    out_error = "failed to start dotnet build";
    return false;
  }
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD exit_code = 1;
  GetExitCodeProcess(pi.hProcess, &exit_code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  if (exit_code != 0) {
    out_error = "dotnet build failed";
    return false;
  }
  return true;
}

bool runDotnetCatalog(const fs::path& catalog_dll, const fs::path& game_dll,
                      const fs::path& out_json) {
  std::wstring command_line = L"dotnet ";
  command_line += quoteWindowsArg(catalog_dll.wstring());
  command_line += L" ";
  command_line += quoteWindowsArg(game_dll.wstring());
  command_line += L" ";
  command_line += quoteWindowsArg(out_json.wstring());

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::wstring mutable_cmd = command_line;
  const BOOL ok =
      CreateProcessW(nullptr, mutable_cmd.data(), nullptr, nullptr, FALSE,
                     CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  if (!ok) {
    return false;
  }
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD exit_code = 1;
  GetExitCodeProcess(pi.hProcess, &exit_code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return exit_code == 0;
}
#else
bool runDotnetBuild(const fs::path& csproj, const fs::path& out_dir,
                    const fs::path& engine_dir, eastl::string& out_error) {
  eastl::string command = "dotnet build \"";
  command += csproj.string().c_str();
  command += "\" -c Debug --no-incremental -o \"";
  command += out_dir.string().c_str();
  command += "\"";
  if (!engine_dir.empty()) {
    command += " -p:BlunderEngineDir=\"";
    command += engine_dir.string().c_str();
    if (!command.empty() && command.back() != '/') {
      command += "/";
    }
    command += "\"";
  }
  const int rc = std::system(command.c_str());
  if (rc != 0) {
    out_error = "dotnet build failed";
    return false;
  }
  return true;
}

bool runDotnetCatalog(const fs::path& catalog_dll, const fs::path& game_dll,
                      const fs::path& out_json) {
  eastl::string command = "dotnet \"";
  command += catalog_dll.string().c_str();
  command += "\" \"";
  command += game_dll.string().c_str();
  command += "\" \"";
  command += out_json.string().c_str();
  command += "\"";
  return std::system(command.c_str()) == 0;
}
#endif

void tryRefreshBehaviourCatalog(const fs::path& project_root,
                                const fs::path& output_dll) {
  (void)refreshProjectBehaviourCatalog(project_root, output_dll);
}

}  // namespace

std::filesystem::path findProjectGameAssemblyDll(
    const std::filesystem::path& project_root) {
  if (project_root.empty()) {
    return {};
  }
  const fs::path csproj = findScriptsCsproj(project_root);
  const fs::path out_dir = project_root / ".blunder" / "scripts_bin";
  if (!csproj.empty()) {
    return findBuiltDll(out_dir, csproj);
  }
  std::error_code ec;
  if (!fs::is_directory(out_dir, ec)) {
    return {};
  }
  for (const fs::directory_entry& entry : fs::directory_iterator(out_dir, ec)) {
    if (ec) {
      break;
    }
    if (!entry.is_regular_file(ec) || entry.path().extension() != ".dll") {
      continue;
    }
    const std::string name = entry.path().filename().string();
    if (name == "Blunder.Api.dll" || name == "Blunder.ScriptHost.dll") {
      continue;
    }
    return entry.path();
  }
  return {};
}

bool refreshProjectBehaviourCatalog(const std::filesystem::path& project_root,
                                    const std::filesystem::path& game_dll) {
  if (project_root.empty() || game_dll.empty()) {
    return false;
  }
  std::error_code ec;
  if (!fs::is_regular_file(game_dll, ec)) {
    return false;
  }

  const fs::path engine_dir = queryExecutableDir();
  if (engine_dir.empty()) {
    std::fprintf(stderr,
                 "warning: behaviour catalog skipped (executable dir unknown)\n");
    return false;
  }

  const fs::path catalog_dll = engine_dir / "Blunder.ScriptsCatalog.dll";
  if (!fs::is_regular_file(catalog_dll, ec)) {
    std::fprintf(stderr,
                 "warning: behaviour catalog skipped (ScriptsCatalog missing)\n");
    return false;
  }

  const fs::path out_json =
      project_root / ".blunder" / "behaviour_catalog.json";
  fs::create_directories(out_json.parent_path(), ec);
  if (ec) {
    std::fprintf(stderr,
                 "warning: behaviour catalog skipped (cannot create .blunder)\n");
    return false;
  }

  if (!runDotnetCatalog(catalog_dll, game_dll, out_json)) {
    std::fprintf(stderr,
                 "warning: behaviour catalog refresh failed; keeping prior "
                 "catalog if present\n");
    return false;
  }
  return fs::is_regular_file(out_json, ec);
}

ScriptsBuildResult buildProjectScripts(const fs::path& project_root) {
  ScriptsBuildResult result;
  if (project_root.empty()) {
    result.error = "project root is required";
    return result;
  }
  if (!isProjectDirectory(project_root)) {
    result.error = "not a Blunder project";
    return result;
  }

  const fs::path csproj = findScriptsCsproj(project_root);
  if (csproj.empty()) {
    result.error = "Scripts/*.csproj not found";
    return result;
  }

  const fs::path out_dir = project_root / ".blunder" / "scripts_bin";
  std::error_code ec;
  fs::create_directories(out_dir, ec);
  if (ec) {
    result.error = "failed to create scripts_bin";
    return result;
  }

  const fs::path engine_dir = queryExecutableDir();
  if (!runDotnetBuild(csproj, out_dir, engine_dir, result.error)) {
    return result;
  }

  result.output_dll = findBuiltDll(out_dir, csproj);
  if (result.output_dll.empty()) {
    result.error = "dotnet build succeeded but output DLL missing";
    return result;
  }
  result.ok = true;
  result.error.clear();
  tryRefreshBehaviourCatalog(project_root, result.output_dll);
  return result;
}

bool ensureProjectBehaviourCatalog(const fs::path& project_root) {
  if (project_root.empty() || !isProjectDirectory(project_root)) {
    return false;
  }
  const fs::path csproj = findScriptsCsproj(project_root);
  if (csproj.empty()) {
    return false;
  }
  const fs::path catalog_json =
      project_root / ".blunder" / "behaviour_catalog.json";
  std::error_code ec;
  bool stale = !fs::is_regular_file(catalog_json, ec);
  if (!stale) {
    const auto catalog_time = fs::last_write_time(catalog_json, ec);
    if (ec) {
      stale = true;
    } else {
      const auto csproj_time = fs::last_write_time(csproj, ec);
      if (!ec && csproj_time > catalog_time) {
        stale = true;
      }
      const fs::path scripts_dir = csproj.parent_path();
      if (!stale && fs::is_directory(scripts_dir, ec)) {
        for (const auto& entry :
             fs::recursive_directory_iterator(scripts_dir, ec)) {
          if (ec || !entry.is_regular_file(ec)) continue;
          if (entry.path().extension() == ".cs") {
            const auto t = fs::last_write_time(entry.path(), ec);
            if (!ec && t > catalog_time) {
              stale = true;
              break;
            }
          }
        }
      }
    }
  }
  if (!stale) {
    return true;
  }

  // Try inspecting an already-built DLL before invoking a full dotnet build.
  const fs::path search_dirs[] = {
      project_root / ".blunder" / "scripts_bin",
      csproj.parent_path() / "bin" / "Release" / "net8.0",
      csproj.parent_path() / "bin" / "Debug" / "net8.0",
  };
  const fs::path engine_dir = queryExecutableDir();
  const fs::path catalog_dll = engine_dir / "Blunder.ScriptsCatalog.dll";
  if (fs::is_regular_file(catalog_dll, ec)) {
    fs::path best_dll;
    fs::file_time_type best_time{};
    for (const fs::path& dir : search_dirs) {
      if (!fs::is_directory(dir, ec)) continue;
      const fs::path candidate = findBuiltDll(dir, csproj);
      if (candidate.empty() || !fs::is_regular_file(candidate, ec)) continue;
      const auto t = fs::last_write_time(candidate, ec);
      if (best_dll.empty() || t > best_time) {
        best_dll = candidate;
        best_time = t;
      }
    }
    if (!best_dll.empty()) {
      bool dll_fresh = true;
      const fs::path scripts_dir = csproj.parent_path();
      if (fs::is_directory(scripts_dir, ec)) {
        for (const auto& entry :
             fs::recursive_directory_iterator(scripts_dir, ec)) {
          if (ec || !entry.is_regular_file(ec)) continue;
          if (entry.path().extension() == ".cs") {
            const auto t = fs::last_write_time(entry.path(), ec);
            if (!ec && t > best_time) {
              dll_fresh = false;
              break;
            }
          }
        }
      }
      if (dll_fresh) {
        fs::create_directories(catalog_json.parent_path(), ec);
        if (runDotnetCatalog(catalog_dll, best_dll, catalog_json)) {
          return fs::is_regular_file(catalog_json, ec);
        }
      }
    }
  }

  const ScriptsBuildResult built = buildProjectScripts(project_root);
  return built.ok && fs::is_regular_file(catalog_json, ec);
}

}  // namespace Blunder
