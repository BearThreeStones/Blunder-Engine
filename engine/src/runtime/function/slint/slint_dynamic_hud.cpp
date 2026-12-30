#include "runtime/function/slint/slint_dynamic_hud.h"

#include <slint-interpreter.h>
#include <slint.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <optional>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "runtime/core/base/macro.h"
#include "runtime/function/slint/slint_hot_refresh.h"

namespace Blunder {
namespace {

constexpr std::size_t k_max_callback_queue = 64u;
SlintDynamicHud* g_active_dynamic_hud = nullptr;

std::string normalizePropName(std::string_view name) {
  std::string out(name);
  std::replace(out.begin(), out.end(), '-', '_');
  return out;
}

std::string readTextFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return {};
  }
  std::ostringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

std::filesystem::path canonicalNormalized(const std::filesystem::path& path) {
  std::error_code ec;
  const std::filesystem::path canonical =
      std::filesystem::weakly_canonical(path, ec);
  return (ec ? path : canonical).lexically_normal();
}

bool pathInsideRoot(const std::filesystem::path& root,
                    const std::filesystem::path& candidate) {
  const std::filesystem::path rel =
      canonicalNormalized(candidate).lexically_relative(
          canonicalNormalized(root));
  const std::string text = rel.generic_string();
  return !text.empty() && text != "." && text.rfind("..", 0) != 0 &&
         rel.is_relative();
}

bool resolveSafeProjectFile(const std::filesystem::path& project_root,
                            std::string_view rel_path,
                            std::filesystem::path& out_abs) {
  if (project_root.empty() || rel_path.empty()) {
    return false;
  }
  const std::string raw(rel_path);
  if (raw.find(':') != std::string::npos) {
    return false;
  }
  const std::filesystem::path rel(raw);
  if (rel.is_absolute() || rel.has_root_path() || rel.has_root_name()) {
    return false;
  }
  const std::filesystem::path combined =
      (project_root / rel).lexically_normal();
  if (!pathInsideRoot(project_root, combined)) {
    return false;
  }
  out_abs = canonicalNormalized(combined);
  return true;
}

std::string formatDiagnostics(
    const slint::SharedVector<slint::interpreter::Diagnostic>& diags) {
  std::ostringstream out;
  for (const auto& diagnostic : diags) {
    if (out.tellp() > 0) {
      out << '\n';
    }
    if (!diagnostic.source_file.empty()) {
      out << std::string_view(diagnostic.source_file) << ':' << diagnostic.line
          << ':' << diagnostic.column << ": ";
    }
    out << std::string_view(diagnostic.message);
  }
  std::string text = out.str();
  constexpr std::size_t k_max = 600u;
  if (text.size() > k_max) {
    text.resize(k_max);
    text.append("\n...");
  }
  return text;
}

std::string stringifyCallbackArg(
    std::span<const slint::interpreter::Value> args) {
  if (args.empty()) {
    return {};
  }
  if (auto s = args[0].to_string()) {
    return std::string(std::string_view(*s));
  }
  if (auto b = args[0].to_bool()) {
    return *b ? "true" : "false";
  }
  if (auto n = args[0].to_number()) {
    char buf[64]{};
    std::snprintf(buf, sizeof(buf), "%.17g", *n);
    return std::string(buf);
  }
  return {};
}

}  // namespace

struct SlintDynamicHud::Impl {
  std::optional<slint::ComponentHandle<slint::interpreter::ComponentInstance>>
      instance;
  std::filesystem::path project_root;
  std::string last_error;
  std::unordered_set<std::string> declared_properties;
  std::unordered_map<std::string, std::string> property_aliases;
  std::unordered_map<std::string, slint::Image> image_cache;
  std::deque<CallbackEvent> callback_queue;

  std::string resolvePropertyKey(std::string_view name) const {
    const auto it = property_aliases.find(normalizePropName(name));
    if (it != property_aliases.end()) {
      return it->second;
    }
    return {};
  }

