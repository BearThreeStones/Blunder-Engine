#pragma once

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
bool slintSourceExportsWindow(std::string_view source);

// Renders the page currently shown. Live C++ properties are pushed into that
// preview only. Plain pixel lengths and library drops edit the open page.
// Editor UI stays source-edited. The running editor window is not rebuilt.
class SlintPreview {
 public:
  SlintPreview();
  ~SlintPreview();

  SlintPreview(const SlintPreview&) = delete;
  SlintPreview& operator=(const SlintPreview&) = delete;

  void selectFile(int index);
  void selectNode(int node);
  // `pointer_x` is the logical window position. "@drag" starts a handle drag and
  // "@end" finishes it; any other text is typed into the field.
  void handleLengthEdit(int slot, std::string_view text, float pointer_x);
  void changeLength(int slot, std::string_view text);
  bool lengthScrubActive() const;
  void updateLengthScrub(float pointer_x);
  void endLengthScrub();
  void dropComponent(std::string_view kind);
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
