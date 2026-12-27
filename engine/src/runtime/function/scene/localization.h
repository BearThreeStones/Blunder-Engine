#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>

#include "EASTL/string.h"
#include "EASTL/unordered_map.h"

namespace Blunder {

/// Runtime localization string table for the DogWalk Slint game shell and
/// gameplay subtitles. Defaults to English (`en`) and falls back to `en` then
/// the raw key so missing keys never render blank or crash.
class BLUNDER_CORE_API Localization final {
 public:
  static Localization& instance();

  Localization();

  void reset();
  void setLocale(const char* locale);
  const eastl::string& locale() const { return m_locale; }

  void setEntry(const char* locale, const char* key, const char* value);
  bool loadTableFromText(const char* locale, const char* text);
  bool loadTableFile(const char* locale, const char* path);

  /// Look up a localized string for the active locale, falling back to `en`
  /// and finally returning `key` itself when no entry exists.
  const char* tr(const char* key) const;
  bool hasKey(const char* key, const char* locale = nullptr) const;
  size_t entryCount(const char* locale = nullptr) const;

 private:
  void registerDefaultEnglishTable();

  eastl::string m_locale{"en"};
  eastl::unordered_map<eastl::string,
                       eastl::unordered_map<eastl::string, eastl::string>>
      m_tables;
};

inline const char* tr(const char* key) {
  return Localization::instance().tr(key);
}

}  // namespace Blunder
