#include "runtime/function/slint/slint_preview.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/slint/slint_preview_bind.h"
#include "runtime/function/slint/slint_system.h"

#include <slint-interpreter.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace Blunder {
namespace {

constexpr float k_min_picture = 8.0f;

class PreviewAdapter final : public slint::platform::WindowAdapter {
 public:
  PreviewAdapter()
      : m_renderer(slint::platform::SoftwareRenderer::RepaintBufferType::NewBuffer) {}

  void set_visible(bool visible) override {
    m_visible = visible;
    if (!visible) {
      return;
    }
    const float scale = m_scale > 0.0f ? m_scale : 1.0f;
    window().dispatch_scale_factor_change_event(scale);
    dispatchSize();
  }

  void request_redraw() override { m_needs_redraw = true; }

  void set_size(slint::PhysicalSize size) override {
    if (m_in_resize) {
      m_size = size;
      return;
    }
    if (size.width == m_size.width && size.height == m_size.height) {
      return;
    }
    m_size = size;
    if (m_visible) {
      dispatchSize();
    }
    m_needs_redraw = true;
  }

  slint::PhysicalSize size() override { return m_size; }

  slint::platform::AbstractRenderer& renderer() override { return m_renderer; }

  void resizeLogical(float logical_w, float logical_h, float scale) {
    if (logical_w < 1.0f) {
      logical_w = 1.0f;
    }
    if (logical_h < 1.0f) {
      logical_h = 1.0f;
    }
    if (scale < 0.1f) {
      scale = 1.0f;
    }
    const auto width = static_cast<uint32_t>(std::lround(logical_w * scale));
    const auto height = static_cast<uint32_t>(std::lround(logical_h * scale));
    const bool scale_changed = std::fabs(scale - m_scale) > 0.01f;
    const bool size_changed = width != m_size.width || height != m_size.height;
    if (!scale_changed && !size_changed) {
      return;
    }
    m_scale = scale;
    m_size = slint::PhysicalSize({width == 0 ? 1u : width, height == 0 ? 1u : height});
    m_logical_w = logical_w;
    m_logical_h = logical_h;
    if (m_visible) {
      if (scale_changed) {
        window().dispatch_scale_factor_change_event(m_scale);
      }
      dispatchSize();
    }
    m_needs_redraw = true;
  }

  bool wantsRedraw() const { return m_needs_redraw; }

  void markRedraw() { m_needs_redraw = true; }

  bool hasAnimations() {
    if (!m_visible) {
      return false;
    }
    return window().has_active_animations();
  }

  slint::Image render() {
    m_needs_redraw = false;
    if (m_size.width == 0 || m_size.height == 0) {
      return {};
    }
    slint::SharedPixelBuffer<slint::Rgb8Pixel> buffer(m_size.width, m_size.height);
    m_renderer.render(std::span<slint::Rgb8Pixel>(buffer.begin(),
                                                  static_cast<std::size_t>(buffer.width()) *
                                                      buffer.height()),
                      buffer.width());
    m_has_image = true;
    return slint::Image(std::move(buffer));
  }

  bool hasImage() const { return m_has_image; }

 private:
  void dispatchSize() {
    m_in_resize = true;
    const float scale = m_scale > 0.0f ? m_scale : 1.0f;
    window().dispatch_resize_event(slint::LogicalSize(
        {static_cast<float>(m_size.width) / scale, static_cast<float>(m_size.height) / scale}));
    m_in_resize = false;
  }

  slint::platform::SoftwareRenderer m_renderer;
  slint::PhysicalSize m_size{{64, 64}};
  float m_scale{1.0f};
  float m_logical_w{64.0f};
  float m_logical_h{64.0f};
  bool m_visible{false};
  bool m_needs_redraw{true};
  bool m_in_resize{false};
  bool m_has_image{false};
};

std::string readFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return {};
  }
  std::ostringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

std::string stripComments(std::string_view source) {
  std::string text;
  text.reserve(source.size());
  bool block = false;
  for (std::size_t i = 0; i < source.size(); ++i) {
    const char ch = source[i];
    if (!block && ch == '/' && i + 1 < source.size() && source[i + 1] == '*') {
      block = true;
      ++i;
      continue;
    }
    if (block) {
      if (ch == '*' && i + 1 < source.size() && source[i + 1] == '/') {
        block = false;
        ++i;
        text.push_back(' ');
      }
      continue;
    }
    if (ch == '/' && i + 1 < source.size() && source[i + 1] == '/') {
      while (i < source.size() && source[i] != '\n') {
        ++i;
      }
      text.push_back('\n');
      continue;
    }
    text.push_back(ch);
  }
  return text;
}

std::filesystem::path slintDirectory() {
  return std::filesystem::path(__FILE__).parent_path();
}

