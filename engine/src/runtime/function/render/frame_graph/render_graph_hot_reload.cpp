#include "runtime/function/render/frame_graph/render_graph_hot_reload.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph core must remain device-free and must not include vulkan.h"
#endif

#include <algorithm>
#include <cctype>
#include <fstream>
#include <mutex>
#include <sstream>
#include <system_error>
#include <unordered_set>

#if defined(BLUNDER_HAS_EFSW)
#include <efsw/efsw.hpp>
#endif

namespace Blunder {
namespace {

constexpr auto k_debounce_duration = std::chrono::milliseconds(150);

bool readTextFile(const std::filesystem::path& path, std::string& out_text,
                  std::string& out_error) {
  std::ifstream ifs(path, std::ios::binary);
  if (!ifs.is_open()) {
    out_error = "Failed to open file: " + path.string();
    return false;
  }
  std::ostringstream oss;
  oss << ifs.rdbuf();
  if (!ifs.good() && !ifs.eof()) {
    out_error = "Failed reading file: " + path.string();
    return false;
  }
  out_text = oss.str();
  return true;
}

std::filesystem::file_time_type queryWriteTime(const std::filesystem::path& p,
                                               uintmax_t& out_size,
                                               bool& out_exists) {
  std::error_code ec;
  out_exists = std::filesystem::exists(p, ec) && !ec;
  if (!out_exists) {
    out_size = 0;
    return {};
  }
  out_size = std::filesystem::file_size(p, ec);
  if (ec) out_size = 0;
  const auto wt = std::filesystem::last_write_time(p, ec);
  return ec ? std::filesystem::file_time_type{} : wt;
}

std::string pathToUtf8String(const std::filesystem::path& path) {
  const std::u8string u8 = path.lexically_normal().generic_u8string();
  return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::filesystem::path normalizePathForCompare(const std::filesystem::path& p) {
  std::error_code ec;
  std::filesystem::path abs = std::filesystem::absolute(p, ec);
  if (ec) abs = p;
  ec.clear();
  std::filesystem::path wc = std::filesystem::weakly_canonical(abs, ec);
  if (ec) wc = abs.lexically_normal();
  else wc = wc.lexically_normal();
  return wc;
}

bool pathsMatchNormalized(const std::filesystem::path& a,
                          const std::filesystem::path& b) {
  if (a.empty() || b.empty()) return false;
#if defined(_WIN32)
  std::string sa = pathToUtf8String(a);
  std::string sb = pathToUtf8String(b);
  std::transform(sa.begin(), sa.end(), sa.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  std::transform(sb.begin(), sb.end(), sb.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return sa == sb;
#else
  return pathToUtf8String(a) == pathToUtf8String(b);
#endif
}

std::filesystem::path resolveShaderPath(
    const std::filesystem::path& base_dir, const std::string& shader_path) {
  const std::filesystem::path sp = pathFromUtf8(shader_path);
  if (sp.is_absolute()) {
    return normalizePathForCompare(sp);
  }
  std::error_code ec;
  if (!base_dir.empty()) {
    const std::filesystem::path rel = normalizePathForCompare(base_dir) / sp;
    if (std::filesystem::exists(rel, ec) && !ec) {
      return normalizePathForCompare(rel);
    }
  }
  ec.clear();
  if (std::filesystem::exists(sp, ec) && !ec) {
    return normalizePathForCompare(sp);
  }
  if (!base_dir.empty()) {
    return normalizePathForCompare(normalizePathForCompare(base_dir) / sp);
  }
  return normalizePathForCompare(sp);
}

}  // namespace

struct RenderGraphHotReloadManager::EfswBridge
#if defined(BLUNDER_HAS_EFSW)
    final : public efsw::FileWatchListener
#endif
{
#if defined(BLUNDER_HAS_EFSW)
  explicit EfswBridge(RenderGraphHotReloadManager* owner) : m_owner(owner) {}

  void syncWatchesLocked(const std::vector<std::filesystem::path>& dirs) {
    std::vector<std::string> desired;
    desired.reserve(dirs.size());
    std::unordered_set<std::string> seen;
    for (const auto& d : dirs) {
      if (d.empty()) continue;
      std::error_code ec;
      if (!std::filesystem::exists(d, ec) || ec) continue;
      const std::string key = pathToUtf8String(d);
      if (seen.insert(key).second) {
        desired.push_back(key);
      }
    }
    if (desired == m_watched_dirs && m_watching) {
      return;
    }
    for (efsw::WatchID wid : m_watch_ids) {
      if (wid >= 0) {
        m_watcher.removeWatch(wid);
      }
    }
    m_watch_ids.clear();
    m_watched_dirs.clear();
    for (const std::string& dir_utf8 : desired) {
      const efsw::WatchID wid = m_watcher.addWatch(dir_utf8, this, false);
      if (wid >= 0) {
        m_watch_ids.push_back(wid);
        m_watched_dirs.push_back(dir_utf8);
      }
    }
    if (!m_watch_ids.empty() && !m_watcher_started) {
      m_watcher.watch();
      m_watcher_started = true;
    }
    m_watching = !m_watch_ids.empty();
  }

  static std::vector<std::filesystem::path> collectParentDirs(
      const std::filesystem::path& graph_path,
      const std::vector<std::filesystem::path>& shader_paths) {
    std::vector<std::filesystem::path> dirs;
    if (!graph_path.empty()) {
      const auto abs_g = normalizePathForCompare(graph_path);
      if (!abs_g.parent_path().empty()) {
        dirs.push_back(abs_g.parent_path());
      }
    }
    for (const auto& sp : shader_paths) {
      if (!sp.empty()) {
        const auto abs_s = normalizePathForCompare(sp);
        if (!abs_s.parent_path().empty()) {
          dirs.push_back(abs_s.parent_path());
        }
      }
    }
    return dirs;
  }

  void start(const std::filesystem::path& graph_path,
             const std::vector<std::filesystem::path>& shader_paths) {
    stop();
    if (graph_path.empty() && shader_paths.empty()) return;
    std::vector<std::filesystem::path> norm_shaders;
    norm_shaders.reserve(shader_paths.size());
    for (const auto& sp : shader_paths) {
      norm_shaders.push_back(normalizePathForCompare(sp));
    }
    const std::filesystem::path norm_graph =
        graph_path.empty() ? std::filesystem::path{}
                           : normalizePathForCompare(graph_path);
    const std::vector<std::filesystem::path> dirs =
        collectParentDirs(norm_graph, norm_shaders);
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      m_graph_path = norm_graph;
      m_shader_paths = std::move(norm_shaders);
    }
    syncWatchesLocked(dirs);
  }

  void updatePaths(const std::filesystem::path& graph_path,
                   const std::vector<std::filesystem::path>& shader_paths) {
    const std::filesystem::path norm_graph =
        graph_path.empty() ? std::filesystem::path{}
                           : normalizePathForCompare(graph_path);
    std::vector<std::filesystem::path> norm_shaders;
    norm_shaders.reserve(shader_paths.size());
    for (const auto& sp : shader_paths) {
      norm_shaders.push_back(normalizePathForCompare(sp));
    }
    const std::vector<std::filesystem::path> dirs =
        collectParentDirs(norm_graph, norm_shaders);
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      m_graph_path = norm_graph;
      m_shader_paths = std::move(norm_shaders);
    }
    if (m_watching) {
      syncWatchesLocked(dirs);
    }
  }

  void stop() {
    for (efsw::WatchID wid : m_watch_ids) {
      if (wid >= 0) {
        m_watcher.removeWatch(wid);
      }
    }
    m_watch_ids.clear();
    m_watched_dirs.clear();
    m_watching = false;
  }

  void handleFileAction(efsw::WatchID, const std::string& dir,
                        const std::string& filename, efsw::Action,
                        const std::string&) override {
    const std::filesystem::path changed =
        normalizePathForCompare(pathFromUtf8(dir) / pathFromUtf8(filename));
    bool hit = false;
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      if (pathsMatchNormalized(changed, m_graph_path)) {
        hit = true;
      } else {
        for (const auto& sp : m_shader_paths) {
          if (pathsMatchNormalized(changed, sp)) {
            hit = true;
            break;
          }
        }
      }
    }
    if (hit && m_owner) {
      const int64_t now_ns =
          std::chrono::steady_clock::now().time_since_epoch().count();
      m_owner->m_last_event_time_ns.store(now_ns, std::memory_order_release);
      m_owner->m_watch_dirty.store(true, std::memory_order_release);
    }
  }

