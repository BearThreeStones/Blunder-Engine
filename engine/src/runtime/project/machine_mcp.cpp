#include "runtime/project/machine_mcp.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <errno.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace Blunder {

#ifdef _WIN32
namespace {
HANDLE g_mcp_stdin = INVALID_HANDLE_VALUE;
HANDLE g_mcp_stdout = INVALID_HANDLE_VALUE;

bool handleIsPipe(HANDLE handle) {
  return handle != nullptr && handle != INVALID_HANDLE_VALUE &&
         GetFileType(handle) == FILE_TYPE_PIPE;
}

void closeCapturedPipe(HANDLE& slot) {
  if (!handleIsPipe(slot)) {
    slot = INVALID_HANDLE_VALUE;
    return;
  }
  const HANDLE std_in = GetStdHandle(STD_INPUT_HANDLE);
  const HANDLE std_out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (slot != std_in && slot != std_out) {
    (void)CloseHandle(slot);
  }
  slot = INVALID_HANDLE_VALUE;
}

void capturePipeHandle(HANDLE candidate, HANDLE& slot) {
  if (!handleIsPipe(candidate) || handleIsPipe(slot)) {
    return;
  }
  HANDLE duplicated = INVALID_HANDLE_VALUE;
  if (DuplicateHandle(GetCurrentProcess(), candidate, GetCurrentProcess(),
                      &duplicated, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
    slot = duplicated;
  } else {
    slot = candidate;
  }
}

void capturePipeHandleReplace(HANDLE candidate, HANDLE& slot) {
  if (!handleIsPipe(candidate)) {
    return;
  }
  if (slot == candidate) {
    return;
  }
  HANDLE duplicated = INVALID_HANDLE_VALUE;
  if (!DuplicateHandle(GetCurrentProcess(), candidate, GetCurrentProcess(),
                       &duplicated, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
    duplicated = candidate;
  }
  if (slot == duplicated) {
    return;
  }
  closeCapturedPipe(slot);
  slot = duplicated;
}
}  // namespace
#endif

void mcpCaptureStdioHandles() {
#ifdef _WIN32
  // Cursor/Node inherit OS pipes on GetStdHandle. CRT FILE* stdin can be a
  // different anonymous pipe on WIN32_EXECUTABLE; pinning that first made
  // ReadFile wait forever for JSON-RPC initialize.
  const HANDLE os_in = GetStdHandle(STD_INPUT_HANDLE);
  const HANDLE os_out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (handleIsPipe(os_in)) {
    capturePipeHandleReplace(os_in, g_mcp_stdin);
  } else if (!handleIsPipe(g_mcp_stdin) && stdin != nullptr) {
    capturePipeHandle(
        reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stdin))), g_mcp_stdin);
  }
  if (handleIsPipe(os_out)) {
    capturePipeHandleReplace(os_out, g_mcp_stdout);
  } else if (!handleIsPipe(g_mcp_stdout) && stdout != nullptr) {
    capturePipeHandle(
        reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stdout))),
        g_mcp_stdout);
  }
  if (handleIsPipe(g_mcp_stdin) && stdin != nullptr) {
    const int fd = _fileno(stdin);
    if (fd >= 0) {
      (void)_setmode(fd, _O_BINARY);
    }
  }
  if (handleIsPipe(g_mcp_stdout) && stdout != nullptr) {
    const int fd = _fileno(stdout);
    if (fd >= 0) {
      (void)_setmode(fd, _O_BINARY);
    }
  }
#endif
}

void mcpDetachCrtStdio() {
#ifdef _WIN32
  if (!handleIsPipe(g_mcp_stdin) && !handleIsPipe(g_mcp_stdout)) {
    return;
  }
  FILE* nul = nullptr;
  if (fopen_s(&nul, "NUL", "r+") != 0 || nul == nullptr) {
    return;
  }
  const int nul_fd = _fileno(nul);
  if (handleIsPipe(g_mcp_stdin)) {
    (void)_dup2(nul_fd, 0);
  }
  if (handleIsPipe(g_mcp_stdout)) {
    (void)_dup2(nul_fd, 1);
  }
  (void)fclose(nul);
#endif
}

#ifdef _WIN32
HANDLE mcpStdinHandle() {
  mcpCaptureStdioHandles();
  if (g_mcp_stdin != nullptr && g_mcp_stdin != INVALID_HANDLE_VALUE) {
    return g_mcp_stdin;
  }
  return GetStdHandle(STD_INPUT_HANDLE);
}

HANDLE mcpStdoutHandle() {
  mcpCaptureStdioHandles();
  if (g_mcp_stdout != nullptr && g_mcp_stdout != INVALID_HANDLE_VALUE) {
    return g_mcp_stdout;
  }
  return GetStdHandle(STD_OUTPUT_HANDLE);
}

namespace {
struct McpStdioCaptureAtLoad {
  McpStdioCaptureAtLoad() { mcpCaptureStdioHandles(); }
} g_mcp_stdio_capture_at_load;
}  // namespace
#endif