  void pushEvent(const std::string& name, std::string arg) {
    if (callback_queue.size() >= k_max_callback_queue) {
      callback_queue.pop_front();
    }
    callback_queue.push_back(CallbackEvent{name, std::move(arg)});
  }
};

SlintDynamicHud::SlintDynamicHud() : m_impl(std::make_unique<Impl>()) {}

SlintDynamicHud::~SlintDynamicHud() { unload(); }

SlintDynamicHud* SlintDynamicHud::activeInstance() {
  return g_active_dynamic_hud;
}

void SlintDynamicHud::setActiveInstance(SlintDynamicHud* instance) {
  g_active_dynamic_hud = instance;
}

bool SlintDynamicHud::loadFromProject(const std::filesystem::path& project_root,
                                      std::string_view hud_slint_rel_path,
                                      std::string_view font_file_rel_path,
                                      bool show_window,
                                      std::string* out_error) {
  const bool was_active = (g_active_dynamic_hud == this);
  unload();
  auto fail = [&](std::string msg) -> bool {
    m_impl->last_error = std::move(msg);
    if (out_error != nullptr) {
      *out_error = m_impl->last_error;
    }
    if (!m_impl->last_error.empty() && Blunder::getLogSystem() != nullptr) {
      LOG_WARN("[SlintDynamicHud] {}", m_impl->last_error.c_str());
    }
    return false;
  };

  if (hud_slint_rel_path.empty()) {
    m_impl->last_error.clear();
    if (out_error != nullptr) {
      out_error->clear();
    }
    return false;
  }

  std::filesystem::path hud_file;
  if (!resolveSafeProjectFile(project_root, hud_slint_rel_path, hud_file)) {
    return fail("hud_slint_path escapes project root or is not relative.");
  }

  std::error_code ec;
  if (!std::filesystem::is_regular_file(hud_file, ec) || ec) {
    return fail("hud_slint_path does not exist: " + hud_file.generic_string());
  }

  const std::string source = readTextFile(hud_file);
  if (source.empty()) {
    return fail("hud_slint_path is empty or unreadable: " +
                hud_file.generic_string());
  }

  const std::filesystem::path hud_dir = hud_file.parent_path();
  if (slintHotImportLeavesDirectory(hud_dir, hud_file, source)) {
    return fail("Dynamic HUD import escapes HUD directory: " +
                hud_dir.generic_string());
  }

  slint::interpreter::ComponentCompiler compiler;
  slint::SharedVector<slint::SharedString> includes;
  includes.push_back(slint::SharedString(hud_dir.string().c_str()));
  compiler.set_include_paths(includes);
  compiler.set_style("fluent");

  std::optional<slint::interpreter::ComponentDefinition> definition;
  try {
    definition = compiler.build_from_source(source, hud_file.string());
  } catch (const std::exception& ex) {
    return fail(std::string("Dynamic HUD compile exception: ") + ex.what());
  }
  if (!definition) {
    const std::string diagnostics = formatDiagnostics(compiler.diagnostics());
    return fail(diagnostics.empty() ? "Dynamic HUD compile failed."
                                    : diagnostics);
  }

  try {
    auto handle = definition->create();
    if (!font_file_rel_path.empty()) {
      std::filesystem::path font_abs;
      if (resolveSafeProjectFile(project_root, font_file_rel_path, font_abs) &&
          std::filesystem::is_regular_file(font_abs, ec) && !ec) {
        if (std::optional<slint::SharedString> font_err =
                handle->window().window_handle().register_font_from_path(
                    slint::SharedString(font_abs.string().c_str()))) {
          if (Blunder::getLogSystem() != nullptr) {
            LOG_WARN("[SlintDynamicHud] font '{}' failed: {}",
                     font_abs.generic_string().c_str(), font_err->data());
          }
        }
      }
    }

    const auto props = definition->properties();
    for (const auto& desc : props) {
      const std::string raw_name{std::string_view(desc.property_name)};
      m_impl->declared_properties.insert(raw_name);
      m_impl->property_aliases[normalizePropName(raw_name)] = raw_name;
    }

    Impl* impl = m_impl.get();
    const auto callbacks = definition->callbacks();
    for (const auto& cb : callbacks) {
      const std::string cb_name{std::string_view(cb)};
      handle->set_callback(
          cb_name,
          [impl, cb_name](std::span<const slint::interpreter::Value> args)
              -> slint::interpreter::Value {
            impl->pushEvent(cb_name, stringifyCallbackArg(args));
            return {};
          });
    }

    if (show_window) {
      handle->show();
    }

    m_impl->instance = std::move(handle);
    m_impl->project_root = canonicalNormalized(project_root);
    m_impl->last_error.clear();
    if (was_active) {
      g_active_dynamic_hud = this;
    }
    if (out_error != nullptr) {
      out_error->clear();
    }
    return true;
  } catch (const std::exception& ex) {
    unload();
    return fail(std::string("Dynamic HUD instantiate exception: ") + ex.what());
  }
}

