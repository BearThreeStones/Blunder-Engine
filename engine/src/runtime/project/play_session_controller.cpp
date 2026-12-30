#include "runtime/project/play_session_controller.h"

#include "runtime/core/log/console_ring.h"
#include "runtime/platform/window/window_raise.h"
#include "runtime/project/play_preflight.h"
#include "runtime/project/play_step.h"

#include "EASTL/algorithm.h"

#include <chrono>
#include <cstring>
#include <functional>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#elif defined(__APPLE__)
#include <errno.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#if defined(__linux__) || defined(__APPLE__)
#include <spawn.h>
#include <thread>
extern char** environ;
#endif

namespace Blunder {
namespace {

std::filesystem::path queryExecutablePath() {
#ifdef _WIN32
  wchar_t buffer[MAX_PATH];
  const DWORD len = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
  if (len == 0 || len >= MAX_PATH) {
    return {};
  }
  return std::filesystem::path(buffer);
#elif defined(__linux__)
  char buffer[PATH_MAX];
  const ssize_t len = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
  if (len <= 0) {
    return {};
  }
  buffer[len] = '\0';
  return std::filesystem::path(buffer);
#elif defined(__APPLE__)
  char buffer[PATH_MAX];
  uint32_t size = sizeof(buffer);
  if (_NSGetExecutablePath(buffer, &size) != 0) {
    return {};
  }
  return std::filesystem::path(buffer);
#else
  return {};
#endif
}

std::filesystem::path playerExecutableName() {
#ifdef _WIN32
  return "engine_player.exe";
#else
  return "engine_player";
#endif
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
#endif

struct NativePlayProcess {
#ifdef _WIN32
  HANDLE process{nullptr};

  ~NativePlayProcess() { close(); }

  void close() {
    if (process != nullptr) {
      CloseHandle(process);
      process = nullptr;
    }
  }

  bool running() {
    if (process == nullptr) {
      return false;
    }
    DWORD code = 0;
    if (!GetExitCodeProcess(process, &code)) {
      return false;
    }
    return code == STILL_ACTIVE;
  }

  /// After IPC stop: brief grace wait, then hard kill if needed, then reap.
  void terminate() {
    if (process == nullptr) {
      return;
    }
    constexpr DWORD kGraceMs = 500;
    constexpr DWORD kKillWaitMs = 2000;
    DWORD wait = WaitForSingleObject(process, kGraceMs);
    if (wait == WAIT_TIMEOUT) {
      TerminateProcess(process, 1);
      WaitForSingleObject(process, kKillWaitMs);
    }
    CloseHandle(process);
    process = nullptr;
  }
#else
  pid_t pid{0};

  bool running() {
    if (pid <= 0) {
      return false;
    }
    int status = 0;
    const pid_t rc = waitpid(pid, &status, WNOHANG);
    if (rc == 0) {
      return true;
    }
    // Reaped or gone - clear so we do not leave a zombie handle.
    pid = 0;
    return false;
  }

  void terminate() {
    if (pid <= 0) {
      return;
    }
    // Soft stop already requested via IPC; give the child a brief chance.
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    while (std::chrono::steady_clock::now() < deadline) {
      int status = 0;
      const pid_t rc = waitpid(pid, &status, WNOHANG);
      if (rc == pid || (rc < 0 && errno == ECHILD)) {
        pid = 0;
        return;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    kill(pid, SIGKILL);
    int status = 0;
    (void)waitpid(pid, &status, 0);
    pid = 0;
  }

  void close() { pid = 0; }
#endif
};

struct DefaultPlayRuntime {
  std::shared_ptr<NativePlayProcess> process =
      std::make_shared<NativePlayProcess>();
  /// Editor holds the listen socket for the whole Starting/Playing session.
  std::shared_ptr<PlayIpcServer> host = std::make_shared<PlayIpcServer>();
};

bool spawnPlayerProcess(const PlaySpawnArgs& args,
                        NativePlayProcess& out_process) {
  if (args.exe.empty()) {
    return false;
  }

  PlaySpawnArgs spawn_args = args;
  const auto argv_storage = buildPlayerSpawnArgv(spawn_args);
  if (argv_storage.size() < 7) {
    return false;
  }

#ifdef _WIN32
  std::wstring command_line;
  for (size_t i = 0; i < argv_storage.size(); ++i) {
    if (i > 0) {
      command_line.push_back(L' ');
    }
    command_line +=
        quoteWindowsArg(std::filesystem::path(argv_storage[i]).wstring());
  }

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::wstring mutable_cmd = command_line;
  const BOOL ok =
      CreateProcessW(args.exe.c_str(), mutable_cmd.data(), nullptr, nullptr,
                     FALSE, 0, nullptr, nullptr, &si, &pi);
  if (!ok) {
    return false;
  }
  // Parent must allow the child to steal foreground so Player gets
  // SDL_WINDOW_INPUT_FOCUS; otherwise Gameplay Input stays idle (Move=0).
  AllowSetForegroundWindow(pi.dwProcessId);
  CloseHandle(pi.hThread);
  out_process.close();
  out_process.process = pi.hProcess;
  return true;
#elif defined(__linux__) || defined(__APPLE__)
  std::vector<std::string> storage = argv_storage;
  storage[0] = args.exe.string();
  std::vector<char*> argv;
  argv.reserve(storage.size() + 1);
  for (std::string& arg : storage) {
    argv.push_back(arg.data());
  }
  argv.push_back(nullptr);

  pid_t pid = 0;
  const int rc = posix_spawn(&pid, args.exe.string().c_str(), nullptr, nullptr,
                             argv.data(), environ);
  if (rc != 0) {
    return false;
  }
  out_process.pid = pid;
  return true;
#else
  (void)out_process;
  return false;
#endif
}

#ifdef _WIN32
BOOL CALLBACK dropTopmostForPidProc(HWND hwnd, LPARAM lparam) {
  DWORD wnd_pid = 0;
  GetWindowThreadProcessId(hwnd, &wnd_pid);
  if (wnd_pid != static_cast<DWORD>(lparam)) {
    return TRUE;
  }
  SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  return TRUE;
}

struct RaiseWindowSearch {
  DWORD pid{0};
  NativeWindowCandidate found[16]{};
  uint32_t count{0};
};

BOOL CALLBACK collectPlayWindowProc(HWND hwnd, LPARAM lparam) {
  auto* search = reinterpret_cast<RaiseWindowSearch*>(lparam);
  DWORD wnd_pid = 0;
  GetWindowThreadProcessId(hwnd, &wnd_pid);
  if (wnd_pid != search->pid || search->count >= 16) {
    return TRUE;
  }
  RECT rc{};
  GetWindowRect(hwnd, &rc);
  NativeWindowCandidate c{};
  c.hwnd = reinterpret_cast<std::uintptr_t>(hwnd);
  c.width = rc.right - rc.left;
  c.height = rc.bottom - rc.top;
  c.visible = IsWindowVisible(hwnd) != 0;
  c.owned = GetWindow(hwnd, GW_OWNER) != nullptr;
  search->found[search->count++] = c;
  return TRUE;
}
#endif

void raiseNativePlayWindow(NativePlayProcess& process) {
#ifdef _WIN32
  if (process.process == nullptr) {
    return;
  }
  const DWORD pid = GetProcessId(process.process);
  if (pid == 0) {
    return;
  }
  // Editor startup can leave WS_EX_TOPMOST set when the first FG steal fails.
  // Drop it here so engine_player can actually appear in front of the editor.
  EnumWindows(dropTopmostForPidProc,
              static_cast<LPARAM>(GetCurrentProcessId()));
  // Handshake is later than spawn; re-allow so the child can steal FG after
  // scene load, and raise from the editor (still the foreground process).
  AllowSetForegroundWindow(pid);
  RaiseWindowSearch search;
  search.pid = pid;
  EnumWindows(collectPlayWindowProc, reinterpret_cast<LPARAM>(&search));
  const NativeWindowCandidate best =
      pickRaiseWindow(search.found, search.count);
  HWND hwnd = reinterpret_cast<HWND>(best.hwnd);
  if (hwnd == nullptr) {
    return;
  }
  WINDOWPLACEMENT placement{};
  placement.length = sizeof(placement);
  if (GetWindowPlacement(hwnd, &placement) &&
      (placement.showCmd == SW_SHOWMINIMIZED ||
       placement.showCmd == SW_MINIMIZE)) {
    ShowWindow(hwnd, SW_RESTORE);
  } else {
    ShowWindow(hwnd, SW_SHOWNORMAL);
  }
  HWND foreground = GetForegroundWindow();
  DWORD fg_thread = 0;
  GetWindowThreadProcessId(foreground, &fg_thread);
  const DWORD this_thread = GetCurrentThreadId();
  const bool attached = fg_thread != 0 && fg_thread != this_thread &&
                        AttachThreadInput(this_thread, fg_thread, TRUE);
  AllowSetForegroundWindow(ASFW_ANY);
  SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
  BringWindowToTop(hwnd);
  (void)SetForegroundWindow(hwnd);
  (void)SetFocus(hwnd);
  if (attached) {
    AttachThreadInput(this_thread, fg_thread, FALSE);
  }
  SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
#else
  (void)process;
#endif
}

}  // namespace

std::vector<std::string> buildPlayerSpawnArgv(const PlaySpawnArgs& args) {
  std::vector<std::string> argv;
  argv.reserve(args.headless ? 8 : 7);
  argv.push_back(args.exe.empty() ? std::string("engine_player")
                                  : args.exe.generic_string());
  argv.push_back("--project-root");
  argv.push_back(args.project_root.generic_string());
  argv.push_back("--scene");
  argv.push_back(args.scene);
  argv.push_back("--play-ipc");
  argv.push_back(args.play_ipc);
  if (args.headless) {
    argv.push_back("--headless");
  }
  return argv;
}

std::filesystem::path resolvePlayerExecutablePath() {
  const std::filesystem::path self = queryExecutablePath();
  if (self.empty()) {
    return {};
  }
  const std::filesystem::path sibling =
      self.parent_path() / playerExecutableName();
  std::error_code ec;
  if (std::filesystem::exists(sibling, ec)) {
    return sibling;
  }

  // CMake VS multi-config layout stages editor/player in sibling folders:
  //   .../editor/Debug/engine_editor.exe
  //   .../player/Debug/engine_player.exe
  const std::filesystem::path config_dir = self.parent_path();
  const std::filesystem::path target_dir = config_dir.parent_path();
  if (target_dir.filename() == "editor") {
    const std::filesystem::path staged =
        target_dir.parent_path() / "player" / config_dir.filename() /
        playerExecutableName();
    if (std::filesystem::exists(staged, ec)) {
      return staged;
    }
  }
  return {};
}

PlaySessionHooks PlaySessionController::makeDefaultHooks() {
  auto runtime = std::make_shared<DefaultPlayRuntime>();

  PlaySessionHooks hooks;
  hooks.resolve_player = []() { return resolvePlayerExecutablePath(); };
  hooks.allocate_endpoint = [runtime]() {
    // Bind and **hold** the listen socket so the port cannot be stolen before
    // the Player connects (editor is the TCP host).
    runtime->host->close();
    PlayIpcEndpoint ep;
    ep.host = "127.0.0.1";
    ep.port = 0;
    ep.ok = true;
    if (!runtime->host->listen(ep)) {
      ep.ok = false;
      ep.error = "failed to allocate ephemeral play-ipc port";
      return ep;
    }
    ep.port = runtime->host->boundPort();
    return ep;
  };
  hooks.spawn = [runtime](const PlaySpawnArgs& args) {
    return spawnPlayerProcess(args, *runtime->process);
  };
  hooks.is_process_running = [runtime]() {
    return runtime->process->running();
  };
  hooks.terminate_process = [runtime]() { runtime->process->terminate(); };
  hooks.ipc_connect = [runtime](const PlayIpcEndpoint&) {
    return runtime->host->isListening();
  };
  hooks.ipc_wait_ready = [runtime](int timeout_ms) {
    return runtime->host->waitPeerReady(timeout_ms);
  };
  hooks.ipc_send = [runtime](PlayIpcCommand command) {
    return runtime->host->sendCommand(command);
  };
  hooks.ipc_poll_logs = [runtime]() { return runtime->host->pollLogs(); };
  hooks.ipc_send_step = [runtime](uint32_t ticks) {
    return runtime->host->sendStep(ticks);
  };
  hooks.ipc_send_frame = [runtime]() { return runtime->host->sendFrameRequest(); };
  hooks.ipc_poll_frames = [runtime]() { return runtime->host->pollFrames(); };
  hooks.ipc_poll_errors = [runtime]() { return runtime->host->pollErrors(); };
  hooks.ipc_poll_issues = [runtime]() { return runtime->host->pollIssues(); };
  hooks.ipc_poll_reloads = [runtime]() { return runtime->host->pollReloads(); };
  hooks.ipc_send_reload_scripts = [runtime](const std::string& dll_path) {
    return runtime->host->sendReloadScripts(dll_path);
  };
  hooks.ipc_poll_scripts_reloads = [runtime]() {
    return runtime->host->pollScriptsReloads();
  };
  hooks.ipc_poll_poses = [runtime]() { return runtime->host->pollPoses(); };
  hooks.ipc_send_patch = [runtime](const std::string& json) {
    return runtime->host->sendPatch(json);
  };
  hooks.ipc_close = [runtime]() { runtime->host->close(); };
  hooks.raise_player_window = [runtime]() {
    raiseNativePlayWindow(*runtime->process);
  };
  // Project-aware Scripts dirty/build hooks are installed by UiHost before Play.
  return hooks;
}

PlaySessionController::PlaySessionController()
    : PlaySessionController(makeDefaultHooks()) {}

PlaySessionController::PlaySessionController(PlaySessionHooks hooks)
    : m_hooks(std::move(hooks)) {}

PlaySessionController::~PlaySessionController() {
  if (m_state != PlaySessionState::Stopped) {
    stop();
  }
}

bool PlaySessionController::pauseEnabled() const {
  return m_ready && (m_state == PlaySessionState::Playing ||
                     m_state == PlaySessionState::Paused);
}

void PlaySessionController::setLastError(std::string error) {
  m_last_error = std::move(error);
  m_last_issues.clear();
}

void PlaySessionController::setLastIssues(eastl::vector<Issue> issues) {
  m_last_issues = eastl::move(issues);
  m_last_error.clear();
  if (const Issue* error = firstErrorIssue(m_last_issues)) {
    m_last_error = error->explanation.c_str();
  } else if (!m_last_issues.empty()) {
    m_last_error = m_last_issues.front().explanation.c_str();
  }
}

bool PlaySessionController::clearOnPlay() const {
  return consoleViewSettings().clear_on_play;
}

void PlaySessionController::setClearOnPlay(bool value) {
  consoleViewSettings().clear_on_play = value;
}

bool PlaySessionController::errorPause() const {
  return consoleViewSettings().error_pause;
}

void PlaySessionController::setErrorPause(bool value) {
  consoleViewSettings().error_pause = value;
}

void PlaySessionController::setScriptsPreflight(
    std::function<bool()> is_dirty,
    std::function<bool(std::string& error)> build) {
  m_hooks.is_scripts_dirty = std::move(is_dirty);
  m_hooks.build_scripts = std::move(build);
}

std::chrono::steady_clock::time_point PlaySessionController::now() const {
  if (m_hooks.now) {
    return m_hooks.now();
  }
  return std::chrono::steady_clock::now();
}

void PlaySessionController::resetToStopped() {
  if (m_hooks.ipc_close) {
    m_hooks.ipc_close();
  }
  m_state = PlaySessionState::Stopped;
  m_ready = false;
  m_ipc_connected = false;
  m_endpoint = {};
  m_has_starting_deadline = false;
  m_last_play_frame = {};
  m_play_entry_scene.clear();
  m_play_entry_guid.clear();
  clearPoseOverlay();
  m_headless_play = false;
}

void PlaySessionController::onProcessGone() {
  resetToStopped();
  m_last_error.clear();
  m_last_issues.clear();
}

void PlaySessionController::failStarting(std::string error) {
  if (m_hooks.terminate_process) {
    m_hooks.terminate_process();
  }
  resetToStopped();
  setLastError(std::move(error));
}

bool PlaySessionController::play(const PlaySessionRequest& request) {
  m_last_error.clear();
  m_last_issues.clear();
  if (request.project_root.empty() || request.scene.empty()) {
    m_last_error = "project root and scene are required";
    return false;
  }

  if (m_state != PlaySessionState::Stopped) {
    stop();
  }

  if (!m_hooks.resolve_player || !m_hooks.allocate_endpoint || !m_hooks.spawn) {
    m_last_error = "play session hooks incomplete";
    return false;
  }

  if (m_hooks.is_scripts_dirty) {
    PlayScriptsGateHooks gate;
    gate.is_dirty = m_hooks.is_scripts_dirty;
    gate.build = m_hooks.build_scripts;
    const PlayScriptsGateResult scripts = runPlayScriptsGate(gate);
    if (!scripts.ok) {
      eastl::vector<Issue> issues;
      Issue issue;
      issue.code = k_issue_scripts_build_failed;
      issue.severity = IssueSeverity::error;
      issue.explanation = scripts.error.empty() ? "scripts build failed"
                                                : scripts.error.c_str();
      issues.push_back(eastl::move(issue));
      setLastIssues(eastl::move(issues));
      m_state = PlaySessionState::Stopped;
      return false;
    }
  }

  if (consoleViewSettings().clear_on_play) {
    ConsoleRing::instance().clear();
  }

  const std::filesystem::path exe = m_hooks.resolve_player();
  if (exe.empty()) {
    m_last_error = "could not resolve engine_player executable";
    return false;
  }

  PlayIpcEndpoint endpoint = m_hooks.allocate_endpoint();
  if (!endpoint.ok || endpoint.port == 0) {
    m_last_error = endpoint.error.empty() ? "failed to allocate play-ipc endpoint"
                                          : endpoint.error;
    return false;
  }

  PlaySpawnArgs spawn_args;
  spawn_args.exe = exe;
  spawn_args.project_root = request.project_root;
  spawn_args.scene = request.scene;
  spawn_args.play_ipc = formatPlayIpcEndpoint(endpoint);
  spawn_args.headless = request.headless;

  if (!m_hooks.spawn(spawn_args)) {
    if (m_hooks.ipc_close) {
      m_hooks.ipc_close();
    }
    m_last_error = "failed to spawn engine_player";
    return false;
  }

  m_endpoint = endpoint;
  m_ready = false;
  m_ipc_connected = false;
  m_state = PlaySessionState::Starting;
  m_has_starting_deadline = true;
  m_starting_deadline = now() + m_hooks.starting_timeout;
  m_play_entry_scene = request.scene;
  m_play_entry_guid = request.scene_guid;
  clearPoseOverlay();
  m_headless_play = request.headless;
  return true;
}

bool PlaySessionController::pause() {
  if (!pauseEnabled() || m_state != PlaySessionState::Playing) {
    return false;
  }
  if (!m_hooks.ipc_send || !m_hooks.ipc_send(PlayIpcCommand::Pause)) {
    m_last_error = "failed to send pause";
    return false;
  }
  m_state = PlaySessionState::Paused;
  return true;
}

bool PlaySessionController::resume() {
  if (!pauseEnabled() || m_state != PlaySessionState::Paused) {
    return false;
  }
  if (!m_hooks.ipc_send || !m_hooks.ipc_send(PlayIpcCommand::Resume)) {
    m_last_error = "failed to send resume";
    return false;
  }
  m_state = PlaySessionState::Playing;
  return true;
}

bool PlaySessionController::stop() {
  if (m_state == PlaySessionState::Stopped) {
    return true;
  }

  if (m_ready && m_hooks.ipc_send) {
    m_hooks.ipc_send(PlayIpcCommand::Stop);
  }
  if (m_hooks.terminate_process) {
    m_hooks.terminate_process();
  }
  resetToStopped();
  m_last_error.clear();
  return true;
}

bool PlaySessionController::reload() {
  if (!reloadEnabled()) {
    return false;
  }
  if (m_hooks.is_scripts_dirty && m_hooks.is_scripts_dirty()) {
    Issue issue;
    issue.code = k_issue_scripts_dirty;
    issue.severity = IssueSeverity::warning;
    issue.explanation = "scripts are dirty; Reload does not rebuild";
    m_last_issues.push_back(eastl::move(issue));
  }
  if (!m_hooks.ipc_send || !m_hooks.ipc_send(PlayIpcCommand::Reload)) {
    m_last_error = "failed to send reload";
    return false;
  }
  return true;
}

bool PlaySessionController::reloadScripts(const std::string& dll_path,
                                          int timeout_ms,
                                          PlayIpcScriptsReloadRecord& out,
                                          std::function<void()> pump) {
  out = {};
  if (!reloadEnabled()) {
    out.error = "play session not active";
    m_last_error = out.error;
    return false;
  }
  if (!m_hooks.ipc_send_reload_scripts ||
      !m_hooks.ipc_send_reload_scripts(dll_path)) {
    out.error = "failed to send reload-scripts";
    m_last_error = out.error;
    return false;
  }
  if (!m_hooks.ipc_poll_scripts_reloads) {
    out.error = "reload-scripts poll hook unavailable";
    m_last_error = out.error;
    return false;
  }

  const auto deadline =
      now() + std::chrono::milliseconds(timeout_ms < 0 ? 0 : timeout_ms);
  for (;;) {
    std::vector<PlayIpcScriptsReloadRecord> records =
        m_hooks.ipc_poll_scripts_reloads();
    if (!records.empty()) {
      out = std::move(records.back());
      if (!out.ok && !out.error.empty()) {
        m_last_error = out.error;
      }
      return out.ok;
    }
    if (now() >= deadline) {
      out.error = "reload-scripts timed out";
      m_last_error = out.error;
      return false;
    }
    if (pump) {
      pump();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

bool PlaySessionController::sendPatch(const std::string& json) {
  if (!reloadEnabled()) {
    return false;
  }
  if (!m_hooks.ipc_send_patch || !m_hooks.ipc_send_patch(json)) {
    m_last_error = "failed to send patch";
    return false;
  }
  return true;
}

bool PlaySessionController::step(uint32_t ticks) {
  m_last_request_failure.clear();
  if (m_state != PlaySessionState::Paused || !m_ready) {
    m_last_request_failure = k_request_play_step_requires_pause;
    return false;
  }
  if (!m_hooks.ipc_send_step || !m_hooks.ipc_send_step(ticks)) {
    m_last_error = "failed to send step";
    return false;
  }
  return true;
}

bool PlaySessionController::requestPlayFrame() {
  if (!m_ready || (m_state != PlaySessionState::Playing &&
                   m_state != PlaySessionState::Paused)) {
    return false;
  }
  if (!m_hooks.ipc_send_frame || !m_hooks.ipc_send_frame()) {
    m_last_error = "failed to send frame";
    return false;
  }
  ingestPlayFrames();
  return m_last_play_frame.width != 0 && m_last_play_frame.height != 0;
}

bool PlaySessionController::waitForPlayFrame(int timeout_ms,
                                             std::function<void()> pump) {
  m_last_request_failure.clear();
  m_last_play_frame = {};
  if (!m_ready || (m_state != PlaySessionState::Playing &&
                   m_state != PlaySessionState::Paused)) {
    return false;
  }
  if (!m_hooks.ipc_send_frame || !m_hooks.ipc_send_frame()) {
    m_last_error = "failed to send frame";
    return false;
  }
  const auto deadline =
      now() + std::chrono::milliseconds(timeout_ms < 0 ? 0 : timeout_ms);
  for (;;) {
    ingestPlayFrames();
    if (m_last_play_frame.width != 0 && m_last_play_frame.height != 0) {
      return true;
    }
    if (now() >= deadline) {
      break;
    }
    if (pump) {
      pump();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return false;
}

void PlaySessionController::ingestPlayLogs() {
  if (!m_ready || !m_hooks.ipc_poll_logs) {
    return;
  }
  std::vector<PlayIpcLogRecord> records = m_hooks.ipc_poll_logs();
  bool saw_play_error = false;
  for (PlayIpcLogRecord& record : records) {
    ConsoleSeverity severity = ConsoleSeverity::Log;
    if (record.sev == "warning") {
      severity = ConsoleSeverity::Warning;
    } else if (record.sev == "error") {
      severity = ConsoleSeverity::Error;
      saw_play_error = true;
    }
    ConsoleMessage message;
    message.severity = severity;
    message.origin = ConsoleOrigin::PlayProcess;
    message.text = std::move(record.text);
    message.stack = std::move(record.stack);
    message.unix_ms = record.ms;
    ConsoleRing::instance().append(std::move(message));
  }
  if (saw_play_error && consoleViewSettings().error_pause &&
      m_state == PlaySessionState::Playing) {
    (void)pause();
  }
}

void PlaySessionController::ingestPlayFrames() {
  if (!m_ready) {
    return;
  }
  if (m_hooks.ipc_poll_errors) {
    std::vector<PlayIpcErrorRecord> errors = m_hooks.ipc_poll_errors();
    for (PlayIpcErrorRecord& error : errors) {
      if (!error.code.empty()) {
        m_last_request_failure = error.code;
      }
    }
  }
  if (!m_hooks.ipc_poll_frames) {
    return;
  }
  std::vector<PlayIpcFrameRecord> frames = m_hooks.ipc_poll_frames();
  if (!frames.empty()) {
    m_last_play_frame = std::move(frames.back());
  }
}

void PlaySessionController::ingestPlayIssues() {
  if (!m_ready || !m_hooks.ipc_poll_issues) {
    return;
  }
  std::vector<PlayIpcIssueRecord> records = m_hooks.ipc_poll_issues();
  for (PlayIpcIssueRecord& record : records) {
    Issue issue;
    issue.code = record.code.c_str();
    issue.address = record.address.c_str();
    if (record.sev == "error") {
      issue.severity = IssueSeverity::error;
    } else if (record.sev == "warning") {
      issue.severity = IssueSeverity::warning;
    } else {
      issue.severity = IssueSeverity::log;
    }
    m_last_issues.push_back(eastl::move(issue));
  }
}

void PlaySessionController::clearPoseOverlay() {
  m_pose_overlay.clear();
  ++m_pose_overlay_generation;
  m_pose_overlay_change_log.clear();
  m_pose_overlay_change_log_floor = m_pose_overlay_generation;
}

void PlaySessionController::appendPoseOverlayChange(eastl::string name,
                                                    uint64_t generation) {
  if (m_pose_overlay_change_log.size() >= k_pose_overlay_change_log_cap) {
    const size_t drop = m_pose_overlay_change_log.size() / 2u;
    m_pose_overlay_change_log_floor =
        m_pose_overlay_change_log[drop - 1u].generation;
    m_pose_overlay_change_log.erase(
        m_pose_overlay_change_log.begin(),
        m_pose_overlay_change_log.begin() + static_cast<ptrdiff_t>(drop));
  }
  m_pose_overlay_change_log.push_back(
      PoseOverlayChange{eastl::move(name), generation});
}

bool PlaySessionController::collectPoseOverlayChangesSince(
    uint64_t since_generation, eastl::vector<eastl::string>& out_names) const {
  if (since_generation < m_pose_overlay_change_log_floor ||
      since_generation > m_pose_overlay_generation) {
    return false;
  }
  auto first = eastl::upper_bound(
      m_pose_overlay_change_log.begin(), m_pose_overlay_change_log.end(),
      since_generation,
      [](uint64_t generation, const PoseOverlayChange& change) {
        return generation < change.generation;
      });
  for (auto it = first; it != m_pose_overlay_change_log.end(); ++it) {
    out_names.push_back(it->name);
  }
  return true;
}

void PlaySessionController::ingestPlayReloads() {
  if (!m_ready || !m_hooks.ipc_poll_reloads) {
    return;
  }
  std::vector<PlayIpcReloadRecord> records = m_hooks.ipc_poll_reloads();
  for (const PlayIpcReloadRecord& record : records) {
    if (record.ok) {
      clearPoseOverlay();
    }
  }
}

void PlaySessionController::ingestPlayPoses() {
  if (!m_ready || !m_hooks.ipc_poll_poses) {
    return;
  }
  std::vector<PlayIpcPosesRecord> records = m_hooks.ipc_poll_poses();
  if (records.empty()) {
    return;
  }
  // Player sends TRS diffs after the first snapshot. Replace-all would drop
  // stopped movers back to the edit pose.
  const PlayIpcPosesRecord& latest = records.back();
  const uint64_t next_gen = m_pose_overlay_generation + 1u;
  bool any_applied = false;
  for (const PlayIpcPoseEntity& entity : latest.entities) {
    if (entity.name.empty()) {
      continue;
    }
    PlayPoseLocalTrs pose;
    pose.t[0] = entity.t[0];
    pose.t[1] = entity.t[1];
    pose.t[2] = entity.t[2];
    pose.r[0] = entity.r[0];
    pose.r[1] = entity.r[1];
    pose.r[2] = entity.r[2];
    pose.r[3] = entity.r[3];
    pose.s[0] = entity.s[0];
    pose.s[1] = entity.s[1];
    pose.s[2] = entity.s[2];
    eastl::string key(entity.name.c_str());
    const auto it = m_pose_overlay.find(key);
    if (it != m_pose_overlay.end() &&
        std::memcmp(&it->second, &pose, sizeof(PlayPoseLocalTrs)) == 0) {
      continue;
    }
    m_pose_overlay[key] = pose;
    appendPoseOverlayChange(eastl::move(key), next_gen);
    any_applied = true;
  }
  if (any_applied) {
    m_pose_overlay_generation = next_gen;
  }
}

void PlaySessionController::poll() {
  if (m_state == PlaySessionState::Stopped) {
    return;
  }

  if (m_hooks.is_process_running && !m_hooks.is_process_running()) {
    onProcessGone();
    return;
  }

  if (m_state == PlaySessionState::Playing ||
      m_state == PlaySessionState::Paused) {
    ingestPlayLogs();
    ingestPlayFrames();
    ingestPlayIssues();
    ingestPlayReloads();
    ingestPlayPoses();
    return;
  }

  if (m_state != PlaySessionState::Starting) {
    return;
  }

  if (m_has_starting_deadline && now() >= m_starting_deadline) {
    failStarting("player failed to become ready before timeout");
    return;
  }

  if (!m_ipc_connected) {
    if (!m_hooks.ipc_connect || !m_hooks.ipc_connect(m_endpoint)) {
      return;
    }
    m_ipc_connected = true;
  }

  if (!m_ready) {
    if (!m_hooks.ipc_wait_ready || !m_hooks.ipc_wait_ready(0)) {
      return;
    }
    m_ready = true;
    m_has_starting_deadline = false;
    m_state = PlaySessionState::Playing;
    // Play is engine_player. Do not lock the editor EditorCamera; fly stays.
    if (!m_headless_play) {
      if (m_hooks.raise_player_window) {
        m_hooks.raise_player_window();
      }
      if (m_hooks.ipc_send) {
        (void)m_hooks.ipc_send(PlayIpcCommand::Raise);
      }
    }
  }

  ingestPlayLogs();
  ingestPlayFrames();
  ingestPlayIssues();
  ingestPlayReloads();
  ingestPlayPoses();
}

}  // namespace Blunder
