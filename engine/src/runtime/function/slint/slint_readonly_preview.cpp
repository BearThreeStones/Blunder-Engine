#include "runtime/function/slint/slint_readonly_preview.h"

#include <slint-platform.h>

#if defined(SLINT_FEATURE_INTERPRETER)
#include <slint-interpreter.h>
#endif

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Blunder {
namespace {

constexpr int k_min_snapshot_px = 8;
constexpr int k_max_snapshot_px = 4096;

class PreviewWindowAdapter final : public slint::platform::WindowAdapter {
 public:
  PreviewWindowAdapter()
      : m_renderer(slint::platform::SoftwareRenderer::RepaintBufferType::NewBuffer) {}

  ~PreviewWindowAdapter() override {
    if (g_last == this) {
      g_last = nullptr;
    }
  }

  slint::platform::AbstractRenderer& renderer() override { return m_renderer; }

  slint::PhysicalSize size() override { return m_physical; }

  void set_visible(bool) override {}

  void request_redraw() override {}

  void resize(float width, float height) {
    const auto w = static_cast<uint32_t>(std::max(1.0f, width));
    const auto h = static_cast<uint32_t>(std::max(1.0f, height));
    m_physical = slint::PhysicalSize({w, h});
    auto& window = const_cast<slint::Window&>(this->window());
    window.dispatch_resize_event(slint::LogicalSize({width, height}));
  }

  std::optional<slint::SharedPixelBuffer<slint::Rgba8Pixel>> snapshot() {
    slint::platform::update_timers_and_animations();
    return window().take_snapshot();
  }

  static PreviewWindowAdapter* last() { return g_last; }

  static void remember(PreviewWindowAdapter* adapter) { g_last = adapter; }

 private:
  static PreviewWindowAdapter* g_last;
  slint::platform::SoftwareRenderer m_renderer;
  slint::PhysicalSize m_physical{{1, 1}};
};

PreviewWindowAdapter* PreviewWindowAdapter::g_last = nullptr;

int g_preview_depth = 0;

std::string fromShared(const slint::SharedString& value) {
  const char* data = value.data();
  return data != nullptr ? std::string(data) : std::string();
}

bool lineExportsWindow(std::string_view line) {
  const auto comment = line.find("//");
  const auto exported = line.find("export");
  if (exported == std::string_view::npos) {
    return false;
  }
  if (comment != std::string_view::npos && comment < exported) {
    return false;
  }
  const auto component = line.find("component", exported);
  const auto inherits = line.find("inherits", component == std::string_view::npos ? exported : component);
  if (component == std::string_view::npos || inherits == std::string_view::npos) {
    return false;
  }
  const auto window = line.find("Window", inherits);
  if (window == std::string_view::npos) {
    return false;
  }
  const auto after = window + 6;
  if (after < line.size()) {
    const char next = line[after];
    if ((next >= 'A' && next <= 'Z') || (next >= 'a' && next <= 'z') ||
        (next >= '0' && next <= '9') || next == '_') {
      return false;
    }
  }
  return true;
}

}  // namespace

bool slintSourceExportsWindow(std::string_view source) {
  std::size_t line_start = 0;
  while (line_start <= source.size()) {
    const auto line_end = source.find('\n', line_start);
    const auto count = line_end == std::string_view::npos ? source.size() - line_start
                                                          : line_end - line_start;
    if (lineExportsWindow(source.substr(line_start, count))) {
      return true;
    }
    if (line_end == std::string_view::npos) {
      break;
    }
    line_start = line_end + 1;
  }
  return false;
}

void beginSlintPreviewWindows() { ++g_preview_depth; }

void endSlintPreviewWindows() {
  if (g_preview_depth > 0) {
    --g_preview_depth;
  }
}

std::unique_ptr<slint::platform::WindowAdapter> acquireSlintPreviewWindowAdapter() {
  if (g_preview_depth <= 0) {
    return nullptr;
  }
  auto adapter = std::make_unique<PreviewWindowAdapter>();
  PreviewWindowAdapter::remember(adapter.get());
  return adapter;
}

struct PreviewArm {
  PreviewArm() { beginSlintPreviewWindows(); }
  ~PreviewArm() { endSlintPreviewWindows(); }
};

struct SlintReadonlyPreview::Instance {
#if defined(SLINT_FEATURE_INTERPRETER)
  explicit Instance(slint::ComponentHandle<slint::interpreter::ComponentInstance> created)
      : handle(std::move(created)) {}

  slint::ComponentHandle<slint::interpreter::ComponentInstance> handle;
  PreviewWindowAdapter* adapter{nullptr};
#endif
};

SlintReadonlyPreview::~SlintReadonlyPreview() = default;

SlintReadonlyPreview::SlintReadonlyPreview(std::string ui_directory)
    : m_directory(std::move(ui_directory)) {}

void SlintReadonlyPreview::setViewport(int width, int height) {
  m_view_w = std::clamp(width, 0, k_max_snapshot_px);
  m_view_h = std::clamp(height, 0, k_max_snapshot_px);
}

bool SlintReadonlyPreview::canSelectRelative(int delta) const {
  if (m_files.empty() || delta == 0) {
    return false;
  }
  const int next = m_index + delta;
  return next >= 0 && next < static_cast<int>(m_files.size());
}

void SlintReadonlyPreview::selectRelative(int delta) {
  if (!canSelectRelative(delta)) {
    return;
  }
  m_index += delta;
  m_force_compile = true;
}

const std::string& SlintReadonlyPreview::fileName() const {
  static const std::string k_empty;
  if (m_index < 0 || m_index >= static_cast<int>(m_files.size())) {
    return k_empty;
  }
  return m_files[static_cast<std::size_t>(m_index)];
}

uint32_t SlintReadonlyPreview::imageWidth() const {
  return m_pixels ? m_pixels->width() : 0;
}

uint32_t SlintReadonlyPreview::imageHeight() const {
  return m_pixels ? m_pixels->height() : 0;
}

uint64_t SlintReadonlyPreview::imageFingerprint() const {
  if (!m_pixels || m_pixels->width() == 0 || m_pixels->height() == 0) {
    return 0;
  }
  uint64_t hash = m_pixels->width();
  hash = hash * 1315423911ull + m_pixels->height();
  const slint::Rgba8Pixel* pixels = m_pixels->begin();
  const std::size_t count = std::min<std::size_t>(
      64, static_cast<std::size_t>(m_pixels->width()) * m_pixels->height());
  for (std::size_t i = 0; i < count; ++i) {
    hash = hash * 131ull + pixels[i].r + static_cast<uint64_t>(pixels[i].g) * 3ull +
           static_cast<uint64_t>(pixels[i].b) * 7ull +
           static_cast<uint64_t>(pixels[i].a) * 11ull;
  }
  return hash;
}

slint::Image SlintReadonlyPreview::image() const {
  if (!m_pixels) {
    return slint::Image(slint::SharedPixelBuffer<slint::Rgba8Pixel>(1, 1));
  }
  return slint::Image(*m_pixels);
}

bool SlintReadonlyPreview::reloadFileList() {
  namespace fs = std::filesystem;
  std::vector<std::string> found;
  const fs::path directory(m_directory);
  std::error_code error;
  if (!fs::is_directory(directory, error)) {
    m_error = m_directory.empty() ? "Slint UI directory is not configured."
                                  : "Slint UI directory is missing.";
    m_files.clear();
    m_index = 0;
    return false;
  }
  for (const fs::directory_entry& entry : fs::directory_iterator(directory, error)) {
    if (error || !entry.is_regular_file()) {
      continue;
    }
    if (entry.path().extension() != ".slint") {
      continue;
    }
    std::ifstream input(entry.path(), std::ios::binary);
    if (!input) {
      continue;
    }
    std::string source((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (!slintSourceExportsWindow(source)) {
      continue;
    }
    found.push_back(entry.path().filename().string());
  }
  std::sort(found.begin(), found.end());
  const auto preferred = std::find(found.begin(), found.end(), "project_manager.slint");
  if (preferred != found.end() && preferred != found.begin()) {
    std::rotate(found.begin(), preferred, preferred + 1);
  }

  const std::string previous = fileName();
  m_files = std::move(found);
  m_index = 0;
  if (!previous.empty()) {
    const auto it = std::find(m_files.begin(), m_files.end(), previous);
    if (it != m_files.end()) {
      m_index = static_cast<int>(std::distance(m_files.begin(), it));
    }
  }
  if (m_files.empty()) {
    m_error = "No exported Window .slint files.";
    return false;
  }
  return true;
}

void SlintReadonlyPreview::recompile() {
#if !defined(SLINT_FEATURE_INTERPRETER)
  m_error = "This build has no Slint interpreter.";
  m_needs_snapshot = false;
  return;
#else
  if (m_index < 0 || m_index >= static_cast<int>(m_files.size())) {
    m_error = "No exported Window .slint files.";
    return;
  }
  const std::filesystem::path path =
      std::filesystem::path(m_directory) / m_files[static_cast<std::size_t>(m_index)];
  try {
    slint::interpreter::ComponentCompiler compiler;
    const std::optional<slint::interpreter::ComponentDefinition> definition =
        compiler.build_from_path(path.string());
    if (!definition) {
      std::string text;
      int lines = 0;
      for (const slint::interpreter::Diagnostic& diagnostic : compiler.diagnostics()) {
        if (diagnostic.level == slint::interpreter::DiagnosticLevel::Note) {
          continue;
        }
        if (lines >= 8 || text.size() > 1200) {
          text += "\n...";
          break;
        }
        if (!text.empty()) {
          text += "\n";
        }
        const std::string file = fromShared(diagnostic.source_file);
        text += file.empty() ? path.filename().string()
                             : std::filesystem::path(file).filename().string();
        text += ":";
        text += std::to_string(diagnostic.line);
        text += ":";
        text += std::to_string(diagnostic.column);
        text += ": ";
        text += fromShared(diagnostic.message);
        ++lines;
      }
      m_error = text.empty() ? "Compile failed." : text;
      // Last good instance and pixels stay.
      return;
    }

    PreviewWindowAdapter::remember(nullptr);
    std::optional<slint::ComponentHandle<slint::interpreter::ComponentInstance>> created;
    {
      const PreviewArm arm;
      created = definition->create();
    }
    PreviewWindowAdapter* adapter = PreviewWindowAdapter::last();
    if (!created || adapter == nullptr) {
      m_error = "Preview window was not created.";
      return;
    }
    // No set_property / set_callback: the preview shows the file's defaults.
    auto next = std::make_unique<Instance>(std::move(*created));
    next->adapter = adapter;
    m_instance = std::move(next);
    m_error.clear();
    m_needs_snapshot = true;
  } catch (const std::exception& ex) {
    m_error = ex.what();
  }
#endif
}

bool SlintReadonlyPreview::snapshotIfNeeded() {
#if !defined(SLINT_FEATURE_INTERPRETER)
  (void)k_min_snapshot_px;
  return false;
#else
  if (!m_instance || m_instance->adapter == nullptr) {
    return false;
  }
  if (!m_needs_snapshot && m_view_w == m_snap_w && m_view_h == m_snap_h) {
    return false;
  }
  if (m_view_w < k_min_snapshot_px || m_view_h < k_min_snapshot_px) {
    return false;
  }
  PreviewWindowAdapter* adapter = m_instance->adapter;
  adapter->resize(static_cast<float>(m_view_w), static_cast<float>(m_view_h));
  const auto shot = adapter->snapshot();
  m_needs_snapshot = false;
  if (!shot || shot->width() == 0 || shot->height() == 0) {
    if (!m_pixels) {
      m_error = m_error.empty() ? "Snapshot failed." : m_error;
    }
    return false;
  }
  m_pixels = *shot;
  m_snap_w = m_view_w;
  m_snap_h = m_view_h;
  return true;
#endif
}

bool SlintReadonlyPreview::tick() {
  namespace fs = std::filesystem;
  std::string stamp;
  std::error_code error;
  const fs::path directory(m_directory);
  if (fs::is_directory(directory, error)) {
    std::vector<fs::path> files;
    for (const fs::directory_entry& entry : fs::directory_iterator(directory, error)) {
      if (error || !entry.is_regular_file() || entry.path().extension() != ".slint") {
        continue;
      }
      files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    for (const fs::path& path : files) {
      const auto mtime = fs::last_write_time(path, error);
      stamp += path.filename().string();
      stamp.push_back(':');
      if (!error) {
        stamp += std::to_string(mtime.time_since_epoch().count());
      }
      stamp.push_back(';');
    }
  }

  const bool stamp_changed = stamp != m_stamp;
  if (stamp_changed) {
    m_stamp = std::move(stamp);
    reloadFileList();
  }
  if (m_force_compile || stamp_changed) {
    m_force_compile = false;
    if (m_files.empty()) {
      reloadFileList();
    }
    if (!m_files.empty()) {
      recompile();
    }
  }
  const bool snapped = snapshotIfNeeded();
  const bool changed = snapped || m_error != m_sent_error || m_sent_index != m_index ||
                       m_sent_count != static_cast<int>(m_files.size());
  m_sent_error = m_error;
  m_sent_index = m_index;
  m_sent_count = static_cast<int>(m_files.size());
  return changed;
}

}  // namespace Blunder