void SlintDynamicHud::unload() {
  if (!m_impl) {
    return;
  }
  if (g_active_dynamic_hud == this) {
    g_active_dynamic_hud = nullptr;
  }
  if (m_impl->instance.has_value()) {
    (*m_impl->instance)->hide();
    m_impl->instance.reset();
  }
  m_impl->project_root.clear();
  m_impl->declared_properties.clear();
  m_impl->property_aliases.clear();
  m_impl->image_cache.clear();
  m_impl->callback_queue.clear();
  m_impl->last_error.clear();
}

bool SlintDynamicHud::isLoaded() const {
  return m_impl && m_impl->instance.has_value();
}

const std::string& SlintDynamicHud::lastError() const {
  return m_impl->last_error;
}

bool SlintDynamicHud::hasProperty(std::string_view name) const {
  if (!isLoaded()) {
    return false;
  }
  return !m_impl->resolvePropertyKey(name).empty();
}

bool SlintDynamicHud::setViewportImage(const slint::Image& image, bool ready) {
  if (!isLoaded()) {
    return false;
  }
  bool wrote_any = false;
  const std::string img_key = m_impl->resolvePropertyKey("viewport-image");
  if (!img_key.empty()) {
    wrote_any =
        (*m_impl->instance)->set_property(img_key,
                                          slint::interpreter::Value(image)) ||
        wrote_any;
  }
  const std::string ready_key =
      m_impl->resolvePropertyKey("viewport-image-ready");
  if (!ready_key.empty()) {
    wrote_any =
        (*m_impl->instance)->set_property(ready_key,
                                          slint::interpreter::Value(ready)) ||
        wrote_any;
  }
  return wrote_any;
}

bool SlintDynamicHud::setBool(std::string_view name, bool value) {
  if (!isLoaded()) {
    return false;
  }
  const std::string key = m_impl->resolvePropertyKey(name);
  if (key.empty()) {
    return false;
  }
  return (*m_impl->instance)
      ->set_property(key, slint::interpreter::Value(value));
}

bool SlintDynamicHud::getBool(std::string_view name, bool& out_value) const {
  if (!isLoaded()) {
    return false;
  }
  const std::string key = m_impl->resolvePropertyKey(name);
  if (key.empty()) {
    return false;
  }
  const auto val = (*m_impl->instance)->get_property(key);
  if (!val) {
    return false;
  }
  const auto b = val->to_bool();
  if (!b) {
    return false;
  }
  out_value = *b;
  return true;
}

bool SlintDynamicHud::setInt(std::string_view name, int value) {
  if (!isLoaded()) {
    return false;
  }
  const std::string key = m_impl->resolvePropertyKey(name);
  if (key.empty()) {
    return false;
  }
  return (*m_impl->instance)
      ->set_property(key, slint::interpreter::Value(value));
}