namespace {

bool jsonExtractObject(const std::string& src, const char* key, std::string& out) {
  const std::string needle = std::string("\"") + key + "\"";
  const size_t pos = src.find(needle);
  if (pos == std::string::npos) {
    return false;
  }
  const size_t colon = src.find(':', pos + needle.size());
  if (colon == std::string::npos) {
    return false;
  }
  size_t i = colon + 1;
  while (i < src.size() && (src[i] == ' ' || src[i] == '\t' || src[i] == '\n' ||
                            src[i] == '\r')) {
    ++i;
  }
  if (i >= src.size() || src[i] != '{') {
    return false;
  }
  int depth = 0;
  bool in_string = false;
  bool escape = false;
  const size_t begin = i;
  for (; i < src.size(); ++i) {
    const char c = src[i];
    if (in_string) {
      if (escape) {
        escape = false;
        continue;
      }
      if (c == '\\') {
        escape = true;
        continue;
      }
      if (c == '"') {
        in_string = false;
      }
      continue;
    }
    if (c == '"') {
      in_string = true;
      continue;
    }
    if (c == '{') {
      ++depth;
    } else if (c == '}') {
      --depth;
      if (depth == 0) {
        out = src.substr(begin, i - begin + 1);
        return true;
      }
    }
  }
  return false;
}

bool jsonExtractString(const std::string& src, const char* key, std::string& out) {
  const std::string needle = std::string("\"") + key + "\"";
  const size_t pos = src.find(needle);
  if (pos == std::string::npos) {
    return false;
  }
  const size_t colon = src.find(':', pos + needle.size());
  if (colon == std::string::npos) {
    return false;
  }
  size_t i = colon + 1;
  while (i < src.size() && (src[i] == ' ' || src[i] == '\t' || src[i] == '\n' ||
                            src[i] == '\r')) {
    ++i;
  }
  if (i >= src.size() || src[i] != '"') {
    return false;
  }
  ++i;
  out.clear();
  while (i < src.size() && src[i] != '"') {
    if (src[i] == '\\' && i + 1 < src.size()) {
      ++i;
    }
    out.push_back(src[i]);
    ++i;
  }
  return true;
}

bool jsonExtractRawId(const std::string& src, std::string& out) {
  const size_t pos = src.find("\"id\"");
  if (pos == std::string::npos) {
    out = "null";
    return false;
  }
  const size_t colon = src.find(':', pos);
  if (colon == std::string::npos) {
    out = "null";
    return false;
  }
  size_t i = colon + 1;
  while (i < src.size() && (src[i] == ' ' || src[i] == '\t')) {
    ++i;
  }
  if (i >= src.size()) {
    out = "null";
    return false;
  }
  if (src[i] == '"') {
    std::string value;
    if (!jsonExtractString(src, "id", value)) {
      out = "null";
      return false;
    }
    out = "\"" + value + "\"";
    return true;
  }
  const size_t end = src.find_first_of(",}", i);
  out = src.substr(i, end == std::string::npos ? std::string::npos : end - i);
  while (!out.empty() && (out.back() == ' ' || out.back() == '\r' ||
                          out.back() == '\n')) {
    out.pop_back();
  }
  return true;
}

std::string jsonRpcError(const std::string& id, int code, const char* message) {
  std::ostringstream os;
  os << "{\"jsonrpc\":\"2.0\",\"id\":" << id << ",\"error\":{\"code\":" << code
     << ",\"message\":\"" << message << "\"}}";
  return os.str();
}

std::string jsonRpcResult(const std::string& id, const std::string& result) {
  return std::string("{\"jsonrpc\":\"2.0\",\"id\":") + id + ",\"result\":" +
         result + "}";
}

void applyArgString(EditorSessionLaunch& launch, const std::string& key,
                    const std::string& value) {
  if (key == "subject") {
    launch.cli.subject = value.c_str();
  } else if (key == "out") {
    launch.cli.out_path = value.c_str();
  } else if (key == "name" || key == "entity") {
    launch.cli.entity = value.c_str();
  } else if (key == "shape") {
    launch.cli.sweep_shape = value.c_str();
  } else if (key == "asset") {
    launch.cli.asset = value.c_str();
  } else if (key == "scene") {
    launch.scene = value.c_str();
  } else if (key == "primary_group") {
    launch.cli.primary_group = value.c_str();
  } else if (key == "dog_group") {
    launch.cli.dog_group = value.c_str();
  } else if (key == "handler_group") {
    launch.cli.handler_group = value.c_str();
  } else if (key == "pivot_group") {
    launch.cli.pivot_group = value.c_str();
  }
}

void applyArgNumber(EditorSessionLaunch& launch, const std::string& key,
                    const std::string& value) {
  char* end = nullptr;
  if (key == "steps") {
    launch.cli.steps = static_cast<uint32_t>(std::strtoul(value.c_str(), &end, 10));
  } else if (key == "tx") {
    launch.cli.tx = std::strtof(value.c_str(), &end);
  } else if (key == "ty") {
    launch.cli.ty = std::strtof(value.c_str(), &end);
  } else if (key == "tz") {
    launch.cli.tz = std::strtof(value.c_str(), &end);
  } else if (key == "qx") {
    launch.cli.qx = std::strtof(value.c_str(), &end);
  } else if (key == "qy") {
    launch.cli.qy = std::strtof(value.c_str(), &end);
  } else if (key == "qz") {
    launch.cli.qz = std::strtof(value.c_str(), &end);
  } else if (key == "qw") {
    launch.cli.qw = std::strtof(value.c_str(), &end);
  } else if (key == "sx") {
    launch.cli.sx = std::strtof(value.c_str(), &end);
  } else if (key == "sy") {
    launch.cli.sy = std::strtof(value.c_str(), &end);
  } else if (key == "sz") {
    launch.cli.sz = std::strtof(value.c_str(), &end);
  } else if (key == "dx") {
    launch.cli.dx = std::strtof(value.c_str(), &end);
  } else if (key == "dy") {
    launch.cli.dy = std::strtof(value.c_str(), &end);
  } else if (key == "wheel") {
    launch.cli.wheel = std::strtof(value.c_str(), &end);
  } else if (key == "eye_x") {
    launch.cli.eye_x = std::strtof(value.c_str(), &end);
    launch.cli.has_eye = true;
  } else if (key == "eye_y") {
    launch.cli.eye_y = std::strtof(value.c_str(), &end);
    launch.cli.has_eye = true;
  } else if (key == "eye_z") {
    launch.cli.eye_z = std::strtof(value.c_str(), &end);
    launch.cli.has_eye = true;
  } else if (key == "target_x") {
    launch.cli.target_x = std::strtof(value.c_str(), &end);
    launch.cli.has_target = true;
  } else if (key == "target_y") {
    launch.cli.target_y = std::strtof(value.c_str(), &end);
    launch.cli.has_target = true;
  } else if (key == "target_z") {
    launch.cli.target_z = std::strtof(value.c_str(), &end);
    launch.cli.has_target = true;
  } else if (key == "ox") {
    launch.cli.ox = std::strtof(value.c_str(), &end);
  } else if (key == "oy") {
    launch.cli.oy = std::strtof(value.c_str(), &end);
  } else if (key == "oz") {
    launch.cli.oz = std::strtof(value.c_str(), &end);
  } else if (key == "dz") {
    launch.cli.dz = std::strtof(value.c_str(), &end);
  } else if (key == "max_distance") {
    launch.cli.max_distance = std::strtof(value.c_str(), &end);
  } else if (key == "mask") {
    launch.cli.mask = static_cast<uint32_t>(std::strtoul(value.c_str(), &end, 0));
  } else if (key == "hx") {
    launch.cli.hx = std::strtof(value.c_str(), &end);
  } else if (key == "hy") {
    launch.cli.hy = std::strtof(value.c_str(), &end);
  } else if (key == "hz") {
    launch.cli.hz = std::strtof(value.c_str(), &end);
  } else if (key == "sphere_radius") {
    launch.cli.sphere_radius = std::strtof(value.c_str(), &end);
  } else if (key == "capsule_radius") {
    launch.cli.capsule_radius = std::strtof(value.c_str(), &end);
  } else if (key == "capsule_half_height") {
    launch.cli.capsule_half_height = std::strtof(value.c_str(), &end);
  } else if (key == "leash_length") {
    launch.cli.leash_length = std::strtof(value.c_str(), &end);
    launch.cli.has_leash_length = true;
  } else if (key == "magnet_x") {
    launch.cli.magnet_x = std::strtof(value.c_str(), &end);
    launch.cli.has_magnet = true;
  } else if (key == "magnet_y") {
    launch.cli.magnet_y = std::strtof(value.c_str(), &end);
    launch.cli.has_magnet = true;
  } else if (key == "magnet_z") {
    launch.cli.magnet_z = std::strtof(value.c_str(), &end);
    launch.cli.has_magnet = true;
  } else if (key == "magnet_radius") {
    launch.cli.magnet_radius = std::strtof(value.c_str(), &end);
    launch.cli.has_magnet = true;
  } else if (key == "max_length") {
    launch.cli.max_length = std::strtof(value.c_str(), &end);
    launch.cli.has_max_length = true;
  }
}

void scrapeArguments(const std::string& src, EditorSessionLaunch& launch) {
  const char* keys[] = {"subject", "out",     "name", "entity", "asset", "scene",
                        "steps",   "tx",      "ty",   "tz",     "qx",    "qy",
                        "qz",      "qw",      "sx",   "sy",     "sz",    "dx",
                        "dy",      "dz",      "wheel", "eye_x", "eye_y", "eye_z",
                        "target_x", "target_y", "target_z", "ox", "oy", "oz",
                        "max_distance", "mask", "shape", "hx", "hy", "hz",
                        "sphere_radius", "capsule_radius",
                        "capsule_half_height", "primary_group", "leash_length",
                        "magnet_x", "magnet_y", "magnet_z", "magnet_radius",
                        "dog_group", "handler_group", "pivot_group",
                        "max_length"};
  for (const char* key : keys) {
    std::string value;
    if (jsonExtractString(src, key, value)) {
      applyArgString(launch, key, value);
      continue;
    }
    const std::string needle = std::string("\"") + key + "\"";
    const size_t pos = src.find(needle);
    if (pos == std::string::npos) {
      continue;
    }
    const size_t colon = src.find(':', pos + needle.size());
    if (colon == std::string::npos) {
      continue;
    }
    size_t i = colon + 1;
    while (i < src.size() && (src[i] == ' ' || src[i] == '\t')) {
      ++i;
    }
    if (i < src.size() && src.compare(i, 4, "true") == 0 &&
        std::strcmp(key, "save") == 0) {
      launch.cli.save = true;
      continue;
    }
    const size_t end = src.find_first_of(",} \n\r", i);
    const std::string raw =
        src.substr(i, end == std::string::npos ? std::string::npos : end - i);
    applyArgNumber(launch, key, raw);
  }
  if (src.find("\"save\":true") != std::string::npos ||
      src.find("\"save\": true") != std::string::npos) {
    launch.cli.save = true;
  }
  if (src.find("\"enabled\":true") != std::string::npos ||
      src.find("\"enabled\": true") != std::string::npos) {
    launch.cli.enabled = true;
    launch.cli.has_enabled = true;
  } else if (src.find("\"enabled\":false") != std::string::npos ||
             src.find("\"enabled\": false") != std::string::npos) {
    launch.cli.enabled = false;
    launch.cli.has_enabled = true;
  }
  if (src.find("\"collide_with_areas\":true") != std::string::npos ||
      src.find("\"collide_with_areas\": true") != std::string::npos) {
    launch.cli.collide_with_areas = true;
  }
  if (src.find("\"magnet_enabled\":true") != std::string::npos ||
      src.find("\"magnet_enabled\": true") != std::string::npos) {
    launch.cli.magnet_enabled = true;
    launch.cli.has_magnet = true;
  } else if (src.find("\"magnet_enabled\":false") != std::string::npos ||
             src.find("\"magnet_enabled\": false") != std::string::npos) {
    launch.cli.magnet_enabled = false;
    launch.cli.has_magnet = true;
  }
}

const char* k_tools_list =
    "{\"tools\":["
    "{\"name\":\"query\",\"description\":\"Authorship Query\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"subject\":{\"type\":"
    "\"string\"},\"name\":{\"type\":\"string\"},\"asset\":{\"type\":\"string\"}}"
    "}},"
    "{\"name\":\"op\",\"description\":\"Authorship transform Op\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":"
    "\"string\"},\"tx\":{\"type\":\"number\"},\"ty\":{\"type\":\"number\"},"
    "\"tz\":{\"type\":\"number\"}}}},"
    "{\"name\":\"diagnose\",\"description\":\"Authorship Diagnose\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"subject\":{\"type\":"
    "\"string\"},\"asset\":{\"type\":\"string\"}}}},"
    "{\"name\":\"capture\",\"description\":\"Host observation Capture\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"subject\":{\"type\":"
    "\"string\"},\"asset\":{\"type\":\"string\"}}}},"
    "{\"name\":\"get-camera\",\"description\":\"Read Viewport editor camera "
    "(eye, target, yaw, pitch, distance). Headless --mcp session camera.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"set-camera\",\"description\":\"Set Viewport editor camera "
    "look-at (eye + target). Headless --mcp session camera.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"eye_x\":{\"type\":"
    "\"number\"},\"eye_y\":{\"type\":\"number\"},\"eye_z\":{\"type\":\"number\"},"
    "\"target_x\":{\"type\":\"number\"},\"target_y\":{\"type\":\"number\"},"
    "\"target_z\":{\"type\":\"number\"}}}},"
    "{\"name\":\"orbit\",\"description\":\"MMB world-origin tumble from current "
    "eye. Pivot (0,0,0). No look-at snap. dx/dy are pixel deltas.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dx\":{\"type\":"
    "\"number\"},\"dy\":{\"type\":\"number\"}}}},"
    "{\"name\":\"orbit-camera\",\"description\":\"RMB camera-pivot orbit. Keeps "
    "the eye; rotates look target. dx/dy are pixel deltas.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dx\":{\"type\":"
    "\"number\"},\"dy\":{\"type\":\"number\"}}}},"
    "{\"name\":\"pan\",\"description\":\"Shift+MMB pan. dx/dy are pixel "
    "deltas.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"dx\":{\"type\":"
    "\"number\"},\"dy\":{\"type\":\"number\"}}}},"
    "{\"name\":\"zoom\",\"description\":\"Wheel zoom along view (unclamped "
    "except the existing orbit distance cap). wheel matches scroll Y.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"wheel\":{\"type\":"
    "\"number\"}}}},"
    "{\"name\":\"play\",\"description\":\"Start Play Session\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"pause\",\"description\":\"Play Pause\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"resume\",\"description\":\"Play Resume\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"stop\",\"description\":\"Play Stop\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"step\",\"description\":\"Play step\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"steps\":{\"type\":"
    "\"integer\"}}}},"
    "{\"name\":\"play-frame\",\"description\":\"Play frame\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"save\",\"description\":\"Persist Live document\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"vrs-status\",\"description\":\"Viewport VRS / deferred status "
    "(extension, attachment, overlay, GPU). Windowed or headless.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"set-vrs-rate-mask\",\"description\":\"Toggle Viewport VRS "
    "rate-mask overlay (Figure 9.4 colours). Default off. Windowed editor only; "
    "not Player / Preview / Thumbnail.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"enabled\":{\"type\":"
    "\"boolean\"}}}},"
    "{\"name\":\"select\",\"description\":\"Select a Live entity by name so "
    "Camera Preview / Mesh Preview chrome can show.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":"
    "\"string\"}}}},"
    "{\"name\":\"focus\",\"description\":\"Frame the current selection (F key): "
    "snap editor camera onto selection AABB, or world bounds if nothing "
    "selected.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
    "{\"name\":\"ray\",\"description\":\"Physics raycast in SI metres (Play/Edit "
    "same query). origin ox/oy/oz, direction dx/dy/dz, max_distance, mask, "
    "collide_with_areas.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"ox\":{\"type\":"
    "\"number\"},\"oy\":{\"type\":\"number\"},\"oz\":{\"type\":\"number\"},"
    "\"dx\":{\"type\":\"number\"},\"dy\":{\"type\":\"number\"},\"dz\":{\"type\":"
    "\"number\"},\"max_distance\":{\"type\":\"number\"},\"mask\":{\"type\":"
    "\"integer\"},\"collide_with_areas\":{\"type\":\"boolean\"}}}},"
    "{\"name\":\"shapecast\",\"description\":\"Physics box/sphere/capsule "
    "shapecast in SI metres (same query as Play). shape, origin ox/oy/oz, "
    "direction dx/dy/dz, hx/hy/hz, sphere_radius, capsule_radius, "
    "capsule_half_height, max_distance, mask, collide_with_areas.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"shape\":{\"type\":"
    "\"string\"},\"ox\":{\"type\":\"number\"},\"oy\":{\"type\":\"number\"},"
    "\"oz\":{\"type\":\"number\"},\"dx\":{\"type\":\"number\"},\"dy\":{\"type\":"
    "\"number\"},\"dz\":{\"type\":\"number\"},\"hx\":{\"type\":\"number\"},"
    "\"hy\":{\"type\":\"number\"},\"hz\":{\"type\":\"number\"},"
    "\"sphere_radius\":{\"type\":\"number\"},\"capsule_radius\":{\"type\":"
    "\"number\"},\"capsule_half_height\":{\"type\":\"number\"},"
    "\"max_distance\":{\"type\":\"number\"},\"mask\":{\"type\":\"integer\"},"
    "\"collide_with_areas\":{\"type\":\"boolean\"}}}},"
    "{\"name\":\"group\",\"description\":\"List entity names in a scene group.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":"
    "\"string\"}}}},"
    "{\"name\":\"collider\",\"description\":\"Read Collider Unique shape/body for "
    "an entity name.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":"
    "\"string\"}}}},"
    "{\"name\":\"camera-follow\",\"description\":\"Add or update CameraFollow "
    "Unique on a live entity. Does not save. Does not run follow math.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":"
    "\"string\"},\"enabled\":{\"type\":\"boolean\"},\"primary_group\":{\"type\":"
    "\"string\"},\"leash_length\":{\"type\":\"number\"},\"magnet_enabled\":{"
    "\"type\":\"boolean\"},\"magnet_x\":{\"type\":\"number\"},\"magnet_y\":{"
    "\"type\":\"number\"},\"magnet_z\":{\"type\":\"number\"},"
    "\"magnet_radius\":{\"type\":\"number\"}}}},"
    "{\"name\":\"leash\",\"description\":\"Add or update gameplay Leash Unique "
    "on a live entity (max length, pull/drag, stamina, Line3D wrap). Does not "
    "save. Does not change camera zoom or Input.GetMove.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":"
    "\"string\"},\"enabled\":{\"type\":\"boolean\"},\"dog_group\":{\"type\":"
    "\"string\"},\"handler_group\":{\"type\":\"string\"},\"pivot_group\":{"
    "\"type\":\"string\"},\"max_length\":{\"type\":\"number\"}}}}"
    "]}";

}  // namespace

