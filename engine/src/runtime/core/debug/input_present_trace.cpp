#include "core/debug/input_present_trace.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace Blunder {

bool inputPresentTraceEnabled() {
  static int enabled = -1;
  if (enabled < 0) {
    const char* env = std::getenv("BLUNDER_DEBUG_INPUT_PRESENT");
    enabled = (env != nullptr && env[0] != '\0' && env[0] != '0') ? 1 : 0;
  }
  return enabled == 1;
}

void traceInputPresent(const char* kind, const char* data_json) {
  if (!inputPresentTraceEnabled() || kind == nullptr) {
    return;
  }
  static FILE* file = nullptr;
  static bool opened = false;
  if (!opened) {
    opened = true;
    const char* path = std::getenv("BLUNDER_DEBUG_INPUT_PRESENT_PATH");
    if (path == nullptr || path[0] == '\0') {
      path = "input-present-trace.jsonl";
    }
    file = std::fopen(path, "ab");
  }
  if (file == nullptr) {
    return;
  }
  const auto now_ms =
      std::chrono::duration<double, std::milli>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count();
  std::fprintf(file, "{\"tMs\":%.3f,\"kind\":\"%s\",\"data\":%s}\n", now_ms, kind,
               data_json != nullptr ? data_json : "{}");
  std::fflush(file);
}

}  // namespace Blunder