bool SlintDynamicHud::getInt(std::string_view name, int& out_value) const {
  if (!isLoaded()) {
    return false;
  }
  const std::string key = m_impl->resolvePropertyKey(name);
  if (key.empty()) {
    return false;
  }
  const auto val = (*m_impl->instance)->get_property(key);
  if (!val) {
    return false;
  }
  const auto n = val->to_number();
  if (!n) {
    return false;
  }
  out_value = static_cast<int>(std::llround(*n));
  return true;
}

bool SlintDynamicHud::setFloat(std::string_view name, float value) {
  if (!isLoaded()) {
    return false;
  }
  const std::string key = m_impl->resolvePropertyKey(name);
  if (key.empty()) {
    return false;
  }
  return (*m_impl->instance)
      ->set_property(key,
                     slint::interpreter::Value(static_cast<double>(value)));
}

bool SlintDynamicHud::getFloat(std::string_view name, float& out_value) const {
  if (!isLoaded()) {
    return false;
  }
  const std::string key = m_impl->resolvePropertyKey(name);
  if (key.empty()) {
    return false;
  }
  const auto val = (*m_impl->instance)->get_property(key);
  if (!val) {
    return false;
  }
  const auto n = val->to_number();
  if (!n) {
    return false;
  }
  out_value = static_cast<float>(*n);
  return true;
}

bool SlintDynamicHud::setString(std::string_view name, std::string_view value) {
  if (!isLoaded()) {
    return false;
  }
  const std::string key = m_impl->resolvePropertyKey(name);
  if (key.empty()) {
    return false;
  }
  return (*m_impl->instance)
      ->set_property(key,
                     slint::interpreter::Value(slint::SharedString(value)));
}

bool SlintDynamicHud::getString(std::string_view name,
                                std::string& out_value) const {
  if (!isLoaded()) {
    return false;
  }
  const std::string key = m_impl->resolvePropertyKey(name);
  if (key.empty()) {
    return false;
  }
  const auto val = (*m_impl->instance)->get_property(key);
  if (!val) {
    return false;
  }
  const auto s = val->to_string();
  if (!s) {
    return false;
  }
  out_value.assign(std::string_view(*s));
  return true;
}

bool SlintDynamicHud::setImageFromContentPath(
    std::string_view name, std::string_view content_rel_path) {
  if (!isLoaded()) {
    return false;
  }
  const std::string key = m_impl->resolvePropertyKey(name);
  if (key.empty()) {
    return false;
  }
  if (content_rel_path.empty()) {
    return (*m_impl->instance)
        ->set_property(key, slint::interpreter::Value(slint::Image{}));
  }
  std::filesystem::path abs;
  if (!resolveSafeProjectFile(m_impl->project_root, content_rel_path, abs)) {
    return false;
  }
  const std::string cache_key = abs.generic_string();
  auto it = m_impl->image_cache.find(cache_key);
  if (it == m_impl->image_cache.end()) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(abs, ec) || ec) {
      return false;
    }
    slint::Image loaded;
    try {
      loaded = slint::Image::load_from_path(abs.string().c_str());
    } catch (const std::exception&) {
      return false;
    }
    const auto sz = loaded.size();
    if (sz.width == 0u || sz.height == 0u) {
      return false;
    }
    it = m_impl->image_cache.emplace(cache_key, std::move(loaded)).first;
  }
  return (*m_impl->instance)
      ->set_property(key, slint::interpreter::Value(it->second));
}

bool SlintDynamicHud::pollCallback(CallbackEvent& out_event) {
  if (!isLoaded() || m_impl->callback_queue.empty()) {
    return false;
  }
  out_event = std::move(m_impl->callback_queue.front());
  m_impl->callback_queue.pop_front();
  return true;
}

bool SlintDynamicHud::invokeCallback(std::string_view name,
                                     std::string_view arg) {
  if (!isLoaded()) {
    return false;
  }
  if (arg.empty()) {
    return (*m_impl->instance)->invoke(name, {}).has_value();
  }
  const slint::interpreter::Value v{slint::SharedString(arg)};
  return (*m_impl->instance)
      ->invoke(name, std::span<const slint::interpreter::Value>(&v, 1))
      .has_value();
}

}  // namespace Blunder