struct ListedFile {
  std::string label;
  std::filesystem::path path;
  std::filesystem::file_time_type stamp{};
  bool exports_window{false};
};

using Stamp = std::vector<std::pair<std::string, std::filesystem::file_time_type>>;

Stamp collectStamp(const std::filesystem::path& path) {
  Stamp stamp;
  std::vector<std::filesystem::path> pending;
  pending.push_back(path);
  const std::regex import_re(R"re(from\s+"([^"]+\.slint)")re");
  while (!pending.empty()) {
    const std::filesystem::path current = pending.back();
    pending.pop_back();
    std::error_code ec;
    const std::filesystem::path absolute = std::filesystem::weakly_canonical(current, ec);
    const std::string key = (ec ? current : absolute).generic_string();
    if (std::any_of(stamp.begin(), stamp.end(),
                    [&](const auto& item) { return item.first == key; })) {
      continue;
    }
    const auto write_time = std::filesystem::last_write_time(current, ec);
    if (ec) {
      continue;
    }
    stamp.push_back({key, write_time});
    const std::string text = readFile(current);
    const std::string stripped = stripComments(text);
    for (std::sregex_iterator it(stripped.begin(), stripped.end(), import_re), end;
         it != end; ++it) {
      const std::string relative = (*it)[1].str();
      if (relative.empty()) {
        continue;
      }
      pending.push_back(current.parent_path() / std::filesystem::path(relative));
    }
  }
  std::sort(stamp.begin(), stamp.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
  return stamp;
}

std::string formatDiagnostics(const slint::SharedVector<slint::interpreter::Diagnostic>& diags) {
  std::ostringstream out;
  for (const auto& diagnostic : diags) {
    if (!out.str().empty()) {
      out << '\n';
    }
    switch (diagnostic.level) {
      case slint::interpreter::DiagnosticLevel::Warning:
        out << "warning: ";
        break;
      case slint::interpreter::DiagnosticLevel::Note:
        out << "note: ";
        break;
      default:
        out << "error: ";
        break;
    }
    if (!diagnostic.source_file.empty()) {
      out << std::string(std::string_view(diagnostic.source_file)) << ':' << diagnostic.line
          << ':' << diagnostic.column << ": ";
    }
    out << std::string(std::string_view(diagnostic.message));
  }
  std::string text = out.str();
  constexpr std::size_t k_max = 1800;
  if (text.size() > k_max) {
    text.resize(k_max);
    text.append("\n...");
  }
  return text;
}

template <typename Ui>
void publishUi(Ui& ui, const std::shared_ptr<slint::VectorModel<slint::SharedString>>& files,
               int selected, const slint::Image& image, bool has_image, bool push_image,
               const slint::SharedString& error, const slint::SharedString& status) {
  if (files) {
    ui.set_slint_preview_files(files);
  }
  ui.set_slint_preview_selected_index(selected);
  ui.set_slint_preview_has_image(has_image);
  ui.set_slint_preview_error(error);
  ui.set_slint_preview_status(status);
  if (push_image) {
    ui.set_slint_preview_image(image);
  }
}

}  // namespace

bool slintSourceExportsWindow(std::string_view source) {
  const std::string text = stripComments(source);
  static const std::regex re(
      R"(export\s+component\s+[A-Za-z_][A-Za-z0-9_]*\s+inherits\s+Window\b)");
  return std::regex_search(text, re);
}

struct SlintPreview::Impl {
  std::vector<ListedFile> files;
  int selected{-1};
  int pending_index{-2};
  std::filesystem::path loaded_path;
  std::filesystem::path instance_path;
  PreviewBindCache bind_cache;
  Stamp loaded_stamp;
  bool load_failed{false};
  std::string error;
  std::string status{"Slint Preview"};
  std::optional<slint::ComponentHandle<slint::interpreter::ComponentInstance>> instance;
  PreviewAdapter* adapter{nullptr};
  slint::Image image;
  bool has_image{false};
  bool push_image{false};
  std::uint64_t generation{1};
  std::shared_ptr<slint::VectorModel<slint::SharedString>> labels;
  std::shared_ptr<slint::VectorModel<slint::SharedString>> published_labels;
  int published_selected{-3};
  std::string published_error;
  std::string published_status;
  bool published_has_image{false};
  std::filesystem::file_time_type directory_stamp{};
  bool have_directory_stamp{false};
  std::size_t slint_file_count{0};

  void dropInstance() {
    adapter = nullptr;
    instance_path.clear();
    bind_cache.clear();
    if (instance) {
      try {
        (*instance)->hide();
      } catch (const std::exception& ex) {
        LOG_WARN("[SlintPreview] hide failed: {}", ex.what());
      }
    }
    instance.reset();
  }

  void scan() {
    const std::filesystem::path dir = slintDirectory();
    std::error_code ec;
    const auto dir_stamp = std::filesystem::last_write_time(dir, ec);
    if (ec) {
      return;
    }
    std::vector<std::filesystem::path> paths;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
      if (ec || !entry.is_regular_file()) {
        continue;
      }
      if (entry.path().extension() != ".slint") {
        continue;
      }
      paths.push_back(entry.path());
    }
    if (have_directory_stamp && dir_stamp == directory_stamp && paths.size() == slint_file_count) {
      return;
    }
    std::sort(paths.begin(), paths.end());

    std::vector<ListedFile> next;
    next.reserve(paths.size());
    for (const std::filesystem::path& path : paths) {
      const std::string text = readFile(path);
      if (!slintSourceExportsWindow(text)) {
        continue;
      }
      ListedFile file;
      file.label = path.filename().string();
      file.path = path;
      file.stamp = std::filesystem::last_write_time(path, ec);
      file.exports_window = true;
      next.push_back(std::move(file));
    }
    std::sort(next.begin(), next.end(), [](const ListedFile& a, const ListedFile& b) {
      const bool a_first = a.label == "project_manager.slint";
      const bool b_first = b.label == "project_manager.slint";
      if (a_first != b_first) {
        return a_first;
      }
      return a.label < b.label;
    });
    const std::filesystem::path previous =
        selected >= 0 && selected < static_cast<int>(files.size()) ? files[selected].path
                                                                   : std::filesystem::path{};
    files = std::move(next);
    labels = std::make_shared<slint::VectorModel<slint::SharedString>>();
    for (const ListedFile& file : files) {
      labels->push_back(slint::SharedString(file.label.c_str()));
    }
    selected = -1;
    for (int i = 0; i < static_cast<int>(files.size()); ++i) {
      if (!previous.empty() && files[i].path == previous) {
        selected = i;
        break;
      }
      if (previous.empty() && files[i].label == "project_manager.slint") {
        selected = i;
      }
    }
    if (selected < 0 && !files.empty()) {
      selected = 0;
    }
    directory_stamp = dir_stamp;
    have_directory_stamp = true;
    slint_file_count = paths.size();
    ++generation;
  }

  bool loadSelected(SlintSystem& system, float logical_w, float logical_h, float scale) {
    if (selected < 0 || selected >= static_cast<int>(files.size())) {
      const bool changed = error != "No Window file to preview.";
      error = "No Window file to preview.";
      status = "Slint Preview";
      return changed;
    }
    const ListedFile& file = files[selected];
    if (loaded_path == file.path && !loaded_stamp.empty() && (instance || load_failed)) {
      bool deps_same = true;
      for (const auto& item : loaded_stamp) {
        std::error_code stamp_ec;
        const auto now = std::filesystem::last_write_time(std::filesystem::path(item.first), stamp_ec);
        if (stamp_ec || now != item.second) {
          deps_same = false;
          break;
        }
      }
      if (deps_same) {
        return false;
      }
    }
    const Stamp stamp = collectStamp(file.path);
    slint::interpreter::ComponentCompiler compiler;
    slint::SharedVector<slint::SharedString> includes;
    includes.push_back(slint::SharedString(file.path.parent_path().string().c_str()));
    compiler.set_include_paths(includes);
    compiler.set_style("fluent");
    const std::string path_string = file.path.string();
    std::optional<slint::interpreter::ComponentDefinition> definition;
    try {
      definition = compiler.build_from_path(path_string);
    } catch (const std::exception& ex) {
      error = ex.what();
      loaded_path = file.path;
      loaded_stamp = stamp;
      load_failed = true;
      status = file.label;
      LOG_WARN("[SlintPreview] compile failed: {}", error);
      return true;
    }
    const std::string diagnostics = formatDiagnostics(compiler.diagnostics());
    if (!definition) {
      error = diagnostics.empty() ? "Compile failed." : diagnostics;
      loaded_path = file.path;
      loaded_stamp = stamp;
      load_failed = true;
      status = file.label;
      LOG_WARN("[SlintPreview] {} failed to compile", file.label);
      return true;
    }

    std::unique_ptr<slint::platform::WindowAdapter> slot =
        std::make_unique<PreviewAdapter>();
    PreviewAdapter* raw = static_cast<PreviewAdapter*>(slot.get());
    system.armOffscreenWindowAdapter(slot);
    std::optional<slint::ComponentHandle<slint::interpreter::ComponentInstance>> created;
    try {
      created = definition->create();
      if (created) {
        (*created)->show();
      }
    } catch (const std::exception& ex) {
      system.clearOffscreenWindowAdapter();
      error = ex.what();
      loaded_path = file.path;
      loaded_stamp = stamp;
      load_failed = true;
      status = file.label;
      LOG_WARN("[SlintPreview] instantiate failed: {}", error);
      return true;
    }
    system.clearOffscreenWindowAdapter();
    if (slot || !created) {
      error = "Interpreter did not open the preview surface.";
      loaded_path = file.path;
      loaded_stamp = stamp;
      load_failed = true;
      status = file.label;
      return true;
    }
    dropInstance();
    instance = std::move(created);
    adapter = raw;
    loaded_path = file.path;
    instance_path = file.path;
    loaded_stamp = stamp;
    load_failed = false;
    error.clear();
    status = file.label;
    if (logical_w >= k_min_picture && logical_h >= k_min_picture) {
      raw->resizeLogical(logical_w, logical_h, scale);
    }
    LOG_INFO("[SlintPreview] loaded {}", file.label);
    return true;
  }

  bool renderIfNeeded(float logical_w, float logical_h, float scale) {
    if (!adapter || !instance) {
      return false;
    }
    if (logical_w < k_min_picture || logical_h < k_min_picture) {
      return false;
    }
    adapter->resizeLogical(logical_w, logical_h, scale);
    const bool animate = adapter->hasAnimations();
    if (!adapter->wantsRedraw() && !animate && has_image) {
      return false;
    }
    try {
      image = adapter->render();
      has_image = adapter->hasImage();
      push_image = true;
      ++generation;
      return true;
    } catch (const std::exception& ex) {
      error = ex.what();
      LOG_WARN("[SlintPreview] render failed: {}", ex.what());
      return true;
    }
  }
};

SlintPreview::SlintPreview() : m_impl(std::make_unique<Impl>()) {}

SlintPreview::~SlintPreview() {
  if (m_impl) {
    m_impl->dropInstance();
  }
}

void SlintPreview::selectFile(int index) {
  if (m_impl) {
    m_impl->pending_index = index;
  }
}

bool SlintPreview::tick(SlintSystem& system, MainEditorWindow& ui,
                        const SlintPreviewSurface& surface) {
  Impl& impl = *m_impl;
  const std::uint64_t generation_before = impl.generation;
  impl.push_image = false;
  try {
    impl.scan();
  } catch (const std::exception& ex) {
    impl.error = ex.what();
  }
  if (impl.pending_index >= -1) {
    if (impl.pending_index >= 0 &&
        impl.pending_index < static_cast<int>(impl.files.size()) &&
        impl.pending_index != impl.selected) {
      impl.selected = impl.pending_index;
      impl.loaded_stamp.clear();
    }
    impl.pending_index = -2;
  }
  bool changed = impl.generation != generation_before;
  if (surface.visible) {
    try {
      changed = impl.loadSelected(system, surface.logical_width, surface.logical_height,
                                  surface.scale) ||
                changed;
      if (impl.instance && impl.adapter) {
        const ::BlunderPm::ProjectManagerWindow* projects = nullptr;
        if (system.m_project_manager_component) {
          projects = system.m_project_manager_component->operator->();
        }
        const ::BlunderPlayerHud::PlayerHudWindow* hud = nullptr;
        if (system.m_player_hud_component) {
          hud = system.m_player_hud_component->operator->();
        }
        if (pushOneWayPreview(impl.instance_path, **impl.instance, impl.bind_cache, &ui, projects,
                              hud, system.m_floating_host.firstLivePanel())) {
          impl.adapter->markRedraw();
          changed = true;
        }
      }
      changed = impl.renderIfNeeded(surface.logical_width, surface.logical_height, surface.scale) ||
                changed;
    } catch (const std::exception& ex) {
      impl.error = ex.what();
      changed = true;
    }
  }
  const bool files_changed = impl.published_labels != impl.labels;
  const bool text_changed = impl.published_selected != impl.selected ||
                            impl.published_error != impl.error ||
                            impl.published_status != impl.status ||
                            impl.published_has_image != impl.has_image || impl.push_image;
  if (files_changed || text_changed) {
    const slint::SharedString error(impl.error.c_str());
    const slint::SharedString status(impl.status.c_str());
    publishUi(ui, impl.labels, impl.selected, impl.image, impl.has_image, impl.push_image, error,
              status);
    system.publishSlintPreviewToFloating(impl.labels, impl.selected, impl.image, impl.has_image,
                                         impl.push_image, error, status, impl.generation);
    impl.published_labels = impl.labels;
    impl.published_selected = impl.selected;
    impl.published_error = impl.error;
    impl.published_status = impl.status;
    impl.published_has_image = impl.has_image;
    changed = true;
  }
  impl.push_image = false;
  return changed;
}

}  // namespace Blunder
