#include "runtime/function/slint/slint_hot_refresh.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/slint/slint_designer.h"
#include "runtime/function/slint/slint_preview.h"
#include "runtime/function/slint/slint_system.h"
#include "runtime/function/ui/docking/dock_floating_window_host.h"
#include "runtime/function/ui/docking/dock_layout_snapshot.h"
#include "runtime/function/ui/docking/dock_manager.h"
#include "runtime/platform/file_system/file_system.h"

#include <slint-interpreter.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <regex>
#include <span>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace Blunder {
namespace {

constexpr float k_min_surface = 32.0f;
constexpr float k_max_surface_w = 1600.0f;
constexpr float k_max_surface_h = 900.0f;

class HotAdapter final : public slint::platform::WindowAdapter {
 public:
  HotAdapter() : m_renderer(slint::platform::SoftwareRenderer::RepaintBufferType::NewBuffer) {}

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
    m_size = size;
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
    m_scale = scale;
    m_size = slint::PhysicalSize(
        {static_cast<uint32_t>(std::lround(logical_w * scale)),
         static_cast<uint32_t>(std::lround(logical_h * scale))});
    if (m_size.width == 0) {
      m_size.width = 1;
    }
    if (m_size.height == 0) {
      m_size.height = 1;
    }
    if (m_visible) {
      window().dispatch_scale_factor_change_event(m_scale);
      dispatchSize();
    }
    m_needs_redraw = true;
  }

  slint::Image render() {
    m_needs_redraw = false;
    slint::SharedPixelBuffer<slint::Rgb8Pixel> buffer(m_size.width, m_size.height);
    m_renderer.render(std::span<slint::Rgb8Pixel>(buffer.begin(),
                                                  static_cast<std::size_t>(buffer.width()) *
                                                      buffer.height()),
                      buffer.width());
    return slint::Image(std::move(buffer));
  }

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
  bool m_visible{false};
  bool m_needs_redraw{true};
  bool m_in_resize{false};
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
      if (i < source.size()) {
        text.push_back('\n');
      }
      continue;
    }
    text.push_back(ch);
  }
  return text;
}

std::filesystem::path canonicalDir(const std::filesystem::path& path) {
  std::error_code ec;
  const auto canonical = std::filesystem::weakly_canonical(path, ec);
  return (ec ? path : canonical).lexically_normal();
}

bool directlyInside(const std::filesystem::path& slint_dir, const std::filesystem::path& file) {
  const auto relative = canonicalDir(file).lexically_relative(canonicalDir(slint_dir));
  const std::string text = relative.generic_string();
  if (text.empty() || text == "." || text.rfind("..", 0) == 0) {
    return false;
  }
  return text.find('/') == std::string::npos;
}

bool importEscapes(const std::filesystem::path& slint_dir, const std::filesystem::path& from_file,
                    const std::string& relative) {
  if (relative.empty() || relative[0] == '@' || relative.find(':') != std::string::npos) {
    return true;
  }
  const std::filesystem::path combined =
      (from_file.parent_path() / std::filesystem::path(relative)).lexically_normal();
  if (combined.is_absolute() && slint_dir.is_relative()) {
    return true;
  }
  const auto relative_to_dir = canonicalDir(combined).lexically_relative(canonicalDir(slint_dir));
  const std::string text = relative_to_dir.generic_string();
  return text.empty() || text == "." || text.rfind("..", 0) == 0;
}

std::string formatDiagnostics(const slint::SharedVector<slint::interpreter::Diagnostic>& diags) {
  std::ostringstream out;
  for (const auto& diagnostic : diags) {
    if (!out.str().empty()) {
      out << '\n';
    }
    if (!diagnostic.source_file.empty()) {
      out << std::string(std::string_view(diagnostic.source_file)) << ':' << diagnostic.line
          << ':' << diagnostic.column << ": ";
    }
    out << std::string(std::string_view(diagnostic.message));
  }
  std::string text = out.str();
  constexpr std::size_t k_max = 600;
  if (text.size() > k_max) {
    text.resize(k_max);
    text.append("\n...");
  }
  return text;
}