bool mcpStdinHasBytes() {
#ifdef _WIN32
  HANDLE handle = mcpStdinHandle();
  if (handle == INVALID_HANDLE_VALUE || handle == nullptr) {
    return false;
  }
  DWORD avail = 0;
  if (!PeekNamedPipe(handle, nullptr, 0, nullptr, &avail, nullptr)) {
    return false;
  }
  return avail > 0;
#else
  pollfd fd{};
  fd.fd = STDIN_FILENO;
  fd.events = POLLIN;
  return poll(&fd, 1, 0) > 0;
#endif
}

bool mcpStdinClosed() {
#ifdef _WIN32
  HANDLE handle = mcpStdinHandle();
  if (handle == INVALID_HANDLE_VALUE || handle == nullptr) {
    return true;
  }
  DWORD avail = 0;
  if (PeekNamedPipe(handle, nullptr, 0, nullptr, &avail, nullptr)) {
    return false;
  }
  const DWORD err = GetLastError();
  return err == ERROR_BROKEN_PIPE || err == ERROR_PIPE_NOT_CONNECTED;
#else
  pollfd fd{};
  fd.fd = STDIN_FILENO;
  fd.events = POLLIN;
  const int r = poll(&fd, 1, 0);
  if (r < 0) {
    return true;
  }
  return (fd.revents & (POLLHUP | POLLERR | POLLNVAL)) != 0;
#endif
}

