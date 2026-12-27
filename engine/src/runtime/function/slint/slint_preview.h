#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

class MainEditorWindow;

namespace slint {
class Image;
class SharedString;
template <typename ModelData>
class Model;
}

namespace Blunder {

class SlintSystem;

// 200px column + 1px rule + 220px inspector + 1px rule.
inline constexpr float k_slint_preview_list_width = 422.0f;
// DockChromeMetrics.bar-height. Native float content sits under that bar.
inline constexpr float k_slint_preview_float_chrome = 32.0f;

// Logical size of the picture area inside the dock (list column already removed).
struct SlintPreviewSurface {
  bool visible{false};
  float logical_width{0.0f};
  float logical_height{0.0f};
  float scale{1.0f};
};

// True when `source` exports a component that inherits Window.
BLUNDER_CORE_API bool slintSourceExportsWindow(std::string_view source);

// Renders the .slint file currently shown. Live C++ properties are pushed into that
// preview only. The designer inspector edits only the selected control, writes back
// to that control's .slint file, and runs the binding generator. The live window is
// never patched.
class BLUNDER_CORE_API SlintPreview {
 public:
  SlintPreview();
  ~SlintPreview();

  SlintPreview(const SlintPreview&) = delete;
  SlintPreview& operator=(const SlintPreview&) = delete;

  void selectFile(int index);
  void selectNode(int node);
  void clickCanvas(float x, float y);
  // `pointer_x` is the logical window position. "@drag" starts a handle drag and
  // "@end" finishes it; any other text is typed into the field.
  void handleLengthEdit(int slot, std::string_view text, float pointer_x);
  void changeLength(int slot, std::string_view text);
  bool lengthScrubActive() const;
  void updateLengthScrub(float pointer_x);
  void endLengthScrub();
  void dropComponent(std::string_view kind);
  void commitControlName(std::string_view name);
  void commitControlType(std::string_view type);
  void selectPropertyIndex(int index);
  void togglePropertyDirection(bool is_in_out);
  void commitPropertyDefault(std::string_view value);
  void commitLayoutField(std::string_view field, std::string_view text);
  void commitControlText(std::string_view text);
  void addProperty(std::string_view name, std::string_view type, bool is_in_out,
                   std::string_view default_value);
  void newPage();
  void save();
  void discard();
  // Returns true when the editor window should redraw the published picture.
  bool tick(SlintSystem& system, MainEditorWindow& ui, const SlintPreviewSurface& surface);

 private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

}  // namespace Blunder
