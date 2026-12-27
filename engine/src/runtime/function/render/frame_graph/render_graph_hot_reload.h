#pragma once

#include "runtime/core/base/core_export.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/function/render/frame_graph/render_graph_compiler.h"

namespace Blunder {

inline std::filesystem::path pathFromUtf8(std::string_view utf8) {
  return std::filesystem::path(std::u8string_view(
      reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
}

class BLUNDER_CORE_API RenderGraphHotReloadManager final {
 public:
  RenderGraphHotReloadManager();
  ~RenderGraphHotReloadManager();
  RenderGraphHotReloadManager(const RenderGraphHotReloadManager&) = delete;
  RenderGraphHotReloadManager& operator=(const RenderGraphHotReloadManager&) =
      delete;

  bool loadFromText(std::string_view text,
                    const FrameGraphNodeRegistry& registry,
                    const RenderGraphBuildInputs& validation_inputs,
                    const FrameGraphCompileOptions& compile_options = {});

  bool loadFromTextWithBaseDir(
      std::string_view text, const std::filesystem::path& base_dir,
      const FrameGraphNodeRegistry& registry,
      const RenderGraphBuildInputs& validation_inputs,
      const FrameGraphCompileOptions& compile_options = {});

  bool watchFile(const std::filesystem::path& graph_path,
                 const FrameGraphNodeRegistry& registry,
                 const RenderGraphBuildInputs& validation_inputs,
                 const FrameGraphCompileOptions& compile_options = {});
  void stopWatching();
  void reset();

  bool reloadNow(const FrameGraphNodeRegistry& registry,
                 const RenderGraphBuildInputs& validation_inputs,
                 const FrameGraphCompileOptions& compile_options = {});

  /// Checks efsw dirty flag and file mtime/size for both the .rendergraph asset
  /// and all referenced .slang shader files. Returns true iff a reload ran and
  /// succeeded; on failure retains the last known-good asset & runtime handles.
  bool pollAndReloadIfChanged(
      const FrameGraphNodeRegistry& registry,
      const RenderGraphBuildInputs& validation_inputs,
      const FrameGraphCompileOptions& compile_options = {});

  bool hasActiveAsset() const { return m_active_asset.has_value(); }
  const RenderGraphAsset* activeAsset() const {
    return m_active_asset.has_value() ? &(*m_active_asset) : nullptr;
  }
  uint64_t activeGeneration() const { return m_active_generation; }
  bool lastReloadSucceeded() const { return m_last_reload_ok; }
  bool hasAttemptedReload() const { return m_has_attempted_reload; }
  int64_t lastReloadUnixMs() const { return m_last_reload_unix_ms; }
  uint64_t reloadSuccessCount() const { return m_reload_success_count; }
  uint64_t fallbackCount() const { return m_fallback_count; }
  const std::vector<RenderGraphDiagnostic>& lastDiagnostics() const {
    return m_last_diagnostics;
  }

  /// Thread-safe runtime build outcome reported by RenderSystem when compiling
  /// and validating external accesses for the active asset each frame.
  void clearRuntimeBuildStatus();
  void reportRuntimeBuildSucceeded();
  void reportRuntimeBuildFallback(
      std::vector<RenderGraphDiagnostic> diagnostics);
  bool runtimeFallbackActive() const;
  uint64_t runtimeFallbackCount() const;
  std::vector<RenderGraphDiagnostic> runtimeFallbackDiagnostics() const;

  const std::filesystem::path& watchedPath() const {
    return m_watched_graph_path;
  }

 private:
  struct EfswBridge;

  struct WatchedFileStamp {
    std::filesystem::path path;
    std::filesystem::file_time_type last_write_time{};
    uintmax_t file_size{0};
    bool exists{false};
  };

  void refreshFileStamps();
  bool anyFileChanged() const;
  bool tryApplyCandidate(std::string_view text,
                         const FrameGraphNodeRegistry& registry,
                         const RenderGraphBuildInputs& validation_inputs,
                         const FrameGraphCompileOptions& compile_options);
  void startEfswWatch();

  std::optional<RenderGraphAsset> m_active_asset;
  uint64_t m_active_generation{0};
  uint64_t m_next_staging_generation{1};
  std::filesystem::path m_watched_graph_path;
  std::string m_in_memory_text;
  std::filesystem::path m_in_memory_base_dir;
  WatchedFileStamp m_graph_stamp{};
  std::vector<WatchedFileStamp> m_watched_shaders;
  std::vector<RenderGraphDiagnostic> m_last_diagnostics;
  bool m_last_reload_ok{false};
  bool m_has_attempted_reload{false};
  int64_t m_last_reload_unix_ms{0};
  uint64_t m_reload_success_count{0};
  uint64_t m_fallback_count{0};

  std::atomic<bool> m_watch_dirty{false};
  std::atomic<int64_t> m_last_event_time_ns{0};

  mutable std::mutex m_runtime_status_mutex;
  bool m_runtime_fallback_active{false};
  uint64_t m_runtime_fallback_count{0};
  std::vector<RenderGraphDiagnostic> m_runtime_fallback_diagnostics;

  // Must remain the last member so EfswBridge stops/joins before other state
  // accessed by handleFileAction() is destroyed.
  std::unique_ptr<EfswBridge> m_efsw;
};

}  // namespace Blunder