bool mcpMessageNeedsEngine(const std::string& request) {
  std::string method;
  if (!jsonExtractString(request, "method", method)) {
    return false;
  }
  return method == "tools/call";
}

namespace {

#ifdef _WIN32
bool mcpReadExact(HANDLE handle, void* buf, DWORD n) {
  auto* bytes = static_cast<char*>(buf);
  DWORD got_total = 0;
  while (got_total < n) {
    DWORD got = 0;
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ov.hEvent != nullptr) {
      const BOOL ok =
          ReadFile(handle, bytes + got_total, n - got_total, &got, &ov);
      if (ok) {
        (void)CloseHandle(ov.hEvent);
        if (got == 0) {
          return false;
        }
        got_total += got;
        continue;
      }
      const DWORD err = GetLastError();
      if (err == ERROR_IO_PENDING) {
        const BOOL done = GetOverlappedResult(handle, &ov, &got, TRUE);
        (void)CloseHandle(ov.hEvent);
        if (!done || got == 0) {
          return false;
        }
        got_total += got;
        continue;
      }
      (void)CloseHandle(ov.hEvent);
      if (err != ERROR_INVALID_PARAMETER) {
        return false;
      }
    }
    if (!ReadFile(handle, bytes + got_total, n - got_total, &got, nullptr) ||
        got == 0) {
      return false;
    }
    got_total += got;
  }
  return true;
}

