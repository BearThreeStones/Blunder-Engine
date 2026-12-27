#include "runtime/core/log/log_system.h"

#include <spdlog/async.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <vector>

#ifdef _WIN32
#include <cstdio>
#include <cwchar>
#include <windows.h>
#endif

namespace Blunder {
namespace {

#ifdef _WIN32
bool isCommandLineArgBoundary(wchar_t c) {
  return c == L'\0' || c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' ||
         c == L'"';
}

// WIN32_EXECUTABLE editor has no console. Allocate one so stdout_color_sink_mt
// / cerr still show (do not AttachConsole: VS F5 parent has no visible window).
// Skip when `--mcp` (or inherited stdio pipes): AllocConsole + freopen steals
// MCP pipes, initialize writes fail with EINVAL, and PeekNamedPipe on CONIN$
// never sees JSON-RPC.
bool commandLineHasMcpFlag() {
  const wchar_t* cmd = GetCommandLineW();
  if (cmd == nullptr || cmd[0] == L'\0') {
    return false;
  }
  const wchar_t* found = cmd;
  while ((found = wcsstr(found, L"--mcp")) != nullptr) {
    const bool start_ok = found == cmd || isCommandLineArgBoundary(found[-1]);
    if (start_ok && wcsncmp(found, L"--mcp-attach", 12) == 0 &&
        isCommandLineArgBoundary(found[12])) {
      return true;
    }
    const bool end_ok = isCommandLineArgBoundary(found[5]);
    if (start_ok && end_ok) {
      return true;
    }
    found += 5;
  }
  return false;
}

bool stdHandleIsPipe(DWORD std_handle) {
  HANDLE handle = GetStdHandle(std_handle);
  if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
    return false;
  }
  return GetFileType(handle) == FILE_TYPE_PIPE;
}

void ensureWin32StdioConsole() {
  if (commandLineHasMcpFlag() || stdHandleIsPipe(STD_INPUT_HANDLE) ||
      stdHandleIsPipe(STD_OUTPUT_HANDLE)) {
    return;
  }

  if (GetConsoleWindow() != nullptr) {
    return;
  }

  HANDLE std_out = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD mode = 0;
  if (std_out != nullptr && std_out != INVALID_HANDLE_VALUE &&
      GetConsoleMode(std_out, &mode)) {
    return;
  }

  if (!AllocConsole()) {
    return;
  }

  FILE* unused = nullptr;
  (void)freopen_s(&unused, "CONOUT$", "w", stdout);
  (void)freopen_s(&unused, "CONOUT$", "w", stderr);
  (void)freopen_s(&unused, "CONIN$", "r", stdin);
  SetConsoleOutputCP(CP_UTF8);
  SetConsoleCP(CP_UTF8);

  HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD out_mode = 0;
  if (out != nullptr && out != INVALID_HANDLE_VALUE &&
      GetConsoleMode(out, &out_mode)) {
    out_mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    (void)SetConsoleMode(out, out_mode);
  }
}
#endif

}  // namespace

bool LogSystem::hasAttachedTerminal() {
#ifdef _WIN32
  if (GetConsoleWindow() != nullptr) {
    return true;
  }
  HANDLE std_out = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD mode = 0;
  if (std_out != nullptr && std_out != INVALID_HANDLE_VALUE &&
      GetConsoleMode(std_out, &mode)) {
    return true;
  }
  return false;
#else
  return true;
#endif
}

LogSystem::LogSystem() {
#ifdef _WIN32
  ensureWin32StdioConsole();
#endif
  std::vector<spdlog::sink_ptr> sinks;
  if (hasAttachedTerminal()) {
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console_sink->set_level(spdlog::level::trace);
    console_sink->set_pattern("[%^%l%$] %v");
    sinks.push_back(console_sink);
  }

  const char* log_file = std::getenv("BLUNDER_LOG_FILE");
  const bool use_file_log = log_file != nullptr && log_file[0] != '\0';
  if (use_file_log) {
    try {
      auto file_sink =
          std::make_shared<spdlog::sinks::basic_file_sink_mt>(log_file, true);
      file_sink->set_level(spdlog::level::trace);
      file_sink->set_pattern("[%l] %v");
      sinks.push_back(file_sink);
    } catch (...) {
    }
  }

  spdlog::init_thread_pool(8192, 1);

  if (sinks.empty()) {
    sinks.push_back(std::make_shared<spdlog::sinks::null_sink_mt>());
  }
  // File sink is synchronous so the last line survives ACCESS_VIOLATION.
  if (use_file_log) {
    m_logger = std::make_shared<spdlog::logger>("muggle_logger", sinks.begin(),
                                               sinks.end());
    m_logger->flush_on(spdlog::level::trace);
  } else {
    m_logger = std::make_shared<spdlog::async_logger>(
        "muggle_logger", sinks.begin(), sinks.end(), spdlog::thread_pool(),
        spdlog::async_overflow_policy::block);
  }
  m_logger->set_level(spdlog::level::trace);

  spdlog::register_logger(m_logger);
}

LogSystem::~LogSystem() {
  m_logger->flush();
  spdlog::drop_all();
}

void LogSystem::logFormatted(LogLevel level, const std::string& text) {
  if (level == LogLevel::debug) {
    if (m_logger) {
      m_logger->debug("{}", text);
    }
    return;
  }

  std::optional<ConsoleSeverity> severity;
  switch (level) {
    case LogLevel::info:
      severity = ConsoleSeverity::Log;
      break;
    case LogLevel::warn:
      severity = ConsoleSeverity::Warning;
      break;
    case LogLevel::error:
    case LogLevel::fatal:
      severity = ConsoleSeverity::Error;
      break;
    case LogLevel::debug:
    default:
      break;
  }
  if (severity) {
    ConsoleRing::instance().append(*severity, consoleOriginForHost(), text);
  }

  if (!m_logger) {
    if (level == LogLevel::fatal) {
      throw std::runtime_error(text);
    }
    return;
  }

  switch (level) {
    case LogLevel::info:
      m_logger->info("{}", text);
      break;
    case LogLevel::warn:
      m_logger->warn("{}", text);
      break;
    case LogLevel::error:
      m_logger->error("{}", text);
      break;
    case LogLevel::fatal:
      m_logger->critical("{}", text);
      throw std::runtime_error(text);
    case LogLevel::debug:
    default:
      break;
  }
}

}  // namespace Blunder