  RenderGraphHotReloadManager* m_owner{nullptr};
  std::mutex m_mutex;
  std::filesystem::path m_graph_path;
  std::vector<std::filesystem::path> m_shader_paths;
  std::vector<std::string> m_watched_dirs;
  std::vector<efsw::WatchID> m_watch_ids;
  efsw::FileWatcher m_watcher;
  bool m_watcher_started{false};
  bool m_watching{false};
#else
  explicit EfswBridge(RenderGraphHotReloadManager*) {}
  void start(const std::filesystem::path&,
             const std::vector<std::filesystem::path>&) {}
  void updatePaths(const std::filesystem::path&,
                   const std::vector<std::filesystem::path>&) {}
  void stop() {}
#endif
};

RenderGraphHotReloadManager::RenderGraphHotReloadManager()
    : m_efsw(std::make_unique<EfswBridge>(this)) {}

RenderGraphHotReloadManager::~RenderGraphHotReloadManager() { stopWatching(); }

void RenderGraphHotReloadManager::startEfswWatch() {
  std::vector<std::filesystem::path> shaders;
  shaders.reserve(m_watched_shaders.size());
  for (const auto& ws : m_watched_shaders) shaders.push_back(ws.path);
  if (m_efsw) {
    m_efsw->start(m_watched_graph_path, shaders);
  }
}

void RenderGraphHotReloadManager::stopWatching() {
  if (m_efsw) {
    m_efsw->stop();
  }
  m_watch_dirty.store(false, std::memory_order_release);
}

void RenderGraphHotReloadManager::reset() {
  stopWatching();
  m_active_asset.reset();
  m_active_generation = 0;
  m_watched_graph_path.clear();
  m_in_memory_text.clear();
  m_in_memory_base_dir.clear();
  m_graph_stamp = WatchedFileStamp{};
  m_watched_shaders.clear();
  m_last_diagnostics.clear();
  m_last_reload_ok = false;
  m_has_attempted_reload = false;
  m_last_reload_unix_ms = 0;
  m_reload_success_count = 0;
  m_fallback_count = 0;
  {
    std::lock_guard<std::mutex> lock(m_runtime_status_mutex);
    m_runtime_fallback_active = false;
    m_runtime_fallback_count = 0;
    m_runtime_fallback_diagnostics.clear();
  }
}

void RenderGraphHotReloadManager::clearRuntimeBuildStatus() {
  std::lock_guard<std::mutex> lock(m_runtime_status_mutex);
  m_runtime_fallback_active = false;
  m_runtime_fallback_diagnostics.clear();
}

void RenderGraphHotReloadManager::reportRuntimeBuildSucceeded() {
  std::lock_guard<std::mutex> lock(m_runtime_status_mutex);
  m_runtime_fallback_active = false;
  m_runtime_fallback_diagnostics.clear();
}

void RenderGraphHotReloadManager::reportRuntimeBuildFallback(
    std::vector<RenderGraphDiagnostic> diagnostics) {
  std::lock_guard<std::mutex> lock(m_runtime_status_mutex);
  if (!m_runtime_fallback_active) {
    ++m_runtime_fallback_count;
  }
  m_runtime_fallback_active = true;
  m_runtime_fallback_diagnostics = std::move(diagnostics);
}

bool RenderGraphHotReloadManager::runtimeFallbackActive() const {
  std::lock_guard<std::mutex> lock(m_runtime_status_mutex);
  return m_runtime_fallback_active;
}

uint64_t RenderGraphHotReloadManager::runtimeFallbackCount() const {
  std::lock_guard<std::mutex> lock(m_runtime_status_mutex);
  return m_runtime_fallback_count;
}

std::vector<RenderGraphDiagnostic>
RenderGraphHotReloadManager::runtimeFallbackDiagnostics() const {
  std::lock_guard<std::mutex> lock(m_runtime_status_mutex);
  return m_runtime_fallback_diagnostics;
}

void RenderGraphHotReloadManager::refreshFileStamps() {
  std::filesystem::path shader_base_dir;
  if (!m_watched_graph_path.empty()) {
    m_graph_stamp.path = m_watched_graph_path;
    m_graph_stamp.last_write_time = queryWriteTime(
        m_watched_graph_path, m_graph_stamp.file_size, m_graph_stamp.exists);
    shader_base_dir = normalizePathForCompare(m_watched_graph_path).parent_path();
  } else {
    shader_base_dir = m_in_memory_base_dir;
  }
  m_watched_shaders.clear();
  std::vector<std::filesystem::path> shader_paths;
  if (m_active_asset.has_value()) {
    for (const auto& n : m_active_asset->nodes) {
      if (!n.enabled) continue;
      if (n.type != "CustomComputePass" && n.type != "CustomFullscreenPass") {
        continue;
      }
      const RenderGraphParamValue* sp = n.findParam("shader_path");
      if (!sp || sp->type != RenderGraphParamType::String ||
          sp->string_val.empty()) {
        continue;
      }
      WatchedFileStamp st{};
      st.path = resolveShaderPath(shader_base_dir, sp->string_val);
      st.last_write_time = queryWriteTime(st.path, st.file_size, st.exists);
      shader_paths.push_back(st.path);
      m_watched_shaders.push_back(std::move(st));
    }
  }
  if (m_efsw) {
    m_efsw->updatePaths(m_watched_graph_path, shader_paths);
  }
}

bool RenderGraphHotReloadManager::anyFileChanged() const {
  if (!m_watched_graph_path.empty()) {
    uintmax_t sz = 0;
    bool ex = false;
    const auto wt = queryWriteTime(m_watched_graph_path, sz, ex);
    if (ex != m_graph_stamp.exists || sz != m_graph_stamp.file_size ||
        wt != m_graph_stamp.last_write_time) {
      return true;
    }
  }
  for (const auto& ws : m_watched_shaders) {
    uintmax_t ssz = 0;
    bool sex = false;
    const auto swt = queryWriteTime(ws.path, ssz, sex);
    if (sex != ws.exists || ssz != ws.file_size || swt != ws.last_write_time) {
      return true;
    }
  }
  return false;
}

bool RenderGraphHotReloadManager::tryApplyCandidate(
    std::string_view text, const FrameGraphNodeRegistry& registry,
    const RenderGraphBuildInputs& validation_inputs,
    const FrameGraphCompileOptions& compile_options) {
  m_has_attempted_reload = true;
  m_last_reload_unix_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count();
  std::vector<RenderGraphDiagnostic> diags;
  RenderGraphAsset candidate{};
  if (!parseRenderGraphAsset(text, candidate, diags)) {
    m_last_diagnostics = std::move(diags);
    m_last_reload_ok = false;
    ++m_fallback_count;
    if (!m_active_asset.has_value()) {
      clearRuntimeBuildStatus();
    }
    return false;
  }

  if (!validateRenderGraphAsset(candidate, registry, diags)) {
    m_last_diagnostics = std::move(diags);
    m_last_reload_ok = false;
    ++m_fallback_count;
    if (!m_active_asset.has_value()) {
      clearRuntimeBuildStatus();
    }
    return false;
  }

  const uint64_t staging_gen = m_next_staging_generation++;
  RenderGraphBuildInputs stage_inputs = validation_inputs;
  stage_inputs.staging_generation = staging_gen;
  stage_inputs.reuse_active_custom_passes = false;
  stage_inputs.defer_commit_custom_passes = true;
  if (stage_inputs.asset_base_dir.empty()) {
    if (!m_watched_graph_path.empty()) {
      stage_inputs.asset_base_dir =
          normalizePathForCompare(m_watched_graph_path).parent_path();
    } else if (!m_in_memory_base_dir.empty()) {
      stage_inputs.asset_base_dir = m_in_memory_base_dir;
    }
  }

  FrameGraph staging_graph;
  RenderGraphCompileOutput compiled = RenderGraphCompiler::buildAndCompile(
      staging_graph, candidate, registry, stage_inputs, compile_options);
  if (!compiled.ok) {
    if (stage_inputs.custom_pass_runtime != nullptr) {
      stage_inputs.custom_pass_runtime->discardPreparedPasses(staging_gen);
    }
    m_last_diagnostics = std::move(compiled.diagnostics);
    m_last_reload_ok = false;
    ++m_fallback_count;
    if (!m_active_asset.has_value()) {
      clearRuntimeBuildStatus();
    }
    return false;
  }

  if (stage_inputs.custom_pass_runtime != nullptr) {
    stage_inputs.custom_pass_runtime->commitPreparedPasses(staging_gen);
  }

  m_active_asset = std::move(candidate);
  m_active_generation = staging_gen;
  m_last_diagnostics.clear();
  m_last_reload_ok = true;
  ++m_reload_success_count;
  clearRuntimeBuildStatus();
  refreshFileStamps();
  return true;
}

bool RenderGraphHotReloadManager::loadFromText(
    std::string_view text, const FrameGraphNodeRegistry& registry,
    const RenderGraphBuildInputs& validation_inputs,
    const FrameGraphCompileOptions& compile_options) {
  return tryApplyCandidate(text, registry, validation_inputs, compile_options);
}

bool RenderGraphHotReloadManager::loadFromTextWithBaseDir(
    std::string_view text, const std::filesystem::path& base_dir,
    const FrameGraphNodeRegistry& registry,
    const RenderGraphBuildInputs& validation_inputs,
    const FrameGraphCompileOptions& compile_options) {
  stopWatching();
  m_watched_graph_path.clear();
  m_watched_shaders.clear();
  m_graph_stamp = WatchedFileStamp{};
  m_in_memory_text = std::string(text);
  m_in_memory_base_dir = base_dir.empty() ? std::filesystem::path{}
                                          : normalizePathForCompare(base_dir);
  RenderGraphBuildInputs stage_inputs = validation_inputs;
  if (!m_in_memory_base_dir.empty()) {
    stage_inputs.asset_base_dir = m_in_memory_base_dir;
  }
  const bool ok =
      tryApplyCandidate(text, registry, stage_inputs, compile_options);
  refreshFileStamps();
  startEfswWatch();
  return ok;
}

bool RenderGraphHotReloadManager::watchFile(
    const std::filesystem::path& graph_path,
    const FrameGraphNodeRegistry& registry,
    const RenderGraphBuildInputs& validation_inputs,
    const FrameGraphCompileOptions& compile_options) {
  m_in_memory_text.clear();
  m_in_memory_base_dir.clear();
  m_watched_graph_path =
      graph_path.empty() ? std::filesystem::path{}
                         : normalizePathForCompare(graph_path);
  const bool ok = reloadNow(registry, validation_inputs, compile_options);
  refreshFileStamps();
  startEfswWatch();
  return ok;
}

bool RenderGraphHotReloadManager::reloadNow(
    const FrameGraphNodeRegistry& registry,
    const RenderGraphBuildInputs& validation_inputs,
    const FrameGraphCompileOptions& compile_options) {
  m_watch_dirty.store(false, std::memory_order_release);
  if (m_watched_graph_path.empty()) {
    if (!m_in_memory_text.empty()) {
      const bool ok = tryApplyCandidate(m_in_memory_text, registry,
                                        validation_inputs, compile_options);
      refreshFileStamps();
      return ok;
    }
    m_has_attempted_reload = true;
    m_last_reload_unix_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch())
            .count();
    RenderGraphDiagnostic d{};
    d.code = RenderGraphDiagCode::FileReadError;
    d.severity = RenderGraphDiagSeverity::Error;
    d.message = "No render graph file path configured";
    m_last_diagnostics = {d};
    m_last_reload_ok = false;
    ++m_fallback_count;
    return false;
  }

