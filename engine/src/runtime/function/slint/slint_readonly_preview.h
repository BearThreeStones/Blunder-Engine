#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <slint.h>

namespace slint::platform {
class WindowAdapter;
}

namespace Blunder {

/// True when `source` exports a component that inherits Window.
bool slintSourceExportsWindow(std::string_view source);

/// While this depth is positive, the active Slint platform must return
/// acquireSlintPreviewWindowAdapter() from create_window_adapter() and must
/// not replace the editor window adapter.
void beginSlintPreviewWindows();
void endSlintPreviewWindows();

/// Empty when preview windows are not armed.
std::unique_ptr<slint::platform::WindowAdapter> acquireSlintPreviewWindowAdapter();

/// Read-only interpreter preview of exported Window `.slint` files.
/// Does not write properties or callbacks into the loaded component.
class SlintReadonlyPreview final {
 public:
  explicit SlintReadonlyPreview(std::string ui_directory);
  ~SlintReadonlyPreview();

  void setViewport(int width, int height);
  void selectRelative(int delta);
  bool canSelectRelative(int delta) const;

  /// Reloads when a `.slint` file in the directory changes. Keeps the last
  /// snapshot when compile fails.
  bool tick();

  const std::vector<std::string>& fileNames() const { return m_files; }
  int selectedIndex() const { return m_index; }
  const std::string& fileName() const;
  const std::string& errorText() const { return m_error; }
  bool hasImage() const { return m_pixels.has_value(); }
  uint32_t imageWidth() const;
  uint32_t imageHeight() const;
  uint64_t imageFingerprint() const;
  slint::Image image() const;

 private:
  bool reloadFileList();
  void recompile();
  bool snapshotIfNeeded();

  std::string m_directory;
  std::vector<std::string> m_files;
  int m_index{0};
  std::string m_stamp;
  std::string m_error;
  std::string m_sent_error;
  int m_sent_index{-1};
  int m_sent_count{-1};
  bool m_force_compile{true};
  bool m_needs_snapshot{false};
  int m_view_w{0};
  int m_view_h{0};
  int m_snap_w{0};
  int m_snap_h{0};

  struct Instance;
  std::unique_ptr<Instance> m_instance;
  std::optional<slint::SharedPixelBuffer<slint::Rgba8Pixel>> m_pixels;
};

}  // namespace Blunder
