#include "runtime/project/external_editor.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <yaml-cpp/yaml.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <spawn.h>
extern char** environ;
#endif

namespace Blunder {

namespace fs = std::filesystem;

namespace {

eastl::string g_external_editor_store_override;

fs::path defaultStorePath() {
#if defined(_WIN32)
  const char* appdata = std::getenv("APPDATA");
  if (appdata != nullptr && appdata[0] != '\0') {
    return fs::path(appdata) / "Blunder" / "external_editor.yaml";
  }
  return fs::path("Blunder") / "external_editor.yaml";
#else
  const char* xdg = std::getenv("XDG_CONFIG_HOME");
  if (xdg != nullptr && xdg[0] != '\0') {
    return fs::path(xdg) / "Blunder" / "external_editor.yaml";
  }
  const char* home = std::getenv("HOME");
  if (home != nullptr && home[0] != '\0') {
    return fs::path(home) / ".config" / "Blunder" / "external_editor.yaml";
  }
  return fs::path("Blunder") / "external_editor.yaml";
#endif
}

fs::path storePath() {
  if (!g_external_editor_store_override.empty()) {
    return fs::path(g_external_editor_store_override.c_str());
  }
  return defaultStorePath();
}

std::string toLowerAscii(std::string_view input) {
  std::string out(input);
  for (char& ch : out) {
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
  }
  return out;
}

bool isIdentChar(char ch) {
  return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
         (ch >= '0' && ch <= '9') || ch == '_';
}

bool isSkippedBuildDirName(std::string_view name) {
  const std::string lower = toLowerAscii(name);
  return lower == "bin" || lower == "obj";
}

std::string replaceAll(std::string text, std::string_view needle,
                       std::string_view replacement) {
  if (needle.empty()) {
    return text;
  }
  size_t pos = 0;
  while ((pos = text.find(needle, pos)) != std::string::npos) {
    text.replace(pos, needle.size(), replacement);
    pos += replacement.size();
  }
  return text;
}

eastl::vector<eastl::string> splitArgTemplate(const eastl::string& tmpl) {
  eastl::vector<eastl::string> tokens;
  std::string current;
  bool in_token = false;
  char quote = '\0';

  const char* raw = tmpl.c_str();
  const size_t len = tmpl.size();
  for (size_t i = 0; i < len; ++i) {
    const char ch = raw[i];
    if (quote != '\0') {
      if (ch == quote) {
        quote = '\0';
      } else if (quote == '"' && ch == '\\' && i + 1 < len &&
                 (raw[i + 1] == '"' || raw[i + 1] == '\\')) {
        current.push_back(raw[++i]);
      } else {
        current.push_back(ch);
      }
      continue;
    }

    if (std::isspace(static_cast<unsigned char>(ch))) {
      if (in_token) {
        tokens.push_back(eastl::string(current.c_str()));
        current.clear();
        in_token = false;
      }
      continue;
    }

    in_token = true;
    if (ch == '"' || ch == '\'') {
      quote = ch;
    } else {
      current.push_back(ch);
    }
  }

  if (in_token) {
    tokens.push_back(eastl::string(current.c_str()));
  }
  return tokens;
}

std::string trimAscii(std::string_view sv) {
  size_t start = 0;
  while (start < sv.size() &&
         std::isspace(static_cast<unsigned char>(sv[start]))) {
    ++start;
  }
  size_t end = sv.size();
  while (end > start &&
         std::isspace(static_cast<unsigned char>(sv[end - 1]))) {
    --end;
  }
  return std::string(sv.substr(start, end - start));
}

bool containsClassDeclaration(const std::string& line,
                              const std::string& short_name) {
  // Match `class <ShortName>` as a standalone keyword + identifier token.
  size_t pos = 0;
  while ((pos = line.find("class", pos)) != std::string::npos) {
    const bool left_ok = (pos == 0) || !isIdentChar(line[pos - 1]);
    const size_t after_kw = pos + 5;
    const bool right_ws =
        after_kw < line.size() &&
        std::isspace(static_cast<unsigned char>(line[after_kw]));
    if (left_ok && right_ws) {
      size_t name_start = after_kw;
      while (name_start < line.size() &&
             std::isspace(static_cast<unsigned char>(line[name_start]))) {
        ++name_start;
      }
      if (line.compare(name_start, short_name.size(), short_name) == 0) {
        const size_t name_end = name_start + short_name.size();
        const bool end_ok =
            name_end == line.size() || !isIdentChar(line[name_end]);
        if (end_ok) {
          return true;
        }
      }
    }
    pos += 5;
  }
  return false;
}

bool extractNamespace(const std::string& line, std::string& out_ns) {
  const std::string trimmed = trimAscii(line);
  if (trimmed.compare(0, 9, "namespace") != 0 || trimmed.size() <= 9 ||
      !std::isspace(static_cast<unsigned char>(trimmed[9]))) {
    return false;
  }
  size_t i = 9;
  while (i < trimmed.size() &&
         std::isspace(static_cast<unsigned char>(trimmed[i]))) {
    ++i;
  }
  size_t end = i;
  while (end < trimmed.size() &&
         (isIdentChar(trimmed[end]) || trimmed[end] == '.')) {
    ++end;
  }
  if (end <= i) {
    return false;
  }
  out_ns = trimmed.substr(i, end - i);
  return true;
}

struct FileScanMatch {
  bool exact_match{false};
  int line{1};
};

FileScanMatch scanCsFileForType(const fs::path& file_path,
                                const std::string& expected_ns,
                                const std::string& short_name) {
  FileScanMatch result{};
  std::ifstream in(file_path, std::ios::binary);
  if (!in) {
    return result;
  }

  std::string current_ns;
  std::string line;
  int line_no = 0;
  int fallback_line = 0;
  bool found_class = false;

  while (std::getline(in, line)) {
    ++line_no;
    std::string ns;
    if (extractNamespace(line, ns)) {
      current_ns = ns;
    }
    if (containsClassDeclaration(line, short_name)) {
      if (expected_ns.empty() || current_ns == expected_ns) {
        result.exact_match = true;
        result.line = line_no;
        return result;
      }
      if (!found_class) {
        found_class = true;
        fallback_line = line_no;
      }
    }
  }

  if (found_class) {
    result.line = fallback_line;
  }
  return result;
}

void collectCsFiles(const fs::path& root, std::vector<fs::path>& out) {
  std::error_code ec;
  if (!fs::is_directory(root, ec)) {
    return;
  }
  fs::recursive_directory_iterator it(
      root, fs::directory_options::skip_permission_denied, ec);
  const fs::recursive_directory_iterator end;
  for (; !ec && it != end; it.increment(ec)) {
    const fs::path p = it->path();
    if (it->is_directory(ec)) {
      if (isSkippedBuildDirName(p.filename().string())) {
        it.disable_recursion_pending();
      }
      continue;
    }
    if (it->is_regular_file(ec) &&
        toLowerAscii(p.extension().string()) == ".cs") {
      out.push_back(p);
    }
  }
}

#if defined(_WIN32)
std::wstring utf8ToWide(const std::string& utf8) {
  if (utf8.empty()) {
    return {};
  }
  const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(),
                                         static_cast<int>(utf8.size()), nullptr,
                                         0);
  if (needed <= 0) {
    return {};
  }
  std::wstring wide(static_cast<size_t>(needed), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()),
                      wide.data(), needed);
  return wide;
}