bool lineStartsWith(const std::string& line, const char* prefix);

bool mcpReadExactOverlapped(HANDLE handle, void* buf, DWORD n) {
  auto* bytes = static_cast<char*>(buf);
  DWORD got_total = 0;
  while (got_total < n) {
    DWORD got = 0;
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ov.hEvent == nullptr) {
      return false;
    }
    const BOOL ok =
        ReadFile(handle, bytes + got_total, n - got_total, &got, &ov);
    if (!ok) {
      const DWORD err = GetLastError();
      if (err != ERROR_IO_PENDING) {
        (void)CloseHandle(ov.hEvent);
        return false;
      }
      if (!GetOverlappedResult(handle, &ov, &got, TRUE) || got == 0) {
        (void)CloseHandle(ov.hEvent);
        return false;
      }
    }
    (void)CloseHandle(ov.hEvent);
    if (got == 0) {
      return false;
    }
    got_total += got;
  }
  return true;
}

bool mcpReadLineOverlapped(HANDLE handle, std::string& line) {
  line.clear();
  char c = 0;
  while (mcpReadExactOverlapped(handle, &c, 1)) {
    if (c == '\n') {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      return true;
    }
    line.push_back(c);
  }
  return !line.empty();
}

bool mcpReadMessageFromHandleOverlapped(HANDLE hin, std::string& json) {
  json.clear();
  if (hin == nullptr || hin == INVALID_HANDLE_VALUE) {
    return false;
  }
  std::string line;
  if (!mcpReadLineOverlapped(hin, line)) {
    return false;
  }
  const char* k_content_length = "Content-Length:";
  if (!lineStartsWith(line, k_content_length)) {
    json = std::move(line);
    return !json.empty();
  }
  int content_length = std::atoi(line.c_str() + std::strlen(k_content_length));
  while (true) {
    std::string header;
    if (!mcpReadLineOverlapped(hin, header)) {
      return false;
    }
    if (header.empty()) {
      break;
    }
    if (lineStartsWith(header, k_content_length)) {
      content_length =
          std::atoi(header.c_str() + std::strlen(k_content_length));
    }
  }
  if (content_length < 0) {
    return false;
  }
  json.resize(static_cast<size_t>(content_length));
  return mcpReadExactOverlapped(hin, json.data(),
                                static_cast<DWORD>(content_length));
}

bool mcpReadLine(HANDLE handle, std::string& line) {
  line.clear();
  char c = 0;
  while (mcpReadExact(handle, &c, 1)) {
    if (c == '\n') {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      return true;
    }
    line.push_back(c);
  }
  return !line.empty();
}

bool mcpWriteAll(HANDLE handle, const char* data, size_t n) {
  size_t off = 0;
  while (off < n) {
    DWORD chunk = static_cast<DWORD>(n - off);
    DWORD written = 0;
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ov.hEvent != nullptr) {
      const BOOL ok = WriteFile(handle, data + off, chunk, &written, &ov);
      if (ok) {
        (void)CloseHandle(ov.hEvent);
        if (written == 0) {
          return false;
        }
        off += written;
        continue;
      }
      const DWORD err = GetLastError();
      if (err == ERROR_IO_PENDING) {
        const BOOL done = GetOverlappedResult(handle, &ov, &written, TRUE);
        (void)CloseHandle(ov.hEvent);
        if (!done || written == 0) {
          return false;
        }
        off += written;
        continue;
      }
      (void)CloseHandle(ov.hEvent);
      if (err != ERROR_INVALID_PARAMETER) {
        return false;
      }
    }
    if (!WriteFile(handle, data + off, chunk, &written, nullptr) ||
        written == 0) {
      return false;
    }
    off += written;
  }
  return true;
}

bool mcpWriteAllOverlapped(HANDLE handle, const char* data, size_t n) {
  size_t off = 0;
  while (off < n) {
    DWORD written = 0;
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ov.hEvent == nullptr) {
      return false;
    }
    const DWORD chunk = static_cast<DWORD>(n - off);
    const BOOL ok = WriteFile(handle, data + off, chunk, &written, &ov);
    if (!ok) {
      const DWORD err = GetLastError();
      if (err != ERROR_IO_PENDING) {
        (void)CloseHandle(ov.hEvent);
        return false;
      }
      if (!GetOverlappedResult(handle, &ov, &written, TRUE) || written == 0) {
        (void)CloseHandle(ov.hEvent);
        return false;
      }
    }
    (void)CloseHandle(ov.hEvent);
    if (written == 0) {
      return false;
    }
    off += written;
  }
  return true;
}

void mcpWriteMessageToHandleOverlapped(HANDLE hout, const std::string& json) {
  if (hout == nullptr || hout == INVALID_HANDLE_VALUE) {
    return;
  }
  char header[64];
  const int header_n = std::snprintf(
      header, sizeof(header), "Content-Length: %zu\r\n\r\n", json.size());
  if (header_n > 0) {
    (void)mcpWriteAllOverlapped(hout, header, static_cast<size_t>(header_n));
  }
  (void)mcpWriteAllOverlapped(hout, json.data(), json.size());
}

