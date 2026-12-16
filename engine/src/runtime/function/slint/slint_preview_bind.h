#pragma once

#include <slint-interpreter.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

class MainEditorWindow;
class FloatingPanelWindow;

namespace BlunderPm {
class ProjectManagerWindow;
}

namespace BlunderPlayerHud {
class PlayerHudWindow;
}

namespace Blunder {

// Remembers the last value pushed into the interpreter. A missing property or a
// rejected type is ignored. Nothing here reads the preview or writes the live window.
class PreviewBindCache {
 public:
  void clear();
  void setBoundFile(std::string file);
  const std::string& boundFile() const;

  bool setNumber(slint::interpreter::ComponentInstance& preview, std::string_view name,
                 double value);
  bool setBool(slint::interpreter::ComponentInstance& preview, std::string_view name, bool value);
  bool setString(slint::interpreter::ComponentInstance& preview, std::string_view name,
                 const slint::SharedString& value);
  bool setImage(slint::interpreter::ComponentInstance& preview, std::string_view name,
                const slint::Image& value);
  bool modelStale(std::string_view name, std::uint64_t hash) const;
  bool setModel(slint::interpreter::ComponentInstance& preview, std::string_view name,
                std::uint64_t hash, const slint::interpreter::Value& model);

 private:
  enum class Kind { empty, missing, number, boolean, text, image, model };

  struct Slot {
    Kind kind{Kind::empty};
    double number{0.0};
    bool boolean{false};
    std::string text;
    slint::Image image;
    std::uint64_t hash{0};
  };

  std::unordered_map<std::string, Slot> slots_;
  std::string bound_file_;
};

// Pushes the live C++ properties of the Window file currently shown.
// Any other file, or a file with no live component, is left untouched.
bool pushOneWayPreview(const std::filesystem::path& instance_path,
                       slint::interpreter::ComponentInstance& preview, PreviewBindCache& cache,
                       const MainEditorWindow* editor,
                       const ::BlunderPm::ProjectManagerWindow* projects,
                       const ::BlunderPlayerHud::PlayerHudWindow* hud,
                       const FloatingPanelWindow* floating);

}  // namespace Blunder
