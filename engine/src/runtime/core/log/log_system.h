#pragma once

#include "runtime/core/base/core_export.h"
#include "runtime/core/log/console_ring.h"

#include <spdlog/spdlog.h>

#include <cstdint>
#include <string>

namespace Blunder {

class BLUNDER_CORE_API LogSystem final {
 public:
  enum class LogLevel : uint8_t { debug, info, warn, error, fatal };

 public:
  LogSystem();
  ~LogSystem();

  template <typename... TARGS>
  void log(LogLevel level, fmt::format_string<TARGS...> fmt, TARGS&&... args) {
    const std::string text = fmt::format(fmt, std::forward<TARGS>(args)...);
    logFormatted(level, text);
  }

  void logFormatted(LogLevel level, const std::string& text);

 private:
  /// True when an OS console is attached (inherited, or AllocConsole on Win32).
  static bool hasAttachedTerminal();

  std::shared_ptr<spdlog::logger> m_logger;
};

}  // namespace Blunder