bool lineStartsWith(const std::string& line, const char* prefix) {
  const size_t n = std::strlen(prefix);
  return line.size() >= n && std::strncmp(line.c_str(), prefix, n) == 0;
}

bool mcpReadMessageFromHandle(HANDLE hin, std::string& json) {
  json.clear();
  if (hin == nullptr || hin == INVALID_HANDLE_VALUE) {
    return false;
  }
  std::string line;
  if (!mcpReadLine(hin, line)) {
    return false;
  }
  const char* k_content_length = "Content-Length:";
  if (!lineStartsWith(line, k_content_length)) {
    json = std::move(line);
    return !json.empty();
  }
  int content_length = std::atoi(line.c_str() + std::strlen(k_content_length));
  while (true) {
    std::string header;
    if (!mcpReadLine(hin, header)) {
      return false;
    }
    if (header.empty()) {
      break;
    }
    if (lineStartsWith(header, k_content_length)) {
      content_length =
          std::atoi(header.c_str() + std::strlen(k_content_length));
    }
  }
  if (content_length < 0) {
    return false;
  }
  json.resize(static_cast<size_t>(content_length));
  return mcpReadExact(hin, json.data(), static_cast<DWORD>(content_length));
}

void mcpWriteMessageToHandle(HANDLE hout, const std::string& json) {
  if (hout == nullptr || hout == INVALID_HANDLE_VALUE) {
    return;
  }
  char header[64];
  const int header_n = std::snprintf(
      header, sizeof(header), "Content-Length: %zu\r\n\r\n", json.size());
  if (header_n > 0) {
    (void)mcpWriteAll(hout, header, static_cast<size_t>(header_n));
  }
  (void)mcpWriteAll(hout, json.data(), json.size());
  // FlushFileBuffers on a pipe waits until the other end reads. Cursor and
  // .NET Peek() can sit on stdout without consuming, so initialize never
  // completes. Kernel pipe buffers already hold the bytes after WriteFile.
  if (GetFileType(hout) != FILE_TYPE_PIPE) {
    (void)FlushFileBuffers(hout);
  }
}
#endif

