#include "runtime/function/slint/slint_preview.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/slint/generated/slint_designer_inspector_panel_viewmodel.gen.h"
#include "runtime/function/slint/slint_binding_generator.h"
#include "runtime/function/slint/slint_designer.h"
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

bool writeFile(const std::filesystem::path& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    return false;
  }
  out.write(text.data(), static_cast<std::streamsize>(text.size()));
  return static_cast<bool>(out);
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

std::string preparePreviewSource(std::string source, float logical_w, float logical_h) {
  std::string placed = placeDesignSource(source, logical_w, logical_h);
  if (slintSourceExportsWindow(placed)) {
    std::string kept;
    std::istringstream lines(placed);
    std::string line;
    static const std::regex reexport(R"(^[ \t]*export[ \t]*\{[^}]*\}[ \t]*$)");
    while (std::getline(lines, line)) {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (std::regex_match(line, reexport)) {
        kept.push_back('\n');
        continue;
      }
      kept += line;
      kept.push_back('\n');
    }
    return kept;
  }
  const DesignDocument doc = parseDesignDocument(placed);
  if (!doc.ok || doc.nodes.empty()) {
    return placed;
  }
  const std::string comp = doc.nodes[0].kind;
  placed = std::regex_replace(placed, std::regex(R"(\bexport\s+component\b)"), "component");
  if (!placed.empty() && placed.back() != '\n') {
    placed.push_back('\n');
  }
  placed += "export component DesignerPreviewHost inherits Window {\n    ";
  placed += comp;
  placed += " { width: 100%; height: 100%; }\n}\n";
  return placed;
}

std::filesystem::path slintDirectory() {
  return std::filesystem::path(__FILE__).parent_path();
}

std::filesystem::path pageDirectory() { return slintDirectory() / "pages"; }

std::filesystem::path allocatePagePath() {
  const std::filesystem::path dir = pageDirectory();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const std::filesystem::path first = dir / "page.slint";
  if (!std::filesystem::exists(first, ec)) {
    return first;
  }
  for (int index = 2; index < 1000; ++index) {
    const std::filesystem::path candidate =
        dir / ("page-" + std::to_string(index) + ".slint");
    if (!std::filesystem::exists(candidate, ec)) {
      return candidate;
    }
  }
  return dir / "page-1000.slint";
}