std::string wideToUtf8(const std::wstring& wide) {
  if (wide.empty()) {
    return {};
  }
  const int needed =
      WideCharToMultiByte(CP_UTF8, 0, wide.c_str(),
                          static_cast<int>(wide.size()), nullptr, 0, nullptr,
                          nullptr);
  if (needed <= 0) {
    return {};
  }
  std::string utf8(static_cast<size_t>(needed), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
                      utf8.data(), needed, nullptr, nullptr);
  return utf8;
}

/// Windows CommandLineToArgvW-compatible argument quoting.
std::wstring quoteWindowsArg(const std::wstring& arg) {
  if (!arg.empty() &&
      arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
    return arg;
  }
  std::wstring out;
  out.push_back(L'"');
  for (size_t i = 0; i < arg.size(); ++i) {
    size_t backslashes = 0;
    while (i < arg.size() && arg[i] == L'\\') {
      ++backslashes;
      ++i;
    }
    if (i == arg.size()) {
      out.append(backslashes * 2, L'\\');
      break;
    }
    if (arg[i] == L'"') {
      out.append(backslashes * 2 + 1, L'\\');
      out.push_back(L'"');
    } else {
      out.append(backslashes, L'\\');
      out.push_back(arg[i]);
    }
  }
  out.push_back(L'"');
  return out;
}