std::string exportedComponentName(std::string_view source) {
  const std::string text = stripComments(source);
  static const std::regex re(R"(export\s+component\s+([A-Za-z_][A-Za-z0-9_]*))");
  std::smatch match;
  if (!std::regex_search(text, match, re)) {
    return {};
  }
  return match[1].str();
}

std::string extensionHostSource(std::string_view source, const std::string& component);

std::string prepareHotSource(SlintHotTarget target, std::string source) {
  if (target == SlintHotTarget::extension && !slintSourceExportsWindow(source)) {
    const std::string component = exportedComponentName(source);
    if (component.empty()) {
      return {};
    }
    source = std::regex_replace(source, std::regex(R"(\bexport\s+component\b)"), "component");
    return extensionHostSource(source, component);
  }
  std::string kept;
  std::istringstream lines(source);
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

std::string extensionHostSource(std::string_view source, const std::string& component) {
  std::string host(source);
  if (!host.empty() && host.back() != '\n') {
    host.push_back('\n');
  }
  host += "export component ExtensionHotRefresh inherits Window {\n    ";
  host += component;
  host += " { width: 100%; height: 100%; }\n}\n";
  return host;
}

void fitSurface(float& width, float& height) {
  if (width < k_min_surface) {
    width = k_min_surface;
  }
  if (height < k_min_surface) {
    height = k_min_surface;
  }
  float limit = 1.0f;
  if (width > k_max_surface_w) {
    limit = std::min(limit, k_max_surface_w / width);
  }
  if (height > k_max_surface_h) {
    limit = std::min(limit, k_max_surface_h / height);
  }
  width *= limit;
  height *= limit;
}

struct HotFrame {
  SlintHotPicture picture;
  slint::Image image;
  std::uint64_t generation{0};
  std::uint64_t published{0};
  int floats_applied{-1};
  bool main_applied{false};
  bool project_applied{false};
};

void publishMain(MainEditorWindow& ui, const HotFrame& extension, const HotFrame& editor_window) {
  ui.set_extension_hot_error(slint::SharedString(extension.picture.error.c_str()));
  if (extension.picture.has_picture) {
    ui.set_extension_hot_image(extension.image);
    ui.set_extension_hot_has_image(true);
  }
  ui.set_window_hot_error(slint::SharedString(editor_window.picture.error.c_str()));
  if (editor_window.picture.has_picture) {
    ui.set_window_hot_image(editor_window.image);
    ui.set_window_hot_has_image(true);
  }
}

slint::Image renderSource(SlintSystem& system, const std::filesystem::path& slint_dir,
                          const std::filesystem::path& file, const std::string& source,
                          float logical_w, float logical_h, float scale) {
  slint::interpreter::ComponentCompiler compiler;
  slint::SharedVector<slint::SharedString> includes;
  includes.push_back(slint::SharedString(slint_dir.string().c_str()));
  compiler.set_include_paths(includes);
  compiler.set_style("fluent");
  const auto definition = compiler.build_from_source(source, file.string());
  if (!definition) {
    throw std::runtime_error(formatDiagnostics(compiler.diagnostics()).empty()
                                 ? "Compile failed."
                                 : formatDiagnostics(compiler.diagnostics()));
  }
  std::unique_ptr<slint::platform::WindowAdapter> slot = std::make_unique<HotAdapter>();
  HotAdapter* raw = static_cast<HotAdapter*>(slot.get());
  system.armOffscreenWindowAdapter(slot);
  std::optional<slint::ComponentHandle<slint::interpreter::ComponentInstance>> created;
  try {
    created = definition->create();
    if (created) {
      (*created)->show();
    }
  } catch (...) {
    system.clearOffscreenWindowAdapter();
    throw;
  }
  system.clearOffscreenWindowAdapter();
  if (slot || !created) {
    throw std::runtime_error("Interpreter did not open a surface.");
  }
  raw->resizeLogical(logical_w, logical_h, scale);
  slint::Image image = raw->render();
  try {
    (*created)->hide();
  } catch (const std::exception& ex) {
    LOG_WARN("[SlintHotRefresh] hide failed: {}", ex.what());
  }
  return image;
}

std::string stripExportBraceLines(std::string source) {
  std::string kept;
  std::istringstream lines(source);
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

std::string prepareExternalSource(std::string source, std::string& error) {
  if (source.find_first_not_of(" \t\r\n") == std::string::npos) {
    error = "The panel file is empty.";
    return {};
  }
  static const std::regex window_re(
      R"(export\s+component\s+([A-Za-z_][A-Za-z0-9_]*)\s+inherits\s+Window\b)");
  const std::string comments = stripComments(source);
  std::smatch window_match;
  if (std::regex_search(comments, window_match, window_re)) {
    return stripExportBraceLines(std::move(source));
  }
  const std::string component = exportedComponentName(source);
  if (component.empty()) {
    error = "The panel file has no exported component.";
    return {};
  }
  source = std::regex_replace(source, std::regex(R"(\bexport\s+component\b)"), "component");
  if (!source.empty() && source.back() != '\n') {
    source.push_back('\n');
  }
  source += "export component BlunderExternalPanelHost inherits Window {\n    ";
  source += component;
  source += " { width: 100%; height: 100%; }\n}\n";
  return source;
}

}  // namespace

SlintHotTarget slintHotRefreshTarget(const std::filesystem::path& slint_dir,
                                      const std::filesystem::path& file) {
  if (file.extension() != ".slint" || !directlyInside(slint_dir, file)) {
    return SlintHotTarget::none;
  }
  const std::string name = file.filename().string();
  if (name == "extension_panel.slint") {
    return SlintHotTarget::extension;
  }
  if (!designFileIsEditor(name)) {
    return SlintHotTarget::none;
  }
  const std::string source = readFile(file);
  if (!slintSourceExportsWindow(source)) {
    return SlintHotTarget::none;
  }
  return SlintHotTarget::editor_window;
}

bool slintHotImportLeavesDirectory(const std::filesystem::path& slint_dir,
                                    const std::filesystem::path& file,
                                    std::string_view source) {
  const std::string stripped = stripComments(source);
  static const std::regex import_re(R"re(from\s+"([^"]+)")re");
  std::vector<std::filesystem::path> pending;
  std::vector<std::string> seen;
  pending.push_back(file);
  seen.push_back(canonicalDir(file).generic_string());
  bool first = true;
  while (!pending.empty()) {
    const std::filesystem::path current = pending.back();
    pending.pop_back();
    const std::string text = first ? stripped : stripComments(readFile(current));
    first = false;
    for (std::sregex_iterator it(text.begin(), text.end(), import_re), end; it != end; ++it) {
      const std::string relative = (*it)[1].str();
      if (importEscapes(slint_dir, current, relative)) {
        return true;
      }
      const std::filesystem::path next =
          (current.parent_path() / std::filesystem::path(relative)).lexically_normal();
      const std::string key = canonicalDir(next).generic_string();
      if (std::find(seen.begin(), seen.end(), key) != seen.end()) {
        continue;
      }
      seen.push_back(key);
      if (seen.size() > 64) {
        return true;
      }
      pending.push_back(next);
    }
  }
  return false;
}

SlintHotCompile slintHotCompileSource(const std::filesystem::path& slint_dir,
                                       const std::filesystem::path& file,
                                       std::string_view source) {
  const SlintHotTarget target = slintHotRefreshTarget(slint_dir, file);
  if (target == SlintHotTarget::none) {
    return {false, "Docking, menus, and other files are not hot-refreshed."};
  }
  if (slintHotImportLeavesDirectory(slint_dir, file, source)) {
    return {false, "Hot refresh does not load a file outside the editor slint directory."};
  }
  const std::string compiled = prepareHotSource(target, std::string(source));
  if (compiled.empty()) {
    return {false, "Extension panel has no exported component."};
  }
  const std::filesystem::path compile_path = file;
  slint::interpreter::ComponentCompiler compiler;
  slint::SharedVector<slint::SharedString> includes;
  includes.push_back(slint::SharedString(slint_dir.string().c_str()));
  compiler.set_include_paths(includes);
  compiler.set_style("fluent");
  try {
    const auto definition = compiler.build_from_source(compiled, compile_path.string());
    if (!definition) {
      const std::string diagnostics = formatDiagnostics(compiler.diagnostics());
      return {false, diagnostics.empty() ? "Compile failed." : diagnostics};
    }
  } catch (const std::exception& ex) {
    return {false, ex.what()};
  }
  return {true, {}};
}

void slintHotNoteCompile(SlintHotPicture& picture, const SlintHotCompile& compiled) {
  if (!compiled.ok) {
    picture.error = compiled.error.empty() ? "Compile failed." : compiled.error;
    return;
  }
  picture.error.clear();
}

std::filesystem::path externalPanelSlintPath(const std::filesystem::path& executable_dir) {
  return executable_dir / "extensions" / "panel.slint";
}

ExternalPanelLoad inspectExternalPanelFile(const std::filesystem::path& file) {
  ExternalPanelLoad result;
  std::error_code ec;
  if (file.empty() || !std::filesystem::is_regular_file(file, ec) || ec) {
    return result;
  }
  result.present = true;
  const std::string source = readFile(file);
  if (slintHotImportLeavesDirectory(file.parent_path(), file, source)) {
    result.error = "The panel does not load a file outside its folder.";
    return result;
  }
  std::string prepare_error;
  const std::string prepared = prepareExternalSource(source, prepare_error);
  if (prepared.empty()) {
    result.error = prepare_error.empty() ? "The panel file did not compile." : prepare_error;
    return result;
  }
  slint::interpreter::ComponentCompiler compiler;
  slint::SharedVector<slint::SharedString> includes;
  includes.push_back(slint::SharedString(file.parent_path().string().c_str()));
  compiler.set_include_paths(includes);
  compiler.set_style("fluent");
  try {
    const auto definition = compiler.build_from_source(prepared, file.string());
    if (!definition) {
      const std::string diagnostics = formatDiagnostics(compiler.diagnostics());
      result.error = diagnostics.empty() ? "Compile failed." : diagnostics;
      return result;
    }
  } catch (const std::exception& ex) {
    result.error = ex.what();
    return result;
  }
  result.ok = true;
  return result;
}

SlintHotFollowup slintHotRefreshFollowup(const std::filesystem::path& file, bool compiled_ok) {
  SlintHotFollowup follow;
  if (!compiled_ok) {
    return follow;
  }
  const std::string name = file.filename().string();
  const bool external_panel =
      name == "panel.slint" && file.parent_path().filename() == "extensions";
  if (name == "extension_panel.slint" || external_panel) {
    follow.redraw = true;
    follow.reapply_dock = true;
    return follow;
  }
  if (name == "project_manager.slint") {
    follow.redraw = true;
    follow.rebind_callbacks = true;
    return follow;
  }
  if (name == "editor_window.slint" || name == "floating_panel_window.slint") {
    follow.redraw = true;
    follow.reapply_dock = true;
    follow.rebind_callbacks = true;
    return follow;
  }
  return follow;
}

SlintHotTarget SlintHotWatch::consider(const std::string& key,
                                        std::filesystem::file_time_type stamp,
                                        SlintHotTarget target) {
  if (target == SlintHotTarget::none) {
    return SlintHotTarget::none;
  }
  for (Seen& seen : m_seen) {
    if (seen.key != key) {
      continue;
    }
    if (seen.stamp == stamp) {
      return SlintHotTarget::none;
    }
    seen.stamp = stamp;
    return target;
  }
  m_seen.push_back(Seen{key, stamp});
  return SlintHotTarget::none;
}

struct SlintHotRefreshImpl {
  std::filesystem::path directory;
  SlintHotWatch watch;
  std::vector<std::filesystem::path> targets;
  std::filesystem::file_time_type directory_stamp{};
  bool have_directory_stamp{false};
  HotFrame extension;
  HotFrame editor_window;
  HotFrame floating_window;
  HotFrame project_manager;

  HotFrame& frameFor(const std::filesystem::path& file) {
    const std::string name = file.filename().string();
    if (name == "extension_panel.slint") {
      return extension;
    }
    if (name == "floating_panel_window.slint") {
      return floating_window;
    }
    if (name == "project_manager.slint") {
      return project_manager;
    }
    return editor_window;
  }

  void scanTargets() {
    std::error_code ec;
    const auto stamp = std::filesystem::last_write_time(directory, ec);
    if (ec) {
      return;
    }
    if (have_directory_stamp && stamp == directory_stamp) {
      return;
    }
    targets.clear();
    for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
      if (ec || !entry.is_regular_file()) {
        continue;
      }
      if (slintHotRefreshTarget(directory, entry.path()) == SlintHotTarget::none) {
        continue;
      }
      targets.push_back(entry.path());
    }
    directory_stamp = stamp;
    have_directory_stamp = true;
  }

  static bool frameDirty(const HotFrame& frame, bool have_main, int floats, bool have_project,
                         bool uses_main, bool uses_float, bool uses_project) {
    if (frame.generation == 0 || frame.published == frame.generation) {
      if (frame.generation == 0) {
        return false;
      }
    }
    if (frame.published != frame.generation) {
      return true;
    }
    if (uses_main && have_main && !frame.main_applied) {
      return true;
    }
    if (uses_float && frame.floats_applied != floats) {
      return true;
    }
    if (uses_project && have_project && !frame.project_applied) {
      return true;
    }
    return false;
  }

  void publish(SlintSystem& system) {
    const bool have_main = system.m_window_component.has_value();
    const int floats = static_cast<int>(system.m_floating_host.floatComponentCount());
    const bool have_project = system.m_project_manager_component.has_value();
    const bool extension_dirty =
        frameDirty(extension, have_main, floats, have_project, true, true, false);
    const bool editor_dirty =
        frameDirty(editor_window, have_main, floats, have_project, true, false, false);
    const bool floating_dirty =
        frameDirty(floating_window, have_main, floats, have_project, false, true, false);
    const bool project_dirty =
        frameDirty(project_manager, have_main, floats, have_project, false, false, true);
    if (!extension_dirty && !editor_dirty && !floating_dirty && !project_dirty) {
      return;
    }
    bool drew = false;
    if (have_main && (extension_dirty || editor_dirty)) {
      publishMain(**system.m_window_component, extension, editor_window);
      if (extension_dirty) {
        extension.main_applied = true;
      }
      if (editor_dirty) {
        editor_window.main_applied = true;
        editor_window.published = editor_window.generation;
      }
      drew = true;
    }
    if (floats > 0 && (extension_dirty || floating_dirty)) {
      system.m_floating_host.publishHotRefresh(
          extension.picture.has_picture, extension.image, extension.picture.error,
          floating_window.picture.has_picture, floating_window.image,
          floating_window.picture.error);
      if (floating_dirty) {
        floating_window.published = floating_window.generation;
      }
      drew = true;
    }
    if (extension_dirty) {
      extension.floats_applied = floats;
      if (have_main || floats > 0) {
        extension.published = extension.generation;
      }
    }
    if (floating_dirty) {
      floating_window.floats_applied = floats;
    }
    if (have_project && project_dirty) {
      auto& ui = **system.m_project_manager_component;
      system.m_project_manager_vm.window_hot_error = project_manager.picture.error;
      if (project_manager.picture.has_picture) {
        ui.set_window_hot_image(project_manager.image);
        system.m_project_manager_vm.window_hot_has_image = true;
      }
      system.m_project_manager_binding.push(system.m_project_manager_vm, ui);
      project_manager.project_applied = true;
      project_manager.published = project_manager.generation;
      drew = true;
    }
    if (drew && system.m_window_adapter) {
      system.m_window_adapter->request_redraw();
    }
  }

  void redraw(SlintSystem& system, const std::filesystem::path& file, SlintHotTarget target,
              const std::string& source) {
    HotFrame& frame = frameFor(file);
    if (slintHotImportLeavesDirectory(directory, file, source)) {
      slintHotNoteCompile(
          frame.picture,
          {false, "Hot refresh does not load a file outside the editor slint directory."});
      ++frame.generation;
      LOG_WARN("[SlintHotRefresh] {} kept the last picture: {}", file.filename().string(),
               frame.picture.error);
      return;
    }
    float width = 960.0f;
    float height = 540.0f;
    float scale = 1.0f;
    if (system.m_window_adapter) {
      scale = system.m_window_adapter->window().scale_factor();
      if (scale < 0.1f) {
        scale = 1.0f;
      }
      const slint::PhysicalSize physical = system.m_window_adapter->size();
      width = static_cast<float>(physical.width) / scale;
      height = static_cast<float>(physical.height) / scale;
    }
    if (target == SlintHotTarget::extension) {
      width = 360.0f;
      height = 200.0f;
      const DockLayoutModel model = system.m_dock_manager.buildLayoutModel();
      for (const DockTileView& tile : model.tiles) {
        if (tile.active_panel_kind == DockPanelKind::extension && tile.content_rect.valid()) {
          width = tile.content_rect.width;
          height = tile.content_rect.height;
          break;
        }
      }
      for (const DockAutoHideOverlayView& overlay : model.auto_hide_overlays) {
        if (overlay.panel_kind == DockPanelKind::extension && overlay.content_rect.valid()) {
          width = overlay.content_rect.width;
          height = overlay.content_rect.height;
          break;
        }
      }
    }
    fitSurface(width, height);
    try {
      const std::string render_source = prepareHotSource(target, source);
      if (render_source.empty()) {
        throw std::runtime_error("Extension panel has no exported component.");
      }
      frame.image = renderSource(system, directory, file, render_source, width, height, scale);
      frame.picture.has_picture = true;
      frame.picture.error.clear();
      ++frame.generation;
      const SlintHotFollowup follow = slintHotRefreshFollowup(file, true);
      if (follow.reapply_dock || follow.rebind_callbacks) {
        system.applyHotRefreshFollowup(file);
      }
      LOG_INFO("[SlintHotRefresh] redrawn {}", file.filename().string());
    } catch (const std::exception& ex) {
      frame.picture.error = ex.what();
      ++frame.generation;
      LOG_WARN("[SlintHotRefresh] {} kept the last picture: {}", file.filename().string(),
               ex.what());
    }
  }

  void refreshExternal(SlintSystem& system) {
    if (system.m_project_manager_mode || !system.m_window_component) {
      return;
    }
    std::filesystem::path executable_dir;
    if (FileSystem* file_system = g_runtime_global_context.m_file_system.get()) {
      executable_dir = file_system->getExecutableDir();
    }
    const std::filesystem::path file = externalPanelSlintPath(executable_dir);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec) || ec) {
      return;
    }
    const auto stamp = std::filesystem::last_write_time(file, ec);
    if (ec) {
      return;
    }
    if (watch.consider(file.generic_string(), stamp, SlintHotTarget::extension) ==
        SlintHotTarget::none) {
      return;
    }
    const std::string source = readFile(file);
    if (source.empty() || slintHotImportLeavesDirectory(file.parent_path(), file, source)) {
      system.m_external_panel_error =
          source.empty() ? "The saved file is empty."
                         : "The panel does not load a file outside its folder.";
      system.publishExternalPanelImage();
      LOG_WARN("[SlintHotRefresh] {} kept the last picture: {}", file.filename().string(),
               system.m_external_panel_error);
      return;
    }
    float width = 360.0f;
    float height = 200.0f;
    float scale = 1.0f;
    if (system.m_window_adapter) {
      scale = system.m_window_adapter->window().scale_factor();
      if (scale < 0.1f) {
        scale = 1.0f;
      }
    }
    const DockLayoutModel model = system.m_dock_manager.buildLayoutModel();
    for (const DockTileView& tile : model.tiles) {
      if (tile.active_panel_kind == DockPanelKind::external_panel && tile.content_rect.valid()) {
        width = tile.content_rect.width;
        height = tile.content_rect.height;
        break;
      }
    }
    fitSurface(width, height);
    try {
      std::string prepare_error;
      const std::string prepared = prepareExternalSource(source, prepare_error);
      if (prepared.empty()) {
        throw std::runtime_error(prepare_error.empty() ? "Compile failed." : prepare_error);
      }
      system.m_external_panel_image =
          renderSource(system, file.parent_path(), file, prepared, width, height, scale);
      system.m_external_panel_has_image = true;
      system.m_external_panel_error.clear();
      system.publishExternalPanelImage();
      system.applyHotRefreshFollowup(file);
      if (system.m_window_adapter) {
        system.m_window_adapter->request_redraw();
      }
      LOG_INFO("[SlintHotRefresh] redrawn {}", file.filename().string());
    } catch (const std::exception& ex) {
      system.m_external_panel_error = ex.what();
      system.publishExternalPanelImage();
      LOG_WARN("[SlintHotRefresh] {} kept the last picture: {}", file.filename().string(),
               ex.what());
    }
  }
};

