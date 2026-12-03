#include "runtime/project/machine_mcp.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

#ifdef _WIN32
bool writeAll(HANDLE handle, const char* data, size_t n) {
  size_t off = 0;
  while (off < n) {
    DWORD written = 0;
    if (!WriteFile(handle, data + off, static_cast<DWORD>(n - off), &written,
                   nullptr) ||
        written == 0) {
      return false;
    }
    off += written;
  }
  return true;
}

bool readExact(HANDLE handle, void* buf, DWORD n) {
  auto* bytes = static_cast<char*>(buf);
  DWORD got_total = 0;
  while (got_total < n) {
    DWORD got = 0;
    if (!ReadFile(handle, bytes + got_total, n - got_total, &got, nullptr) ||
        got == 0) {
      return false;
    }
    got_total += got;
  }
  return true;
}

bool writeFramed(HANDLE handle, const std::string& json) {
  char header[64];
  const int header_n = std::snprintf(
      header, sizeof(header), "Content-Length: %zu\r\n\r\n", json.size());
  if (header_n <= 0) {
    return false;
  }
  return writeAll(handle, header, static_cast<size_t>(header_n)) &&
         writeAll(handle, json.data(), json.size());
}

bool waitAvail(HANDLE handle, DWORD timeout_ms) {
  const DWORD start = GetTickCount();
  while (true) {
    DWORD avail = 0;
    if (PeekNamedPipe(handle, nullptr, 0, nullptr, &avail, nullptr) &&
        avail > 0) {
      return true;
    }
    const DWORD err = GetLastError();
    if (err == ERROR_BROKEN_PIPE || err == ERROR_PIPE_NOT_CONNECTED) {
      return false;
    }
    if (GetTickCount() - start >= timeout_ms) {
      return false;
    }
    Sleep(10);
  }
}

bool readFramed(HANDLE handle, std::string& json) {
  json.clear();
  if (!waitAvail(handle, 3000)) {
    return false;
  }
  std::string line;
  char c = 0;
  DWORD got = 0;
  int content_length = -1;
  while (ReadFile(handle, &c, 1, &got, nullptr) && got == 1) {
    if (c == '\n') {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (line.empty()) {
        break;
      }
      const char* key = "Content-Length:";
      if (line.rfind(key, 0) == 0) {
        content_length = std::atoi(line.c_str() + std::strlen(key));
      }
      line.clear();
      continue;
    }
    line.push_back(c);
  }
  if (content_length < 0) {
    return false;
  }
  json.resize(static_cast<size_t>(content_length));
  return readExact(handle, json.data(), static_cast<DWORD>(content_length));
}

HANDLE connectRetry(const char* name) {
  for (int i = 0; i < 50; ++i) {
    if (!WaitNamedPipeA(name, 100)) {
      Sleep(20);
      continue;
    }
    HANDLE handle = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                OPEN_EXISTING, 0, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
      DWORD mode = PIPE_READMODE_BYTE;
      (void)SetNamedPipeHandleState(handle, &mode, nullptr, nullptr);
      return handle;
    }
    Sleep(20);
  }
  return INVALID_HANDLE_VALUE;
}
#else
bool writeAll(int fd, const char* data, size_t n) {
  size_t off = 0;
  while (off < n) {
    const ssize_t written = ::write(fd, data + off, n - off);
    if (written <= 0) {
      return false;
    }
    off += static_cast<size_t>(written);
  }
  return true;
}

bool readExact(int fd, void* buf, size_t n) {
  auto* bytes = static_cast<char*>(buf);
  size_t got_total = 0;
  while (got_total < n) {
    const ssize_t got = ::read(fd, bytes + got_total, n - got_total);
    if (got <= 0) {
      return false;
    }
    got_total += static_cast<size_t>(got);
  }
  return true;
}

bool writeFramed(int fd, const std::string& json) {
  char header[64];
  const int header_n = std::snprintf(
      header, sizeof(header), "Content-Length: %zu\r\n\r\n", json.size());
  if (header_n <= 0) {
    return false;
  }
  return writeAll(fd, header, static_cast<size_t>(header_n)) &&
         writeAll(fd, json.data(), json.size());
}

bool readFramed(int fd, std::string& json) {
  json.clear();
  std::string line;
  char c = 0;
  int content_length = -1;
  while (readExact(fd, &c, 1)) {
    if (c == '\n') {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (line.empty()) {
        break;
      }
      const char* key = "Content-Length:";
      if (line.rfind(key, 0) == 0) {
        content_length = std::atoi(line.c_str() + std::strlen(key));
      }
      line.clear();
      continue;
    }
    line.push_back(c);
  }
  if (content_length < 0) {
    return false;
  }
  json.resize(static_cast<size_t>(content_length));
  return readExact(fd, json.data(), json.size());
}

int connectRetry(const char* name) {
  for (int i = 0; i < 50; ++i) {
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
      return -1;
    }
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, name, sizeof(addr.sun_path) - 1);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
      return fd;
    }
    (void)::close(fd);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  return -1;
}
#endif