fs::path resolveWindowsExecutable(const std::string& exe_utf8) {
  const std::wstring exe_w = utf8ToWide(exe_utf8);
  std::error_code ec;
  fs::path direct(exe_w);
  if (direct.has_parent_path() && fs::exists(direct, ec)) {
    return direct;
  }

  auto trySearch = [](const std::wstring& name,
                      const wchar_t* ext) -> fs::path {
    wchar_t buf[MAX_PATH * 4]{};
    const DWORD len = SearchPathW(nullptr, name.c_str(), ext,
                                  static_cast<DWORD>(std::size(buf)), buf,
                                  nullptr);
    if (len > 0 && len < std::size(buf)) {
      return fs::path(buf);
    }
    return {};
  };

  fs::path resolved = trySearch(exe_w, L".exe");
  if (resolved.empty()) {
    resolved = trySearch(exe_w, nullptr);
  }
  if (resolved.empty()) {
    resolved = trySearch(exe_w, L".cmd");
  }
  if (resolved.empty()) {
    resolved = trySearch(exe_w, L".bat");
  }
  if (resolved.empty()) {
    return {};
  }

  // Prefer VS Code's sibling Code.exe when `code.cmd` is found on PATH so we
  // invoke CreateProcessW directly without cmd.exe metacharacter parsing.
  const std::string lower_name = toLowerAscii(resolved.filename().string());
  if (lower_name == "code.cmd" || lower_name == "code-insiders.cmd") {
    const wchar_t* exe_sibling_name =
        lower_name == "code-insiders.cmd" ? L"Code - Insiders.exe" : L"Code.exe";
    const fs::path sibling_exe =
        resolved.parent_path().parent_path() / exe_sibling_name;
    if (fs::exists(sibling_exe, ec)) {
      return sibling_exe;
    }
  }

  return resolved;
}

bool spawnProcessNative(const eastl::string& executable,
                        const eastl::vector<eastl::string>& args,
                        eastl::string& out_error) {
  const fs::path resolved = resolveWindowsExecutable(executable.c_str());
  if (resolved.empty()) {
    out_error = eastl::string("External editor executable not found: ");
    out_error.append(executable);
    return false;
  }

  std::wstring cmdline = quoteWindowsArg(resolved.wstring());
  for (const eastl::string& arg : args) {
    cmdline.push_back(L' ');
    cmdline.append(quoteWindowsArg(utf8ToWide(arg.c_str())));
  }

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> mutable_cmd(cmdline.begin(), cmdline.end());
  mutable_cmd.push_back(L'\0');

  const BOOL ok = CreateProcessW(resolved.c_str(), mutable_cmd.data(), nullptr,
                                 nullptr, FALSE, DETACHED_PROCESS, nullptr,
                                 nullptr, &si, &pi);
  if (!ok) {
    const DWORD err = GetLastError();
    char buf[128]{};
    std::snprintf(buf, sizeof(buf),
                  "CreateProcessW failed (error %lu) for %s",
                  static_cast<unsigned long>(err),
                  wideToUtf8(resolved.wstring()).c_str());
    out_error = buf;
    return false;
  }

  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}
#else
bool spawnProcessNative(const eastl::string& executable,
                        const eastl::vector<eastl::string>& args,
                        eastl::string& out_error) {
  std::vector<std::string> storage;
  storage.reserve(args.size() + 1);
  storage.emplace_back(executable.c_str());
  for (const eastl::string& arg : args) {
    storage.emplace_back(arg.c_str());
  }

  std::vector<char*> argv;
  argv.reserve(storage.size() + 1);
  for (std::string& s : storage) {
    argv.push_back(s.data());
  }
  argv.push_back(nullptr);

  pid_t pid = 0;
  const int rc =
      posix_spawnp(&pid, storage[0].c_str(), nullptr, nullptr, argv.data(),
                   environ);
  if (rc != 0) {
    char buf[256]{};
    std::snprintf(buf, sizeof(buf), "posix_spawnp failed (%d: %s) for %s", rc,
                  std::strerror(rc), executable.c_str());
    out_error = buf;
    return false;
  }
  return true;
}
#endif

}  // namespace

void ExternalEditorSettingsStore::setStorePathForTest(
    const eastl::string& absolute_path) {
  g_external_editor_store_override = absolute_path;
}