struct ListedFile {
  std::string label;
  std::filesystem::path path;
  std::filesystem::file_time_type stamp{};
  bool exports_window{false};
  bool unsaved{false};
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
               const slint::SharedString& error, const slint::SharedString& status,
               const std::shared_ptr<slint::VectorModel<SlintDesignRow>>& hierarchy, int node,
               const slint::SharedString& node_label,
               const std::shared_ptr<slint::VectorModel<SlintLengthRow>>& lengths,
               const std::shared_ptr<slint::VectorModel<slint::SharedString>>& library, bool dirty,
               bool switch_ask) {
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
  if (hierarchy) {
    ui.set_slint_preview_hierarchy(hierarchy);
  }
  ui.set_slint_preview_node(node);
  ui.set_slint_preview_node_label(node_label);
  if (lengths) {
    ui.set_slint_preview_lengths(lengths);
  }
  if (library) {
    ui.set_slint_preview_library(library);
  }
  ui.set_slint_preview_dirty(dirty);
  ui.set_slint_preview_switch_ask(switch_ask);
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
  std::filesystem::file_time_type slint_dir_stamp{};
  bool have_directory_stamp{false};
  std::size_t slint_file_count{0};
  float last_canvas_w{800.0f};
  float last_canvas_h{600.0f};
  int selected_property{0};
  std::string inspector_status;
  DesignInspectorSyncState inspector_sync{};
  UiGenerated::SlintDesignerInspectorPanelViewModel inspector_vm{};
  UiGenerated::SlintDesignerInspectorPanelBinding inspector_binding{};
  bool untitled{false};
  bool pending_new{false};
  bool select_untitled{false};
  std::filesystem::path preferred_path;
  std::string buffer;
  std::string baseline;
  std::filesystem::path buffer_path;
  std::filesystem::file_time_type baseline_mtime{};
  bool have_buffer{false};
  bool have_baseline_mtime{false};
  bool dirty{false};
  bool switch_ask{false};
  bool source_dirty_compile{false};
  bool keep_status{false};
  int pending_switch{-2};
  DesignDocument document;
  std::vector<int> selection_path;
  int selected_node{-1};
  std::shared_ptr<slint::VectorModel<SlintDesignRow>> hierarchy_model;
  std::shared_ptr<slint::VectorModel<SlintLengthRow>> length_model;
  std::shared_ptr<slint::VectorModel<slint::SharedString>> library_model;
  std::string hierarchy_sig;
  std::string length_sig;
  std::string library_sig;
  int published_node{-2};
  std::string published_node_label;
  bool published_dirty{false};
  bool published_switch{false};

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
    const std::filesystem::path pages_dir = pageDirectory();
    const std::filesystem::path editor_dir = slintDirectory();
    std::error_code ec;
    const bool pages_exists = std::filesystem::is_directory(pages_dir, ec) && !ec;
    std::filesystem::file_time_type pages_stamp{};
    std::error_code editor_ec;
    const bool editor_exists = std::filesystem::is_directory(editor_dir, editor_ec) && !editor_ec;
    std::filesystem::file_time_type editor_stamp{};
    std::vector<std::filesystem::path> paths;
    if (pages_exists) {
      pages_stamp = std::filesystem::last_write_time(pages_dir, ec);
      if (!ec) {
        for (const auto& entry : std::filesystem::directory_iterator(pages_dir, ec)) {
          if (ec || !entry.is_regular_file() || entry.path().extension() != ".slint") {
            continue;
          }
          paths.push_back(entry.path());
        }
      }
    }
    if (editor_exists) {
      editor_stamp = std::filesystem::last_write_time(editor_dir, editor_ec);
      if (!editor_ec) {
        for (const auto& entry : std::filesystem::directory_iterator(editor_dir, editor_ec)) {
          if (editor_ec || !entry.is_regular_file() || entry.path().extension() != ".slint") {
            continue;
          }
          paths.push_back(entry.path());
        }
      }
    }
    const bool list_has_untitled =
        std::any_of(files.begin(), files.end(), [](const ListedFile& file) { return file.unsaved; });
    if (have_directory_stamp && pages_stamp == directory_stamp && editor_stamp == slint_dir_stamp &&
        paths.size() == slint_file_count && list_has_untitled == untitled &&
        preferred_path.empty() && !select_untitled) {
      return;
    }
    std::sort(paths.begin(), paths.end());

    std::vector<ListedFile> next;
    next.reserve(paths.size() + 1);
    for (const std::filesystem::path& path : paths) {
      const std::string text = readFile(path);
      if (!parseDesignDocument(text).ok) {
        continue;
      }
      ListedFile file;
      file.label = path.filename().string();
      file.path = path;
      file.stamp = std::filesystem::last_write_time(path, ec);
      file.exports_window = slintSourceExportsWindow(text);
      next.push_back(std::move(file));
    }
    std::sort(next.begin(), next.end(), [](const ListedFile& a, const ListedFile& b) {
      return a.label < b.label;
    });
    if (untitled) {
      ListedFile file;
      file.label = "Untitled";
      file.unsaved = true;
      file.exports_window = true;
      next.push_back(std::move(file));
    }
    std::filesystem::path previous =
        selected >= 0 && selected < static_cast<int>(files.size()) ? files[selected].path
                                                                   : std::filesystem::path{};
    if (!preferred_path.empty()) {
      previous = preferred_path;
      preferred_path.clear();
    }
    const bool want_untitled = select_untitled;
    select_untitled = false;
    files = std::move(next);
    labels = std::make_shared<slint::VectorModel<slint::SharedString>>();
    for (const ListedFile& file : files) {
      labels->push_back(slint::SharedString(file.label.c_str()));
    }
    selected = -1;
    for (int i = 0; i < static_cast<int>(files.size()); ++i) {
      if (want_untitled && files[i].unsaved) {
        selected = i;
        break;
      }
      if (!want_untitled && !previous.empty() && files[i].path == previous) {
        selected = i;
        break;
      }
    }
    if (selected < 0) {
      for (int i = 0; i < static_cast<int>(files.size()); ++i) {
        if (files[i].unsaved) {
          selected = i;
          break;
        }
      }
    }
    if (selected < 0 && previous.empty() && !files.empty()) {
      selected = 0;
    }
    directory_stamp = pages_exists ? pages_stamp : std::filesystem::file_time_type{};
    slint_dir_stamp = editor_exists ? editor_stamp : std::filesystem::file_time_type{};
    have_directory_stamp = true;
    slint_file_count = paths.size();
    ++generation;
  }

  bool loadSelected(SlintSystem& system, float logical_w, float logical_h, float scale) {
    if (selected < 0 || selected >= static_cast<int>(files.size())) {
      const bool changed = error != "No page" || has_image || instance.has_value();
      error = "No page";
      status = "No page";
      has_image = false;
      if (instance) {
        dropInstance();
        loaded_path.clear();
      }
      return changed;
    }
    const ListedFile& file = files[selected];
    const std::filesystem::path compile_path =
        file.unsaved || file.path.empty() ? pageDirectory() / "untitled.slint" : file.path;
    if (loaded_path == compile_path && !source_dirty_compile && !loaded_stamp.empty() &&
        (instance || load_failed)) {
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
    if (!file.unsaved && (!have_buffer || buffer_path != file.path)) {
      buffer = readFile(file.path);
      baseline = buffer;
      buffer_path = file.path;
      have_buffer = true;
      document = parseDesignDocument(buffer);
      selection_path.clear();
      selected_node = document.nodes.empty() ? -1 : 0;
      selected_property = 0;
      inspector_sync.requestRefresh(DesignInspectorField::all);
    }
    source_dirty_compile = false;
    const Stamp stamp = file.unsaved ? Stamp{} : collectStamp(compile_path);
    slint::interpreter::ComponentCompiler compiler;
    slint::SharedVector<slint::SharedString> includes;
    includes.push_back(slint::SharedString(compile_path.parent_path().string().c_str()));
    includes.push_back(slint::SharedString(slintDirectory().string().c_str()));
    compiler.set_include_paths(includes);
    compiler.set_style("fluent");
    const std::string path_string = compile_path.string();
    std::optional<slint::interpreter::ComponentDefinition> definition;
    try {
      const std::string placed = preparePreviewSource(buffer, logical_w, logical_h);
      definition = compiler.build_from_source(placed, path_string);
    } catch (const std::exception& ex) {
      error = ex.what();
      loaded_path = compile_path;
      loaded_stamp = stamp;
      load_failed = true;
      if (!keep_status) {
        status = file.label;
      }
      LOG_WARN("[SlintPreview] compile failed: {}", error);
      return true;
    }
    const std::string diagnostics = formatDiagnostics(compiler.diagnostics());
    if (!definition) {
      error = diagnostics.empty() ? "Compile failed." : diagnostics;
      loaded_path = compile_path;
      loaded_stamp = stamp;
      load_failed = true;
      if (!keep_status) {
        status = file.label;
      }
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
      loaded_path = compile_path;
      loaded_stamp = stamp;
      load_failed = true;
      if (!keep_status) {
        status = file.label;
      }
      LOG_WARN("[SlintPreview] instantiate failed: {}", error);
      return true;
    }
    system.clearOffscreenWindowAdapter();
    if (slot || !created) {
      error = "Interpreter did not open the preview surface.";
      loaded_path = compile_path;
      loaded_stamp = stamp;
      load_failed = true;
      if (!keep_status) {
        status = file.label;
      }
      return true;
    }
    dropInstance();
    instance = std::move(created);
    adapter = raw;
    loaded_path = compile_path;
    instance_path = compile_path;
    loaded_stamp = stamp;
    load_failed = false;
    error.clear();
    if (!keep_status) {
      status = file.label;
    }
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

  void syncSelection() {
    selected_node = designNodeAt(document, selection_path);
    if (selected_node < 0 && !document.nodes.empty()) {
      selected_node = 0;
      selection_path.clear();
    } else {
      selection_path = designNodePath(document, selected_node);
    }
  }

  void adopt(const std::filesystem::path& path, std::string disk,
             std::filesystem::file_time_type mtime, bool keep_selection, bool notice) {
    buffer = std::move(disk);
    baseline = buffer;
    buffer_path = path;
    have_buffer = true;
    baseline_mtime = mtime;
    have_baseline_mtime = true;
    dirty = false;
    switch_ask = false;
    pending_switch = -2;
    document = parseDesignDocument(buffer);
    if (!keep_selection) {
      selection_path.clear();
      selected_property = 0;
    }
    syncSelection();
    inspector_sync.requestRefresh(DesignInspectorField::all);
    source_dirty_compile = true;
    loaded_stamp.clear();
    error.clear();
    keep_status = notice;
    if (notice) {
      status = "Reloaded from disk";
    }
  }

  void beginUntitled() {
    std::error_code ec;
    std::filesystem::create_directories(pageDirectory(), ec);
    untitled = true;
    select_untitled = true;
    buffer = designEmptyPageSource();
    baseline.clear();
    buffer_path.clear();
    have_buffer = true;
    have_baseline_mtime = false;
    dirty = true;
    switch_ask = false;
    pending_switch = -2;
    pending_new = false;
    document = parseDesignDocument(buffer);
    selection_path.clear();
    selected_node = document.nodes.empty() ? -1 : 0;
    selected_property = 0;
    inspector_sync.requestRefresh(DesignInspectorField::all);
    source_dirty_compile = true;
    loaded_stamp.clear();
    error.clear();
    keep_status = false;
    status = "Untitled";
    have_directory_stamp = false;
  }

  void noteDisk() {
    if (selected < 0 || selected >= static_cast<int>(files.size())) {
      return;
    }
    const ListedFile& file = files[selected];
    if (file.unsaved || file.path.empty()) {
      return;
    }
    std::error_code ec;
    const auto mtime = std::filesystem::last_write_time(file.path, ec);
    if (!have_buffer || buffer_path != file.path) {
      adopt(file.path, readFile(file.path), ec ? std::filesystem::file_time_type{} : mtime, false,
            false);
      if (!keep_status) {
        status = file.label;
      }
      return;
    }
    if (have_baseline_mtime && !ec && mtime == baseline_mtime) {
      return;
    }
    const std::string disk = readFile(file.path);
    if (disk == baseline) {
      if (!ec) {
        baseline_mtime = mtime;
        have_baseline_mtime = true;
      }
      return;
    }
    adopt(file.path, disk, ec ? std::filesystem::file_time_type{} : mtime, true, true);
  }

  bool applyAndCommitEdit(DesignEdit edit, DesignInspectorField refresh_fields) {
    if (!edit.applied) {
      return false;
    }
    if (edit.source == buffer) {
      inspector_sync.requestRefresh(refresh_fields);
      return true;
    }
    const bool has_disk_file = selected >= 0 && selected < static_cast<int>(files.size()) &&
                               !files[selected].unsaved && !files[selected].path.empty();
    if (!has_disk_file) {
      applyDocument(std::move(edit), refresh_fields);
      inspector_status = "Edited in buffer (save to write & generate)";
      return true;
    }
    const std::filesystem::path target_path = files[selected].path;
    const DesignCommitResult committed = commitDesignEditAndGenerate(target_path, std::move(edit));
    if (!committed.wrote) {
      error = committed.error;
      inspector_status = "Write failed; generator skipped";
      return false;
    }
    buffer = committed.edit.source;
    baseline = buffer;
    buffer_path = target_path;
    have_buffer = true;
    std::error_code ec;
    baseline_mtime = std::filesystem::last_write_time(target_path, ec);
    have_baseline_mtime = !ec;
    document = committed.edit.document;
    selection_path = designNodePath(document, committed.edit.selected);
    syncSelection();
    inspector_sync.requestRefresh(refresh_fields);
    dirty = false;
    source_dirty_compile = true;
    loaded_stamp.clear();
    keep_status = false;
    status = files[selected].label;
    if (committed.generated) {
      error.clear();
      inspector_status = "Saved and generated bindings";
    } else {
      error = committed.error;
      inspector_status = "Saved; generator error";
    }
    if (adapter) {
      adapter->markRedraw();
    }
    return true;
  }

  void applyDocument(DesignEdit edit,
                     DesignInspectorField refresh_fields = DesignInspectorField::none) {
    if (!edit.applied || edit.source == buffer) {
      return;
    }
    buffer = std::move(edit.source);
    document = std::move(edit.document);
    selection_path = designNodePath(document, edit.selected);
    syncSelection();
    inspector_sync.requestRefresh(refresh_fields);
    dirty = buffer != baseline;
    source_dirty_compile = true;
    keep_status = false;
    if (selected >= 0 && selected < static_cast<int>(files.size())) {
      status = files[selected].label;
    }
    if (adapter) {
      adapter->markRedraw();
    }
  }

  void requestFile(int index) {
    if (index < 0 || index >= static_cast<int>(files.size()) || index == selected) {
      return;
    }
    pending_new = false;
    if (dirty) {
      pending_switch = index;
      switch_ask = true;
      return;
    }
    pending_index = index;
    pending_switch = -2;
    switch_ask = false;
  }

  void requestNewPage() {
    if (dirty) {
      pending_new = true;
      pending_switch = -2;
      switch_ask = true;
      return;
    }
    beginUntitled();
  }

  void finishSwitch() {
    switch_ask = false;
    const bool make_new = pending_new;
    pending_new = false;
    if (!make_new && pending_switch >= 0 && pending_switch < static_cast<int>(files.size()) &&
        pending_switch != selected) {
      pending_index = pending_switch;
    }
    pending_switch = -2;
    if (make_new) {
      beginUntitled();
    }
  }

  bool saveSelected() {
    if (selected < 0 || selected >= static_cast<int>(files.size())) {
      return false;
    }
    const ListedFile file = files[selected];
    if (file.unsaved || file.path.empty()) {
      const std::filesystem::path path = allocatePagePath();
      if (!writeFile(path, buffer)) {
        error = "Failed to write page; generator skipped.";
        return false;
      }
      std::error_code ec;
      const auto wrote = std::filesystem::last_write_time(path, ec);
      const std::string readback = readFile(path);
      if (readback != buffer) {
        error = "Write verification failed; generator skipped.";
        return false;
      }
      std::filesystem::path cpp_dir;
      std::filesystem::path cs_dir;
      resolveSlintBindingOutputDirs(path, cpp_dir, cs_dir);
      const SlintGenerationResult gen = generateSlintBindingsForFile(path, cpp_dir, cs_dir);
      untitled = false;
      preferred_path = path;
      have_directory_stamp = false;
      adopt(path, readback, ec ? std::filesystem::file_time_type{} : wrote, true, false);
      status = path.filename().string();
      inspector_status = gen.ok ? "Saved and generated bindings" : gen.error;
      finishSwitch();
      return true;
    }
    std::error_code ec;
    const auto mtime = std::filesystem::last_write_time(file.path, ec);
    const std::string disk = readFile(file.path);
    if (disk != baseline) {
      adopt(file.path, disk, ec ? std::filesystem::file_time_type{} : mtime, true, true);
      return false;
    }
    if (!dirty) {
      finishSwitch();
      return true;
    }
    if (!writeFile(file.path, buffer)) {
      const std::string again = readFile(file.path);
      const auto again_mtime = std::filesystem::last_write_time(file.path, ec);
      adopt(file.path, again, ec ? std::filesystem::file_time_type{} : again_mtime, true, true);
      inspector_status = "Write failed; generator skipped";
      return false;
    }
    const std::string readback = readFile(file.path);
    const auto wrote = std::filesystem::last_write_time(file.path, ec);
    if (readback != buffer) {
      adopt(file.path, readback, ec ? std::filesystem::file_time_type{} : wrote, true, true);
      inspector_status = "Write failed; generator skipped";
      return false;
    }
    std::filesystem::path cpp_dir;
    std::filesystem::path cs_dir;
    resolveSlintBindingOutputDirs(file.path, cpp_dir, cs_dir);
    const SlintGenerationResult gen = generateSlintBindingsForFile(file.path, cpp_dir, cs_dir);
    baseline = readback;
    buffer = readback;
    buffer_path = file.path;
    have_buffer = true;
    baseline_mtime = wrote;
    have_baseline_mtime = !ec;
    dirty = false;
    document = parseDesignDocument(buffer);
    syncSelection();
    source_dirty_compile = true;
    loaded_stamp.clear();
    keep_status = false;
    status = file.label;
    inspector_status = gen.ok ? "Saved and generated bindings" : gen.error;
    error.clear();
    finishSwitch();
    return true;
  }

  void discardSelected() {
    if (selected >= 0 && selected < static_cast<int>(files.size()) && files[selected].unsaved) {
      untitled = false;
      have_buffer = false;
      buffer.clear();
      baseline.clear();
      buffer_path.clear();
      dirty = false;
      document = {};
      selected_node = -1;
      selected_property = 0;
      selection_path.clear();
      inspector_sync.requestRefresh(DesignInspectorField::all);
      source_dirty_compile = true;
      loaded_stamp.clear();
      have_directory_stamp = false;
      error.clear();
      keep_status = false;
      status = "No page";
      selected = -1;
      finishSwitch();
      return;
    }
    buffer = baseline;
    dirty = false;
    document = parseDesignDocument(buffer);
    syncSelection();
    inspector_sync.requestRefresh(DesignInspectorField::all);
    source_dirty_compile = true;
    loaded_stamp.clear();
    keep_status = false;
    if (selected >= 0 && selected < static_cast<int>(files.size())) {
      status = files[selected].label;
    }
    error.clear();
    finishSwitch();
  }

  DesignInspectorSelection currentInspectorSelection() const {
    DesignInspectorSelection selection;
    if (selected >= 0 && selected < static_cast<int>(files.size()) && document.ok &&
        selected_node >= 0 && selected_node < static_cast<int>(document.nodes.size())) {
      selection.valid = true;
      selection.unsaved = files[selected].unsaved;
      selection.file_path = files[selected].path;
      selection.node = selected_node;
      selection.node_path = selection_path;
    }
    return selection;
  }

  bool refreshDesigner(std::string& node_label) {
    std::string filename;
    if (selected >= 0 && selected < static_cast<int>(files.size())) {
      filename = files[selected].label;
    }
    std::ostringstream hierarchy;
    std::ostringstream lengths;
    std::ostringstream library;
    node_label.clear();
    if (document.ok) {
      for (const DesignNode& node : document.nodes) {
        hierarchy << node.id << '\t' << node.depth << '\t' << node.label << '\n';
      }
    }
    const DesignInspectorSelection selection = currentInspectorSelection();
    syncDesignerInspectorViewModel(inspector_sync, document, selection, selected_property,
                                   inspector_status, inspector_vm);
    if (selected_node >= 0 && selected_node < static_cast<int>(document.nodes.size())) {
      const DesignNode& node = document.nodes[selected_node];
      node_label = node.label;
      int slot = 0;
      for (const DesignLength& length : node.lengths) {
        lengths << slot << '\t' << (length.plain_px ? 1 : 0) << '\t' << length.name << '\t'
                << length.text << '\t' << length.px << '\n';
        ++slot;
      }
    }
    const std::vector<std::string> names = designLibrary(filename);
    for (const std::string& name : names) {
      library << name << '\n';
    }
    const std::string hierarchy_next = hierarchy.str();
    const std::string length_next = lengths.str();
    const std::string library_next = library.str();
    bool changed = false;
    if (hierarchy_next != hierarchy_sig || !hierarchy_model) {
      hierarchy_sig = hierarchy_next;
      hierarchy_model = std::make_shared<slint::VectorModel<SlintDesignRow>>();
      if (document.ok) {
        for (const DesignNode& node : document.nodes) {
          SlintDesignRow row;
          row.depth = node.depth;
          row.label = slint::SharedString(node.label.c_str());
          row.node = node.id;
          hierarchy_model->push_back(row);
        }
      }
      changed = true;
    }
    const bool can_update_lengths =
        length_model && selected_node >= 0 &&
        selected_node < static_cast<int>(document.nodes.size()) &&
        length_model->row_count() == document.nodes[selected_node].lengths.size();
    bool same_length_shape = can_update_lengths;
    if (same_length_shape) {
      std::size_t index = 0;
      for (const DesignLength& length : document.nodes[selected_node].lengths) {
        const auto existing = length_model->row_data(index);
        if (!existing || existing->slot != static_cast<int>(index) ||
            existing->plain != length.plain_px ||
            std::string(std::string_view(existing->name)) != length.name) {
          same_length_shape = false;
          break;
        }
        ++index;
      }
    }
    if (same_length_shape && length_next != length_sig) {
      std::size_t index = 0;
      for (const DesignLength& length : document.nodes[selected_node].lengths) {
        SlintLengthRow row = length_model->row_data(index).value();
        row.text = slint::SharedString(length.text.c_str());
        row.px = static_cast<float>(length.px);
        length_model->set_row_data(index, row);
        ++index;
      }
      length_sig = length_next;
      changed = true;
    } else if (length_next != length_sig || !length_model) {
      length_sig = length_next;
      length_model = std::make_shared<slint::VectorModel<SlintLengthRow>>();
      if (selected_node >= 0 && selected_node < static_cast<int>(document.nodes.size())) {
        int slot = 0;
        for (const DesignLength& length : document.nodes[selected_node].lengths) {
          SlintLengthRow row;
          row.slot = slot;
          row.plain = length.plain_px;
          row.name = slint::SharedString(length.name.c_str());
          row.text = slint::SharedString(length.text.c_str());
          row.px = static_cast<float>(length.px);
          length_model->push_back(row);
          ++slot;
        }
      }
      changed = true;
    }
    if (library_next != library_sig || !library_model) {
      library_sig = library_next;
      library_model = std::make_shared<slint::VectorModel<slint::SharedString>>();
      for (const std::string& name : names) {
        library_model->push_back(slint::SharedString(name.c_str()));
      }
      changed = true;
    }
    if (published_node != selected_node || published_node_label != node_label ||
        published_dirty != dirty || published_switch != switch_ask) {
      changed = true;
    }
    return changed;
  }

  struct LengthScrub {
    bool active{false};
    int slot{-1};
    int node{-1};
    double origin_px{0.0};
    float origin_x{0.0f};
    double applied_px{0.0};
  };
  LengthScrub scrub;

  void beginLengthScrub(int slot, float pointer_x) {
    scrub = {};
    if (!have_buffer || !document.ok || selected_node < 0 ||
        selected_node >= static_cast<int>(document.nodes.size())) {
      return;
    }
    const DesignNode& node = document.nodes[selected_node];
    if (slot < 0 || slot >= static_cast<int>(node.lengths.size()) ||
        !node.lengths[slot].plain_px) {
      return;
    }
    scrub.active = true;
    scrub.slot = slot;
    scrub.node = selected_node;
    scrub.origin_px = node.lengths[slot].px;
    scrub.origin_x = pointer_x;
    scrub.applied_px = node.lengths[slot].px;
  }

  void updateLengthScrub(float pointer_x) {
    if (!scrub.active || !have_buffer) {
      return;
    }
    const double next =
        std::max(0.0, scrub.origin_px + static_cast<double>(pointer_x - scrub.origin_x));
    const double rounded = std::round(next);
    if (std::abs(rounded - scrub.applied_px) < 0.5) {
      return;
    }
    DesignInspectorField field = DesignInspectorField::none;
    if (document.ok && scrub.node >= 0 && scrub.node < static_cast<int>(document.nodes.size())) {
      const auto& node_lengths = document.nodes[static_cast<std::size_t>(scrub.node)].lengths;
      if (scrub.slot >= 0 && scrub.slot < static_cast<int>(node_lengths.size())) {
        field = designInspectorLayoutField(node_lengths[static_cast<std::size_t>(scrub.slot)].name);
      }
    }
    applyDocument(setDesignLength(buffer, scrub.node, scrub.slot, rounded), field);
    scrub.node = selected_node;
    scrub.applied_px = rounded;
  }

  void endLengthScrub() { scrub.active = false; }
};

SlintPreview::SlintPreview() : m_impl(std::make_unique<Impl>()) {}

SlintPreview::~SlintPreview() {
  if (m_impl) {
    m_impl->dropInstance();
  }
}

void SlintPreview::selectFile(int index) {
  if (m_impl) {
    m_impl->requestFile(index);
  }
}

void SlintPreview::selectNode(int node) {
  if (!m_impl || !m_impl->document.ok || node < 0 ||
      node >= static_cast<int>(m_impl->document.nodes.size())) {
    return;
  }
  const std::vector<int> next_path = designNodePath(m_impl->document, node);
  if (m_impl->selected_node == node && m_impl->selection_path == next_path) {
    return;
  }
  m_impl->selected_node = node;
  m_impl->selected_property = 0;
  m_impl->selection_path = next_path;
}

void SlintPreview::clickCanvas(float x, float y) {
  if (!m_impl || !m_impl->document.ok) {
    return;
  }
  const int hit = hitTestDesignNode(m_impl->document, m_impl->last_canvas_w, m_impl->last_canvas_h,
                                    x, y);
  if (hit >= 0) {
    selectNode(hit);
  }
}

void SlintPreview::commitControlName(std::string_view name) {
  if (!m_impl || !m_impl->have_buffer) {
    return;
  }
  m_impl->applyAndCommitEdit(setDesignControlName(m_impl->buffer, m_impl->selected_node, name),
                             DesignInspectorField::control_name);
}

void SlintPreview::commitControlType(std::string_view type) {
  if (!m_impl || !m_impl->have_buffer) {
    return;
  }
  m_impl->applyAndCommitEdit(setDesignControlType(m_impl->buffer, m_impl->selected_node, type),
                             DesignInspectorField::control_type);
}

void SlintPreview::selectPropertyIndex(int index) {
  if (!m_impl) {
    return;
  }
  m_impl->selected_property = index < 0 ? 0 : index;
}

void SlintPreview::togglePropertyDirection(bool is_in_out) {
  if (!m_impl || !m_impl->have_buffer) {
    return;
  }
  m_impl->applyAndCommitEdit(
      setDesignPropertyDirection(m_impl->buffer, m_impl->selected_node, m_impl->selected_property,
                                 is_in_out),
      DesignInspectorField::property_direction);
}

void SlintPreview::commitPropertyDefault(std::string_view value) {
  if (!m_impl || !m_impl->have_buffer) {
    return;
  }
  m_impl->applyAndCommitEdit(
      setDesignPropertyDefault(m_impl->buffer, m_impl->selected_node, m_impl->selected_property,
                               value),
      DesignInspectorField::property_default);
}

void SlintPreview::commitLayoutField(std::string_view field, std::string_view text) {
  if (!m_impl || !m_impl->have_buffer) {
    return;
  }
  double px = 0.0;
  if (!parseDesignNumber(text, px)) {
    return;
  }
  m_impl->applyAndCommitEdit(
      setDesignLayoutLength(m_impl->buffer, m_impl->selected_node, field, px),
      designInspectorLayoutField(field));
}

void SlintPreview::commitControlText(std::string_view text) {
  if (!m_impl || !m_impl->have_buffer) {
    return;
  }
  m_impl->applyAndCommitEdit(setDesignControlText(m_impl->buffer, m_impl->selected_node, text),
                             DesignInspectorField::control_text);
}

void SlintPreview::addProperty(std::string_view name, std::string_view type, bool is_in_out,
                               std::string_view default_value) {
  if (!m_impl || !m_impl->have_buffer) {
    return;
  }
  DesignEdit edit = addDesignProperty(m_impl->buffer, m_impl->selected_node, name, type, is_in_out,
                                      default_value);
  if (m_impl->applyAndCommitEdit(
          std::move(edit),
          DesignInspectorField::property_all | DesignInspectorField::new_prop_drafts)) {
    if (m_impl->selected_node >= 0 &&
        m_impl->selected_node < static_cast<int>(m_impl->document.nodes.size())) {
      const auto& props =
          m_impl->document.nodes[static_cast<std::size_t>(m_impl->selected_node)].properties;
      if (!props.empty()) {
        m_impl->selected_property = static_cast<int>(props.size() - 1);
      }
    }
  }
}

void SlintPreview::handleLengthEdit(int slot, std::string_view text, float pointer_x) {
  if (!m_impl) {
    return;
  }
  if (text == "@drag") {
    m_impl->beginLengthScrub(slot, pointer_x);
    return;
  }
  if (text == "@end") {
    m_impl->updateLengthScrub(pointer_x);
    m_impl->endLengthScrub();
    return;
  }
  m_impl->endLengthScrub();
  changeLength(slot, text);
}

void SlintPreview::changeLength(int slot, std::string_view text) {
  if (!m_impl || !m_impl->have_buffer) {
    return;
  }
  double px = 0.0;
  if (!parseDesignNumber(text, px)) {
    return;
  }
  DesignInspectorField field = DesignInspectorField::none;
  if (m_impl->document.ok && m_impl->selected_node >= 0 &&
      m_impl->selected_node < static_cast<int>(m_impl->document.nodes.size())) {
    const auto& node_lengths =
        m_impl->document.nodes[static_cast<std::size_t>(m_impl->selected_node)].lengths;
    if (slot >= 0 && slot < static_cast<int>(node_lengths.size())) {
      field = designInspectorLayoutField(node_lengths[static_cast<std::size_t>(slot)].name);
    }
  }
  m_impl->applyAndCommitEdit(setDesignLength(m_impl->buffer, m_impl->selected_node, slot, px),
                             field);
}

bool SlintPreview::lengthScrubActive() const { return m_impl && m_impl->scrub.active; }

void SlintPreview::updateLengthScrub(float pointer_x) {
  if (m_impl) {
    m_impl->updateLengthScrub(pointer_x);
  }
}

void SlintPreview::endLengthScrub() {
  if (m_impl) {
    m_impl->endLengthScrub();
  }
}

void SlintPreview::dropComponent(std::string_view kind) {
  if (!m_impl || !m_impl->have_buffer || m_impl->selected < 0 ||
      m_impl->selected >= static_cast<int>(m_impl->files.size())) {
    return;
  }
  m_impl->applyAndCommitEdit(
      insertDesignElement(m_impl->buffer, m_impl->files[m_impl->selected].label,
                          m_impl->selected_node, kind),
      DesignInspectorField::all);
}

void SlintPreview::newPage() {
  if (m_impl) {
    m_impl->requestNewPage();
  }
}

void SlintPreview::save() {
  if (m_impl) {
    m_impl->saveSelected();
  }
}

void SlintPreview::discard() {
  if (m_impl) {
    m_impl->discardSelected();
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
      impl.keep_status = false;
    }
    impl.pending_index = -2;
  }
  try {
    impl.noteDisk();
  } catch (const std::exception& ex) {
    impl.error = ex.what();
  }
  bool changed = impl.generation != generation_before;
  if (surface.visible) {
    if (surface.logical_width > 1.0f) {
      impl.last_canvas_w = surface.logical_width;
    }
    if (surface.logical_height > 1.0f) {
      impl.last_canvas_h = surface.logical_height;
    }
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
  const bool inspector_pulled = impl.inspector_binding.pull(ui, impl.inspector_vm);
  std::string node_label;
  const bool designer_changed = impl.refreshDesigner(node_label);
  const bool inspector_pushed = impl.inspector_binding.push(impl.inspector_vm, ui);
  const bool inspector_synced = inspector_pulled || inspector_pushed;
  if (designer_changed || inspector_synced) {
    ++impl.generation;
  }
  const bool files_changed = impl.published_labels != impl.labels;
  const bool text_changed = impl.published_selected != impl.selected ||
                            impl.published_error != impl.error ||
                            impl.published_status != impl.status ||
                            impl.published_has_image != impl.has_image || impl.push_image;
  if (files_changed || text_changed || designer_changed || inspector_synced) {
    const slint::SharedString error(impl.error.c_str());
    const slint::SharedString status(impl.status.c_str());
    const slint::SharedString label(node_label.c_str());
    publishUi(ui, impl.labels, impl.selected, impl.image, impl.has_image, impl.push_image, error,
              status, impl.hierarchy_model, impl.selected_node, label, impl.length_model,
              impl.library_model, impl.dirty, impl.switch_ask);
    system.publishSlintPreviewToFloating(
        impl.labels, impl.selected, impl.image, impl.has_image, impl.push_image, error, status,
        impl.hierarchy_model, impl.selected_node, label, impl.length_model, impl.library_model,
        impl.dirty, impl.switch_ask, impl.inspector_vm, impl.generation);
    impl.published_labels = impl.labels;
    impl.published_selected = impl.selected;
    impl.published_error = impl.error;
    impl.published_status = impl.status;
    impl.published_has_image = impl.has_image;
    impl.published_node = impl.selected_node;
    impl.published_node_label = node_label;
    impl.published_dirty = impl.dirty;
    impl.published_switch = impl.switch_ask;
    changed = true;
  }
  impl.push_image = false;
  return changed;
}

}  // namespace Blunder
