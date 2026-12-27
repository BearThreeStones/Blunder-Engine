#pragma once

#include "../base/core_export.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace Blunder {

/// NDJSON present/pointer trace. Enabled with BLUNDER_DEBUG_INPUT_PRESENT=1.
/// Optional path: BLUNDER_DEBUG_INPUT_PRESENT_PATH.
BLUNDER_CORE_API bool inputPresentTraceEnabled();

BLUNDER_CORE_API void traceInputPresent(const char* kind, const char* data_json);

/// Per-phase wall-clock split of one function body. `mark()` records the time
/// since the previous mark; the destructor emits a single record so every
/// early-return path is covered.
class InputPresentPhaseTrace {
 public:
  explicit InputPresentPhaseTrace(const char* kind)
      : m_kind(kind),
        m_enabled(inputPresentTraceEnabled()),
        m_t0(std::chrono::steady_clock::now()),
        m_last(m_t0) {
    m_buf[0] = '{';
    m_buf[1] = '\0';
    m_len = 1;
  }

  ~InputPresentPhaseTrace() {
    if (!m_enabled) {
      return;
    }
    const double total_ms = std::chrono::duration<double, std::milli>(
                                std::chrono::steady_clock::now() - m_t0)
                                .count();
    append("%s\"totalMs\":%.2f}", m_len > 1 ? "," : "", total_ms);
    traceInputPresent(m_kind, m_buf);
  }

  void mark(const char* name) {
    if (!m_enabled) {
      return;
    }
    const auto now = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(now - m_last).count();
    m_last = now;
    append("%s\"%s\":%.2f", m_len > 1 ? "," : "", name, ms);
  }

  void flag(const char* name, int value) {
    if (!m_enabled) {
      return;
    }
    append("%s\"%s\":%d", m_len > 1 ? "," : "", name, value);
  }

  void set(const char* name, double value) {
    if (!m_enabled) {
      return;
    }
    append("%s\"%s\":%.2f", m_len > 1 ? "," : "", name, value);
  }

  void setStr(const char* name, const char* value) {
    if (!m_enabled) {
      return;
    }
    append("%s\"%s\":\"%s\"", m_len > 1 ? "," : "", name,
           value != nullptr ? value : "");
  }

 private:
  template <typename... Args>
  void append(const char* fmt, Args... args) {
    if (m_len >= static_cast<int>(sizeof(m_buf)) - 1) {
      return;
    }
    const int written = std::snprintf(m_buf + m_len, sizeof(m_buf) - m_len, fmt,
                                      args...);
    if (written > 0) {
      m_len += written;
      if (m_len > static_cast<int>(sizeof(m_buf)) - 1) {
        m_len = static_cast<int>(sizeof(m_buf)) - 1;
      }
    }
  }

  const char* m_kind;
  bool m_enabled;
  std::chrono::steady_clock::time_point m_t0;
  std::chrono::steady_clock::time_point m_last;
  char m_buf[8192];
  int m_len;
};

}  // namespace Blunder