#ifndef _WIN32
bool mcpReadExactFd(int fd, void* buf, size_t n) {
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

bool mcpReadLineFd(int fd, std::string& line) {
  line.clear();
  char c = 0;
  while (mcpReadExactFd(fd, &c, 1)) {
    if (c == '\n') {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      return true;
    }
    line.push_back(c);
  }
  return !line.empty();
}

bool mcpWriteAllFd(int fd, const char* data, size_t n) {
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

bool mcpReadMessageFromFd(int fd, std::string& json) {
  json.clear();
  if (fd < 0) {
    return false;
  }
  std::string line;
  if (!mcpReadLineFd(fd, line)) {
    return false;
  }
  const char* k_content_length = "Content-Length:";
  const size_t key_n = std::strlen(k_content_length);
  if (line.size() < key_n ||
      std::strncmp(line.c_str(), k_content_length, key_n) != 0) {
    json = std::move(line);
    return !json.empty();
  }
  int content_length = std::atoi(line.c_str() + key_n);
  while (true) {
    std::string header;
    if (!mcpReadLineFd(fd, header)) {
      return false;
    }
    if (header.empty()) {
      break;
    }
    if (header.size() >= key_n &&
        std::strncmp(header.c_str(), k_content_length, key_n) == 0) {
      content_length = std::atoi(header.c_str() + key_n);
    }
  }
  if (content_length < 0) {
    return false;
  }
  json.resize(static_cast<size_t>(content_length));
  return mcpReadExactFd(fd, json.data(), json.size());
}

void mcpWriteMessageToFd(int fd, const std::string& json) {
  if (fd < 0) {
    return;
  }
  char header[64];
  const int header_n = std::snprintf(
      header, sizeof(header), "Content-Length: %zu\r\n\r\n", json.size());
  if (header_n > 0) {
    (void)mcpWriteAllFd(fd, header, static_cast<size_t>(header_n));
  }
  (void)mcpWriteAllFd(fd, json.data(), json.size());
}
#endif

}  // namespace

bool mcpReadMessage(std::string& json) {
  json.clear();
#ifdef _WIN32
  return mcpReadMessageFromHandle(mcpStdinHandle(), json);
#else
  std::string header;
  char line[1024];
  int content_length = -1;
  while (std::fgets(line, sizeof(line), stdin) != nullptr) {
    if (std::strcmp(line, "\r\n") == 0 || std::strcmp(line, "\n") == 0) {
      break;
    }
    header += line;
    const char* key = "Content-Length:";
    const char* found = std::strstr(line, key);
    if (found != nullptr) {
      content_length = std::atoi(found + std::strlen(key));
    }
  }
  if (content_length < 0) {
    return false;
  }
  json.resize(static_cast<size_t>(content_length));
  const size_t got =
      std::fread(json.data(), 1, static_cast<size_t>(content_length), stdin);
  json.resize(got);
  return got == static_cast<size_t>(content_length);
#endif
}

void mcpWriteMessage(const std::string& json) {
#ifdef _WIN32
  mcpWriteMessageToHandle(mcpStdoutHandle(), json);
#else
  std::cout << "Content-Length: " << json.size() << "\r\n\r\n" << json
            << std::flush;
#endif
}

std::string mcpHandleMessage(const std::string& request,
                             const EditorSessionLaunch& session,
                             MachineAdapterHost& host) {
  std::string id;
  jsonExtractRawId(request, id);
  if (id.empty()) {
    id = "null";
  }
  std::string method;
  jsonExtractString(request, "method", method);
  if (method == "initialize") {
    return jsonRpcResult(
        id,
        "{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{\"tools\":{}},"
        "\"serverInfo\":{\"name\":\"blunder-editor\",\"version\":\"0.1\"},"
        "\"instructions\":\"CLI/MCP adapt Authorship, Host observation, and "
        "Play Session on this Editor Session.\"}");
  }
  if (method == "notifications/initialized" || method == "initialized") {
    return {};
  }
  if (method == "tools/list") {
    return jsonRpcResult(id, k_tools_list);
  }
  if (method == "tools/call") {
    EditorSessionLaunch launch = session;
    launch.adapter = MachineAdapterKind::mcp;
    std::string name;
    std::string params;
    std::string arguments;
    if (jsonExtractObject(request, "params", params)) {
      jsonExtractString(params, "name", name);
      jsonExtractObject(params, "arguments", arguments);
    } else {
      jsonExtractString(request, "name", name);
    }
    launch.cli.verb = name.c_str();
    if (!arguments.empty()) {
      scrapeArguments(arguments, launch);
    } else if (params.empty()) {
      scrapeArguments(request, launch);
    }
    MachineResult result;
    dispatchMachineAdapter(launch, host, result);
    std::string text = machineResultJson(result);
    std::string content = "[{\"type\":\"text\",\"text\":";
    // escape text as JSON string via wrapping
    std::string escaped;
    escaped.push_back('"');
    for (char c : text) {
      if (c == '\\' || c == '"') {
        escaped.push_back('\\');
      }
      escaped.push_back(c);
    }
    escaped.push_back('"');
    content += escaped;
    content += "}";
    if (!result.png.empty()) {
      content += ",{\"type\":\"image\",\"mimeType\":\"image/png\",\"data\":\"";
      content += base64Encode(result.png.data(), result.png.size());
      content += "\"}";
    }
    content += "]";
    std::string is_error = result.ok ? "false" : "true";
    return jsonRpcResult(id, std::string("{\"content\":") + content +
                                 ",\"isError\":" + is_error + "}");
  }
  if (method == "ping") {
    return jsonRpcResult(id, "{}");
  }
  return jsonRpcError(id, -32601, "Method not found");
}

namespace {

std::mutex g_listen_inbox_mutex;
std::vector<std::string> g_listen_inbox;
std::mutex g_listen_io_mutex;
std::atomic<bool> g_listen_running{false};
std::atomic<bool> g_listen_client{false};
std::thread g_listen_thread;
std::string g_listen_name;
#ifdef _WIN32
HANDLE g_listen_pipe = INVALID_HANDLE_VALUE;
#else
int g_listen_fd = -1;
int g_listen_client_fd = -1;
#endif

bool mcpMessageIsLocalHandshake(const std::string& request) {
  std::string method;
  if (!jsonExtractString(request, "method", method)) {
    return false;
  }
  return method == "initialize" || method == "initialized" ||
         method == "notifications/initialized" || method == "tools/list" ||
         method == "ping";
}

#ifdef _WIN32
HANDLE mcpConnectPipe(const char* name, DWORD timeout_ms) {
  const DWORD start = GetTickCount();
  while (true) {
    HANDLE handle = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                OPEN_EXISTING, 0, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
      DWORD mode = PIPE_READMODE_BYTE;
      (void)SetNamedPipeHandleState(handle, &mode, nullptr, nullptr);
      return handle;
    }
    const DWORD elapsed = GetTickCount() - start;
    if (timeout_ms == 0 || elapsed >= timeout_ms) {
      return INVALID_HANDLE_VALUE;
    }
    if (GetLastError() == ERROR_PIPE_BUSY) {
      (void)WaitNamedPipeA(name, 50);
    } else {
      Sleep(50);
    }
  }
}

void mcpListenWorker() {
  HANDLE pipe = INVALID_HANDLE_VALUE;
  {
    std::lock_guard<std::mutex> lock(g_listen_io_mutex);
    pipe = g_listen_pipe;
  }
  HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  if (event == nullptr) {
    g_listen_running.store(false);
    return;
  }
  while (g_listen_running.load()) {
    OVERLAPPED ov{};
    ov.hEvent = event;
    (void)ResetEvent(event);
    BOOL connected = ConnectNamedPipe(pipe, &ov);
    DWORD err = connected ? ERROR_SUCCESS : GetLastError();
    if (err == ERROR_IO_PENDING) {
      while (g_listen_running.load()) {
        const DWORD wait = WaitForSingleObject(event, 50);
        if (wait == WAIT_OBJECT_0) {
          DWORD transferred = 0;
          connected = GetOverlappedResult(pipe, &ov, &transferred, FALSE)
                          ? TRUE
                          : FALSE;
          err = connected ? ERROR_SUCCESS : GetLastError();
          break;
        }
      }
      if (!g_listen_running.load()) {
        (void)CancelIoEx(pipe, &ov);
        break;
      }
    }
    if (!g_listen_running.load()) {
      break;
    }
    if (!connected && err != ERROR_PIPE_CONNECTED) {
      continue;
    }
    g_listen_client.store(true);
    while (g_listen_running.load()) {
      DWORD avail = 0;
      if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &avail, nullptr)) {
        break;
      }
      if (avail == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        continue;
      }
      std::string json;
      if (!mcpReadMessageFromHandleOverlapped(pipe, json)) {
        break;
      }
      std::lock_guard<std::mutex> lock(g_listen_inbox_mutex);
      g_listen_inbox.push_back(std::move(json));
    }
    g_listen_client.store(false);
    (void)DisconnectNamedPipe(pipe);
  }
  (void)CloseHandle(event);
}
#else
int mcpConnectUnix(const char* name, int timeout_ms) {
  const auto start = std::chrono::steady_clock::now();
  while (true) {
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
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - start)
                             .count();
    if (timeout_ms == 0 || elapsed >= timeout_ms) {
      return -1;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
}

void mcpListenWorker() {
  int listen_fd = -1;
  {
    std::lock_guard<std::mutex> lock(g_listen_io_mutex);
    listen_fd = g_listen_fd;
  }
  while (g_listen_running.load()) {
    const int client = ::accept(listen_fd, nullptr, nullptr);
    if (!g_listen_running.load()) {
      if (client >= 0) {
        (void)::close(client);
      }
      break;
    }
    if (client < 0) {
      continue;
    }
    {
      std::lock_guard<std::mutex> lock(g_listen_io_mutex);
      g_listen_client_fd = client;
    }
    g_listen_client.store(true);
    while (g_listen_running.load()) {
      std::string json;
      if (!mcpReadMessageFromFd(client, json)) {
        break;
      }
      std::lock_guard<std::mutex> lock(g_listen_inbox_mutex);
      g_listen_inbox.push_back(std::move(json));
    }
    g_listen_client.store(false);
    {
      std::lock_guard<std::mutex> lock(g_listen_io_mutex);
      if (g_listen_client_fd == client) {
        g_listen_client_fd = -1;
      }
    }
    (void)::close(client);
  }
}
#endif

}  // namespace

const char* mcpListenPipeName() {
#ifdef _WIN32
  return "\\\\.\\pipe\\blunder-editor-mcp";
#else
  return "/tmp/blunder-editor-mcp.sock";
#endif
}

bool mcpListenStart() { return mcpListenStartOn(mcpListenPipeName()); }