SlintHotRefresh::SlintHotRefresh() : m_impl(std::make_unique<SlintHotRefreshImpl>()) {
  m_impl->directory = std::filesystem::path(__FILE__).parent_path();
}

SlintHotRefresh::~SlintHotRefresh() = default;

void SlintHotRefresh::tick(SlintSystem& system) {
  if (system.m_player_hud_mode || !m_impl) {
    return;
  }
  try {
    m_impl->scanTargets();
    for (const std::filesystem::path& file : m_impl->targets) {
      std::error_code ec;
      const auto stamp = std::filesystem::last_write_time(file, ec);
      if (ec) {
        continue;
      }
      const SlintHotTarget target = slintHotRefreshTarget(m_impl->directory, file);
      if (m_impl->watch.consider(file.filename().string(), stamp, target) == SlintHotTarget::none) {
        continue;
      }
      const std::string source = readFile(file);
      if (source.empty()) {
        HotFrame& frame = m_impl->frameFor(file);
        frame.picture.error = "The saved file is empty.";
        ++frame.generation;
        continue;
      }
      m_impl->redraw(system, file, target, source);
    }
    m_impl->refreshExternal(system);
    m_impl->publish(system);
  } catch (const std::exception& ex) {
    LOG_ERROR("[SlintHotRefresh] {}", ex.what());
  }
}