ExternalEditorSettings ExternalEditorSettingsStore::load() {
  ExternalEditorSettings result = defaults();
  const fs::path path = storePath();
  std::error_code ec;
  if (!fs::exists(path, ec)) {
    return result;
  }
  try {
    const YAML::Node root = YAML::LoadFile(path.string());
    if (!root || !root.IsMap()) {
      return result;
    }
    if (const YAML::Node exe = root["executable"]; exe && exe.IsScalar()) {
      const std::string val = exe.as<std::string>();
      if (!val.empty()) {
        result.executable = val.c_str();
      }
    }
    if (const YAML::Node args = root["args_template"]; args && args.IsScalar()) {
      result.args_template = args.as<std::string>().c_str();
    }
  } catch (...) {
    return defaults();
  }
  return result;
}

void ExternalEditorSettingsStore::save(const ExternalEditorSettings& settings) {
  const fs::path path = storePath();
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  YAML::Emitter emitter;
  emitter << YAML::BeginMap;
  emitter << YAML::Key << "version" << YAML::Value << 1;
  emitter << YAML::Key << "executable" << YAML::Value
          << settings.executable.c_str();
  emitter << YAML::Key << "args_template" << YAML::Value
          << settings.args_template.c_str();
  emitter << YAML::EndMap;
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    return;
  }
  out << emitter.c_str();
}

eastl::vector<eastl::string> buildExternalEditorArgv(
    const ExternalEditorSettings& settings, const fs::path& file, int line,
    const fs::path& project_root) {
  const int safe_line = std::max(1, line);
  const std::string file_str = file.generic_string();
  const std::string line_str = std::to_string(safe_line);
  const std::string project_str = project_root.generic_string();

  eastl::vector<eastl::string> args = splitArgTemplate(settings.args_template);
  for (eastl::string& token : args) {
    std::string expanded(token.c_str());
    expanded = replaceAll(expanded, "{file}", file_str);
    expanded = replaceAll(expanded, "{line}", line_str);
    expanded = replaceAll(expanded, "{project}", project_str);
    token = expanded.c_str();
  }
  return args;
}

BehaviourScriptLocation resolveBehaviourScriptLocation(
    const fs::path& project_root, const eastl::string& clr_type_name) {
  BehaviourScriptLocation out{};
  if (project_root.empty() || clr_type_name.empty()) {
    return out;
  }

  std::string full_type(clr_type_name.c_str());
  std::string expected_ns;
  std::string short_name = full_type;
  const size_t dot = full_type.find_last_of('.');
  if (dot != std::string::npos) {
    expected_ns = full_type.substr(0, dot);
    short_name = full_type.substr(dot + 1);
  }
  if (short_name.empty()) {
    return out;
  }

  std::vector<fs::path> cs_files;
  collectCsFiles(project_root / "Scripts", cs_files);
  collectCsFiles(project_root / "Assets", cs_files);
  std::sort(cs_files.begin(), cs_files.end());

  fs::path filename_fallback;
  fs::path class_fallback;
  int class_fallback_line = 1;

  for (const fs::path& file_path : cs_files) {
    const FileScanMatch match =
        scanCsFileForType(file_path, expected_ns, short_name);
    if (match.exact_match) {
      out.file = file_path;
      out.line = match.line;
      out.found = true;
      return out;
    }
    if (class_fallback.empty() && match.line > 1) {
      class_fallback = file_path;
      class_fallback_line = match.line;
    }
    if (filename_fallback.empty() &&
        toLowerAscii(file_path.stem().string()) == toLowerAscii(short_name)) {
      filename_fallback = file_path;
    }
  }

  if (!class_fallback.empty()) {
    out.file = class_fallback;
    out.line = class_fallback_line;
    out.found = true;
    return out;
  }
  if (!filename_fallback.empty()) {
    out.file = filename_fallback;
    out.line = 1;
    out.found = true;
    return out;
  }

  return out;
}

bool launchExternalEditor(const ExternalEditorSettings& settings,
                          const fs::path& file, int line,
                          const fs::path& project_root,
                          eastl::string* out_error,
                          ExternalEditorSpawnFn spawn_override) {
  eastl::string error;
  if (settings.executable.empty()) {
    error = "External editor executable is empty.";
    if (out_error != nullptr) {
      *out_error = error;
    }
    return false;
  }
  if (file.empty()) {
    error = "Target script file path is empty.";
    if (out_error != nullptr) {
      *out_error = error;
    }
    return false;
  }

  const eastl::vector<eastl::string> args =
      buildExternalEditorArgv(settings, file, line, project_root);

  const bool ok = spawn_override
                      ? spawn_override(settings.executable, args, error)
                      : spawnProcessNative(settings.executable, args, error);
  if (!ok && out_error != nullptr) {
    *out_error = error;
  }
  return ok;
}

}  // namespace Blunder