bool mcpListenStartOn(const char* pipe_name) {
  if (pipe_name == nullptr || pipe_name[0] == '\0') {
    return false;
  }
  if (g_listen_running.load()) {
    return true;
  }
#ifdef _WIN32
  HANDLE pipe = CreateNamedPipeA(
      pipe_name,
      PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE | FILE_FLAG_OVERLAPPED,
      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, 1, 65536, 65536, 0,
      nullptr);
  if (pipe == INVALID_HANDLE_VALUE) {
    return false;
  }
  g_listen_name = pipe_name;
  g_listen_pipe = pipe;
#else
  const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) {
    return false;
  }
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  std::strncpy(addr.sun_path, pipe_name, sizeof(addr.sun_path) - 1);
  (void)::unlink(pipe_name);
  if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
      ::listen(fd, 1) != 0) {
    (void)::close(fd);
    return false;
  }
  g_listen_name = pipe_name;
  g_listen_fd = fd;
#endif
  g_listen_running.store(true);
  g_listen_thread = std::thread(mcpListenWorker);
  return true;
}

void mcpListenStop() {
  if (!g_listen_running.exchange(false) && !g_listen_thread.joinable()) {
    return;
  }
#ifdef _WIN32
  HANDLE pipe = INVALID_HANDLE_VALUE;
  {
    std::lock_guard<std::mutex> lock(g_listen_io_mutex);
    pipe = g_listen_pipe;
    g_listen_pipe = INVALID_HANDLE_VALUE;
  }
  if (pipe != nullptr && pipe != INVALID_HANDLE_VALUE) {
    (void)CancelIoEx(pipe, nullptr);
    (void)DisconnectNamedPipe(pipe);
    (void)CloseHandle(pipe);
  }
#else
  int listen_fd = -1;
  int client_fd = -1;
  {
    std::lock_guard<std::mutex> lock(g_listen_io_mutex);
    listen_fd = g_listen_fd;
    client_fd = g_listen_client_fd;
    g_listen_fd = -1;
    g_listen_client_fd = -1;
  }
  if (client_fd >= 0) {
    (void)::shutdown(client_fd, SHUT_RDWR);
    (void)::close(client_fd);
  }
  if (listen_fd >= 0) {
    (void)::shutdown(listen_fd, SHUT_RDWR);
    (void)::close(listen_fd);
  }
  if (!g_listen_name.empty()) {
    (void)::unlink(g_listen_name.c_str());
  }
#endif
  g_listen_client.store(false);
  if (g_listen_thread.joinable()) {
    g_listen_thread.join();
  }
  std::lock_guard<std::mutex> lock(g_listen_inbox_mutex);
  g_listen_inbox.clear();
}

bool mcpListenTakeMessage(std::string& json) {
  std::lock_guard<std::mutex> lock(g_listen_inbox_mutex);
  if (g_listen_inbox.empty()) {
    return false;
  }
  json = std::move(g_listen_inbox.front());
  g_listen_inbox.erase(g_listen_inbox.begin());
  return true;
}

void mcpListenWriteMessage(const std::string& json) {
  std::lock_guard<std::mutex> lock(g_listen_io_mutex);
  if (!g_listen_client.load()) {
    return;
  }
#ifdef _WIN32
  mcpWriteMessageToHandleOverlapped(g_listen_pipe, json);
#else
  mcpWriteMessageToFd(g_listen_client_fd, json);
#endif
}

int mcpRunAttachStdioTo(const char* pipe_name) {
  if (pipe_name == nullptr || pipe_name[0] == '\0') {
    return 1;
  }
  mcpCaptureStdioHandles();
#ifdef _WIN32
  HANDLE pipe = mcpConnectPipe(pipe_name, 0);
#else
  int pipe = mcpConnectUnix(pipe_name, 0);
#endif
  EditorSessionLaunch session;
  session.ok = true;
  session.adapter = MachineAdapterKind::mcp_attach;
  MachineAdapterHost host;
  while (!mcpStdinClosed()) {
    if (!mcpStdinHasBytes()) {
#ifdef _WIN32
      if (pipe == nullptr || pipe == INVALID_HANDLE_VALUE) {
        pipe = mcpConnectPipe(pipe_name, 0);
      }
#else
      if (pipe < 0) {
        pipe = mcpConnectUnix(pipe_name, 0);
      }
#endif
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      continue;
    }
    std::string message;
    if (!mcpReadMessage(message)) {
      break;
    }
#ifdef _WIN32
    const bool connected = pipe != nullptr && pipe != INVALID_HANDLE_VALUE;
#else
    const bool connected = pipe >= 0;
#endif
    if (!connected) {
      if (mcpMessageIsLocalHandshake(message)) {
        const std::string reply = mcpHandleMessage(message, session, host);
        if (!reply.empty()) {
          mcpWriteMessage(reply);
        }
        continue;
      }
#ifdef _WIN32
      pipe = mcpConnectPipe(pipe_name, 10000);
      if (pipe == nullptr || pipe == INVALID_HANDLE_VALUE) {
#else
      pipe = mcpConnectUnix(pipe_name, 10000);
      if (pipe < 0) {
#endif
        std::string id;
        jsonExtractRawId(message, id);
        mcpWriteMessage(jsonRpcError(
            id, -32000, "Windowed engine_editor is not listening"));
        continue;
      }
    }
#ifdef _WIN32
    mcpWriteMessageToHandle(pipe, message);
    std::string reply;
    if (!mcpReadMessageFromHandle(pipe, reply)) {
      (void)CloseHandle(pipe);
      pipe = INVALID_HANDLE_VALUE;
      std::string id;
      jsonExtractRawId(message, id);
      mcpWriteMessage(jsonRpcError(id, -32000, "MCP listen pipe closed"));
      continue;
    }
#else
    mcpWriteMessageToFd(pipe, message);
    std::string reply;
    if (!mcpReadMessageFromFd(pipe, reply)) {
      (void)::close(pipe);
      pipe = -1;
      std::string id;
      jsonExtractRawId(message, id);
      mcpWriteMessage(jsonRpcError(id, -32000, "MCP listen pipe closed"));
      continue;
    }
#endif
    mcpWriteMessage(reply);
  }
#ifdef _WIN32
  if (pipe != nullptr && pipe != INVALID_HANDLE_VALUE) {
    (void)CloseHandle(pipe);
  }
#else
  if (pipe >= 0) {
    (void)::close(pipe);
  }
#endif
  return 0;
}

int mcpRunAttachStdio() { return mcpRunAttachStdioTo(mcpListenPipeName()); }

}  // namespace Blunder