#ifdef _WIN32
void testStdioPrefersOsHandle() {
  HANDLE real_in_r = INVALID_HANDLE_VALUE;
  HANDLE real_in_w = INVALID_HANDLE_VALUE;
  HANDLE real_out_r = INVALID_HANDLE_VALUE;
  HANDLE real_out_w = INVALID_HANDLE_VALUE;
  HANDLE dummy_r = INVALID_HANDLE_VALUE;
  HANDLE dummy_w = INVALID_HANDLE_VALUE;
  expect_true("create real stdin pipe",
              CreatePipe(&real_in_r, &real_in_w, nullptr, 0) != 0);
  expect_true("create real stdout pipe",
              CreatePipe(&real_out_r, &real_out_w, nullptr, 0) != 0);
  expect_true("create dummy CRT stdin pipe",
              CreatePipe(&dummy_r, &dummy_w, nullptr, 0) != 0);

  const HANDLE old_in = GetStdHandle(STD_INPUT_HANDLE);
  const HANDLE old_out = GetStdHandle(STD_OUTPUT_HANDLE);
  const int old_fd0 = _dup(0);
  const int old_fd1 = _dup(1);
  expect_true("dup fd0", old_fd0 >= 0);
  expect_true("dup fd1", old_fd1 >= 0);

  const int dummy_fd =
      _open_osfhandle(reinterpret_cast<intptr_t>(dummy_r),
                      _O_RDONLY | _O_BINARY);
  dummy_r = INVALID_HANDLE_VALUE;
  expect_true("open dummy CRT stdin", dummy_fd >= 0);
  expect_true("point CRT stdin at dummy", _dup2(dummy_fd, 0) == 0);
  if (dummy_fd >= 0) {
    (void)_close(dummy_fd);
  }

  expect_true("set OS stdin", SetStdHandle(STD_INPUT_HANDLE, real_in_r) != 0);
  expect_true("set OS stdout", SetStdHandle(STD_OUTPUT_HANDLE, real_out_w) != 0);

  Blunder::mcpCaptureStdioHandles();
  Blunder::mcpDetachCrtStdio();

  const std::string init =
      "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{}}";
  expect_true("write initialize to OS stdin", writeFramed(real_in_w, init));

  std::string got;
  expect_true("read initialize from OS stdin not CRT dummy",
              Blunder::mcpReadMessage(got));
  expect_true("got initialize method",
              got.find("initialize") != std::string::npos);

  const std::string reply =
      "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"ok\":true}}";
  Blunder::mcpWriteMessage(reply);
  DWORD avail = 0;
  expect_true("stdout has bytes without FlushFileBuffers wait",
              PeekNamedPipe(real_out_r, nullptr, 0, nullptr, &avail, nullptr) !=
                      0 &&
                  avail > 0);
  std::string framed;
  expect_true("read initialize reply from OS stdout",
              readFramed(real_out_r, framed));
  expect_true("reply body on OS stdout",
              framed.find("\"ok\":true") != std::string::npos);

  (void)SetStdHandle(STD_INPUT_HANDLE, old_in);
  (void)SetStdHandle(STD_OUTPUT_HANDLE, old_out);
  if (old_fd0 >= 0) {
    (void)_dup2(old_fd0, 0);
    (void)_close(old_fd0);
  }
  if (old_fd1 >= 0) {
    (void)_dup2(old_fd1, 1);
    (void)_close(old_fd1);
  }
  if (real_in_r != INVALID_HANDLE_VALUE) {
    (void)CloseHandle(real_in_r);
  }
  if (real_in_w != INVALID_HANDLE_VALUE) {
    (void)CloseHandle(real_in_w);
  }
  if (real_out_r != INVALID_HANDLE_VALUE) {
    (void)CloseHandle(real_out_r);
  }
  if (real_out_w != INVALID_HANDLE_VALUE) {
    (void)CloseHandle(real_out_w);
  }
  if (dummy_w != INVALID_HANDLE_VALUE) {
    (void)CloseHandle(dummy_w);
  }
}
#endif

}  // namespace

int main() {
  using namespace Blunder;

#ifdef _WIN32
  char name[80];
  std::snprintf(name, sizeof(name), "\\\\.\\pipe\\blunder-editor-mcp-test-%lu",
                GetCurrentProcessId());
#else
  char name[80];
  std::snprintf(name, sizeof(name), "/tmp/blunder-editor-mcp-test-%d.sock",
                ::getpid());
#endif

  expect_true("listen start", mcpListenStartOn(name));

#ifdef _WIN32
  HANDLE client = connectRetry(name);
  expect_true("client connect", client != INVALID_HANDLE_VALUE);
  if (client == INVALID_HANDLE_VALUE) {
    mcpListenStop();
    return 1;
  }
#else
  const int client = connectRetry(name);
  expect_true("client connect", client >= 0);
  if (client < 0) {
    mcpListenStop();
    return 1;
  }
#endif

  const std::string init =
      "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{}}";
  expect_true("write initialize", writeFramed(client, init));

  std::string taken;
  bool got = false;
  for (int i = 0; i < 50; ++i) {
    if (mcpListenTakeMessage(taken)) {
      got = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  expect_true("server took initialize", got);
  expect_true("taken is initialize",
              taken.find("initialize") != std::string::npos);

  EditorSessionLaunch session;
  session.ok = true;
  MachineAdapterHost host;
  const std::string reply = mcpHandleMessage(taken, session, host);
  expect_true("initialize names blunder-editor",
              reply.find("blunder-editor") != std::string::npos);
  mcpListenWriteMessage(reply);

  std::string framed;
  expect_true("read initialize reply", readFramed(client, framed));
  expect_true("reply names blunder-editor",
              framed.find("blunder-editor") != std::string::npos);

#ifdef _WIN32
  (void)CloseHandle(client);
#else
  (void)::close(client);
#endif
  mcpListenStop();

#ifdef _WIN32
  testStdioPrefersOsHandle();
#endif

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
