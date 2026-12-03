#pragma once

#include <cstdint>
#include <memory>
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

// 200px file list + 1px hairline in slint_preview_panel.slint.
inline constexpr float k_slint_preview_list_width = 201.0f;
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
bool slintSourceExportsWindow(std::string_view source);

// Renders the Window .slint file currently shown. Live C++ properties are
// pushed into that preview only. Other files keep interpreter defaults.
// Callbacks stay unset, and preview edits are not written back.
class SlintPreview {
 public:
  SlintPreview();
  ~SlintPreview();

  SlintPreview(const SlintPreview&) = delete;
  SlintPreview& operator=(const SlintPreview&) = delete;

  void selectFile(int index);
  // Returns true when the editor window should redraw the published picture.
  bool tick(SlintSystem& system, MainEditorWindow& ui, const SlintPreviewSurface& surface);

 private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

}  // namespace Blunder