  std::string text;
  std::string err;
  if (!readTextFile(m_watched_graph_path, text, err)) {
    m_has_attempted_reload = true;
    m_last_reload_unix_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch())
            .count();
    RenderGraphDiagnostic d{};
    d.code = RenderGraphDiagCode::FileReadError;
    d.severity = RenderGraphDiagSeverity::Error;
    d.message = std::move(err);
    m_last_diagnostics = {d};
    m_last_reload_ok = false;
    ++m_fallback_count;
    return false;
  }

  const bool ok =
      tryApplyCandidate(text, registry, validation_inputs, compile_options);
  refreshFileStamps();
  return ok;
}

bool RenderGraphHotReloadManager::pollAndReloadIfChanged(
    const FrameGraphNodeRegistry& registry,
    const RenderGraphBuildInputs& validation_inputs,
    const FrameGraphCompileOptions& compile_options) {
  const bool efsw_dirty = m_watch_dirty.load(std::memory_order_acquire);
  if (efsw_dirty) {
    const int64_t last_ns =
        m_last_event_time_ns.load(std::memory_order_acquire);
    const auto last_tp = std::chrono::steady_clock::time_point(
        std::chrono::steady_clock::duration(last_ns));
    const auto elapsed = std::chrono::steady_clock::now() - last_tp;
    if (elapsed < k_debounce_duration) {
      return false;
    }
    return reloadNow(registry, validation_inputs, compile_options);
  }
  if (anyFileChanged()) {
    return reloadNow(registry, validation_inputs, compile_options);
  }
  return false;
}

}  // namespace Blunder