void SlintSystem::loadExternalPanel() {
  if (m_player_hud_mode || m_project_manager_mode || !m_window_component) {
    return;
  }
  std::filesystem::path executable_dir;
  if (FileSystem* file_system = g_runtime_global_context.m_file_system.get()) {
    executable_dir = file_system->getExecutableDir();
  }
  const std::filesystem::path file = externalPanelSlintPath(executable_dir);
  const ExternalPanelLoad inspected = inspectExternalPanelFile(file);
  if (!inspected.present || !inspected.ok) {
    if (inspected.present) {
      LOG_WARN("[ExternalPanel] skipped {}: {}", file.string(), inspected.error);
    }
    m_dock_manager.detachPanelKind(DockPanelKind::external_panel);
    m_external_panel_has_image = false;
    m_external_panel_error.clear();
    publishExternalPanelImage();
    return;
  }
  if (!m_dock_manager.findWidgetByPanelKind(DockPanelKind::external_panel)) {
    m_dock_manager.dockBesideContentBrowser(m_dock_manager.createWidget(
        defaultDockPanelTitle(DockPanelKind::external_panel), DockPanelKind::external_panel));
  }
  try {
    std::string prepare_error;
    const std::string prepared = prepareExternalSource(readFile(file), prepare_error);
    if (prepared.empty()) {
      throw std::runtime_error(prepare_error.empty() ? "The panel file did not compile."
                                                      : prepare_error);
    }
    float scale = 1.0f;
    if (m_window_adapter) {
      scale = m_window_adapter->window().scale_factor();
      if (scale < 0.1f) {
        scale = 1.0f;
      }
    }
    m_external_panel_image =
        renderSource(*this, file.parent_path(), file, prepared, 360.0f, 200.0f, scale);
    m_external_panel_has_image = true;
    m_external_panel_error.clear();
    publishExternalPanelImage();
    LOG_INFO("[ExternalPanel] loaded {}", file.string());
  } catch (const std::exception& ex) {
    LOG_WARN("[ExternalPanel] skipped {}: {}", file.string(), ex.what());
    m_dock_manager.detachPanelKind(DockPanelKind::external_panel);
    m_external_panel_has_image = false;
    m_external_panel_error.clear();
    publishExternalPanelImage();
  }
}

}  // namespace Blunder
