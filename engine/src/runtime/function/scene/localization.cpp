#include "runtime/function/scene/localization.h"

#include <fstream>
#include <sstream>
#include <string>

namespace Blunder {
namespace {

eastl::string trimWhitespace(const eastl::string& input) {
  size_t start = 0;
  while (start < input.size() &&
         (input[start] == ' ' || input[start] == '\t' || input[start] == '\r' ||
          input[start] == '\n')) {
    ++start;
  }
  size_t end = input.size();
  while (end > start &&
         (input[end - 1] == ' ' || input[end - 1] == '\t' ||
          input[end - 1] == '\r' || input[end - 1] == '\n')) {
    --end;
  }
  return input.substr(start, end - start);
}

}  // namespace

Localization& Localization::instance() {
  static Localization loc;
  return loc;
}

Localization::Localization() { registerDefaultEnglishTable(); }

void Localization::reset() {
  m_tables.clear();
  m_locale = "en";
  registerDefaultEnglishTable();
}

void Localization::setLocale(const char* locale) {
  if (locale == nullptr || locale[0] == '\0') {
    m_locale = "en";
    return;
  }
  m_locale = locale;
}

void Localization::setEntry(const char* locale, const char* key,
                            const char* value) {
  if (locale == nullptr || locale[0] == '\0' || key == nullptr ||
      key[0] == '\0') {
    return;
  }
  m_tables[eastl::string(locale)][eastl::string(key)] =
      value != nullptr ? eastl::string(value) : eastl::string();
}

bool Localization::loadTableFromText(const char* locale, const char* text) {
  if (locale == nullptr || locale[0] == '\0' || text == nullptr) {
    return false;
  }
  const eastl::string body(text);
  size_t pos = 0;
  bool loaded_any = false;
  while (pos < body.size()) {
    size_t end = body.find('\n', pos);
    if (end == eastl::string::npos) {
      end = body.size();
    }
    eastl::string line = trimWhitespace(body.substr(pos, end - pos));
    pos = end + 1;
    if (line.empty() || line[0] == '#' || line[0] == ';') {
      continue;
    }
    size_t sep = line.find('=');
    if (sep == eastl::string::npos) {
      sep = line.find('\t');
    }
    if (sep == eastl::string::npos || sep == 0) {
      continue;
    }
    const eastl::string key = trimWhitespace(line.substr(0, sep));
    const eastl::string value = trimWhitespace(line.substr(sep + 1));
    if (!key.empty()) {
      m_tables[eastl::string(locale)][key] = value;
      loaded_any = true;
    }
  }
  return loaded_any;
}

bool Localization::loadTableFile(const char* locale, const char* path) {
  if (locale == nullptr || locale[0] == '\0' || path == nullptr ||
      path[0] == '\0') {
    return false;
  }
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return false;
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  const std::string content = ss.str();
  return loadTableFromText(locale, content.c_str());
}

const char* Localization::tr(const char* key) const {
  if (key == nullptr) {
    return "";
  }
  const eastl::string k(key);
  const auto active_it = m_tables.find(m_locale);
  if (active_it != m_tables.end()) {
    const auto entry_it = active_it->second.find(k);
    if (entry_it != active_it->second.end()) {
      return entry_it->second.c_str();
    }
  }
  if (m_locale != "en") {
    const auto en_it = m_tables.find(eastl::string("en"));
    if (en_it != m_tables.end()) {
      const auto entry_it = en_it->second.find(k);
      if (entry_it != en_it->second.end()) {
        return entry_it->second.c_str();
      }
    }
  }
  return key;
}

bool Localization::hasKey(const char* key, const char* locale) const {
  if (key == nullptr || key[0] == '\0') {
    return false;
  }
  const eastl::string loc =
      (locale != nullptr && locale[0] != '\0') ? eastl::string(locale) : m_locale;
  const auto it = m_tables.find(loc);
  if (it == m_tables.end()) {
    return false;
  }
  return it->second.find(eastl::string(key)) != it->second.end();
}

size_t Localization::entryCount(const char* locale) const {
  const eastl::string loc =
      (locale != nullptr && locale[0] != '\0') ? eastl::string(locale) : m_locale;
  const auto it = m_tables.find(loc);
  return it != m_tables.end() ? it->second.size() : 0u;
}

void Localization::registerDefaultEnglishTable() {
  auto& en = m_tables[eastl::string("en")];
  // Start menu
  en["ui.title"] = "Dog Walk";
  en["ui.new_game"] = "New Game";
  en["ui.continue"] = "Continue";
  en["ui.settings"] = "Settings";
  en["ui.quit"] = "Quit";

  // Pause tree
  en["ui.paused"] = "Paused.";
  en["ui.resume"] = "Resume";
  en["ui.save"] = "Save Game";
  en["ui.load"] = "Load Game";
  en["ui.quit_to_menu"] = "Main Menu";
  en["ui.save_and_quit"] = "Save & Quit";

  // Settings page
  en["ui.window_mode"] = "Window";
  en["ui.resolution"] = "Resolution";
  en["ui.auto_save"] = "Auto-Save";
  en["ui.dof"] = "Depth of Field";
  en["ui.vol_master"] = "Master";
  en["ui.vol_music"] = "Music";
  en["ui.vol_ambience"] = "Ambience";
  en["ui.vol_sfx"] = "SFX";
  en["ui.vol_ui"] = "UI";
  en["ui.apply"] = "Apply";
  en["ui.back"] = "Back";
  en["ui.reset"] = "Reset";
  en["ui.on"] = "On";
  en["ui.off"] = "Off";
  en["ui.window_windowed"] = "Windowed";
  en["ui.window_borderless"] = "Borderless";
  en["ui.window_fullscreen"] = "Fullscreen";

  // Gameplay & shell subtitles
  en["sub.lets_walk"] = "Let's walk.";
  en["sub.welcome_back"] = "Welcome back.";
  en["sub.game_saved"] = "Game saved.";
  en["sub.game_loaded"] = "Save loaded.";
  en["sub.settings_saved"] = "Settings saved.";
  en["sub.item_branch"] = "Found a sturdy branch!";
  en["sub.item_tennis_ball"] = "Found a tennis ball!";
  en["sub.item_shovel"] = "Found a snow shovel!";
  en["sub.item_traffic_cone"] = "Found a traffic cone!";
  en["sub.snowman_piece"] = "Added a piece to the snowman.";
  en["sub.gate_opened"] = "The fence gate swung open.";
  en["sub.the_end"] = "The snowman is complete. The end.";
}

}  // namespace Blunder
