#pragma once

#include "runtime/core/base/core_export.h"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace slint {
struct Image;
}

namespace Blunder {

/// Dynamic project-authored Slint HUD loaded at runtime via
/// `<slint-interpreter.h>` when `project.blunder` configures
/// `ui_theme.hud_slint_path`. Empty or invalid files leave `isLoaded()` false
/// so Player falls back to the built-in `PlayerHudWindow`.
class BLUNDER_CORE_API SlintDynamicHud {
 public:
  struct CallbackEvent {
    std::string name;
    std::string arg;
  };

  SlintDynamicHud();
  ~SlintDynamicHud();

  SlintDynamicHud(const SlintDynamicHud&) = delete;
  SlintDynamicHud& operator=(const SlintDynamicHud&) = delete;

  static SlintDynamicHud* activeInstance();
  static void setActiveInstance(SlintDynamicHud* instance);

  bool loadFromProject(const std::filesystem::path& project_root,
                       std::string_view hud_slint_rel_path,
                       std::string_view font_file_rel_path = {},
                       bool show_window = false,
                       std::string* out_error = nullptr);
  void unload();

  bool isLoaded() const;
  const std::string& lastError() const;
  bool hasProperty(std::string_view name) const;

  bool setViewportImage(const slint::Image& image, bool ready);

  bool setBool(std::string_view name, bool value);
  bool getBool(std::string_view name, bool& out_value) const;
  bool setInt(std::string_view name, int value);
  bool getInt(std::string_view name, int& out_value) const;
  bool setFloat(std::string_view name, float value);
  bool getFloat(std::string_view name, float& out_value) const;
  bool setString(std::string_view name, std::string_view value);
  bool getString(std::string_view name, std::string& out_value) const;
  bool setImageFromContentPath(std::string_view name,
                               std::string_view content_rel_path);

  bool pollCallback(CallbackEvent& out_event);
  bool invokeCallback(std::string_view name, std::string_view arg = {});

 private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

}  // namespace Blunder
