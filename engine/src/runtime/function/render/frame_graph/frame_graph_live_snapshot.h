#pragma once

#include "runtime/core/base/core_export.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "runtime/function/render/frame_graph/frame_graph.h"

namespace Blunder {

/// Device-free bytes-per-pixel helper for FrameGraphFormat (0 for Undefined).
BLUNDER_CORE_API uint32_t frameGraphFormatBytesPerPixel(FrameGraphFormat format);

/// Deterministic device-free VRAM estimate for a FrameGraph resource.
/// Buffers return desc.size; textures account for width*height*depth*layers*
/// samples*bpp and mip chain (~1.33x when mip_count > 1).
BLUNDER_CORE_API uint64_t estimateFrameGraphResourceBytes(FrameGraphResourceShape shape,
                                         const FrameGraphResourceDesc& desc);

/// Per-pass CPU recording timing captured by executor (device-free).
struct FrameGraphPassCpuTiming {
  uint32_t pass_index{0};
  uint32_t submission_index{0};
  uint32_t wave_index{0};
  double cpu_record_ms{0.0};
  bool recorded_in_parallel{false};
};

/// Optional external GPU pass timing sample (from FrameTimingService harvest).
struct FrameGraphPassGpuTiming {
  std::string zone_name;
  double gpu_ms{0.0};
};

struct FrameGraphLivePassEntry {
  uint32_t pass_index{0};
  uint32_t live_order{0};
  std::string name;
  std::string node_id;  // Matches RenderGraphNodeEntry::id when built from asset, else empty.
  FrameGraphQueueKind declared_queue{FrameGraphQueueKind::Graphics};
  FrameGraphQueueKind effective_queue{FrameGraphQueueKind::Graphics};
  uint32_t submission_index{0};
  uint32_t wave_index{0};
  bool sink{false};
  bool allow_parallel_record{true};
  bool recorded_in_parallel{false};
  double cpu_record_ms{0.0};
  bool has_gpu_time{false};
  double gpu_ms{0.0};
  std::vector<uint32_t> read_resources;
  std::vector<uint32_t> written_resources;
};

struct FrameGraphLiveWaveEntry {
  uint32_t submission_index{0};
  uint32_t wave_index{0};
  FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
  bool allow_parallel{false};
  bool dispatched_parallel{false};
  uint32_t pass_count{0};
  double cpu_wave_ms{0.0};
};

struct FrameGraphLiveResourceEntry {
  uint32_t resource_index{0};
  std::string name;
  FrameGraphResourceKind kind{FrameGraphResourceKind::Transient};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphFormat format{FrameGraphFormat::Undefined};
  uint32_t width{0};
  uint32_t height{0};
  uint32_t depth{1};
  uint32_t mip_count{1};
  uint32_t array_layers{1};
  uint32_t sample_count{1};
  uint64_t buffer_size{0};
  bool live{false};
  uint32_t first_pass{0};
  uint32_t last_pass{0};
  uint32_t pool_slot{k_invalid_pool_slot};
  uint32_t alias_group_size{0};
  uint64_t estimated_bytes{0};
};

struct FrameGraphLiveTransientSlotEntry {
  uint32_t slot_index{k_invalid_pool_slot};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphFormat format{FrameGraphFormat::Undefined};
  uint32_t width{0};
  uint32_t height{0};
  uint64_t estimated_bytes{0};
  uint32_t first_use{0};
  uint32_t last_use{0};
  std::vector<uint32_t> resource_indices;
  std::vector<std::string> resource_names;
};

struct FrameGraphLiveSyncEntry {
  uint32_t submission_index{0};
  FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
  uint64_t signal_value{0};
  std::vector<FrameGraphSemaphoreWait> waits;
  uint32_t intra_barrier_count{0};
  uint32_t aliasing_barrier_count{0};
  uint32_t qfot_release_count{0};
  uint32_t qfot_acquire_count{0};
};

struct FrameGraphLivePoolStats {
  uint32_t active_slots{0};
  uint32_t cached_textures{0};
  uint32_t cached_buffers{0};
  uint64_t cache_hits{0};
  uint64_t cache_misses{0};
};

struct FrameGraphLiveSnapshot {
  uint64_t frame_number{0};
  int64_t capture_unix_ms{0};
  bool using_custom_asset{false};
  std::string active_asset_name;
  uint64_t active_asset_generation{0};

  bool dedicated_async_compute{false};
  bool parallel_waves_enabled{false};
  bool parallel_recording_enabled{false};
  uint32_t live_pass_count{0};
  uint32_t culled_pass_count{0};
  uint32_t graphics_submissions{0};
  uint32_t compute_submissions{0};
  uint32_t parallel_waves_dispatched{0};
  uint32_t parallel_passes_recorded{0};
  uint32_t command_buffers_submitted{0};

  uint32_t total_barriers{0};
  uint32_t aliasing_barriers{0};
  uint32_t qfot_barriers{0};
  uint32_t cross_queue_waits{0};

  uint32_t transient_resource_count{0};
  uint32_t transient_slot_count{0};
  uint64_t unaliased_transient_bytes{0};
  uint64_t aliased_transient_bytes{0};
  FrameGraphLivePoolStats pool_stats{};

  double total_cpu_record_ms{0.0};
  bool has_gpu_total{false};
  double total_gpu_ms{0.0};

  std::vector<FrameGraphLivePassEntry> passes;  // Ordered by live_order
  std::vector<FrameGraphLiveWaveEntry> waves;
  std::vector<FrameGraphLiveResourceEntry> resources;
  std::vector<FrameGraphLiveTransientSlotEntry> transient_slots;
  std::vector<FrameGraphLiveSyncEntry> submissions;
};

struct FrameGraphLiveCaptureMetadata {
  uint64_t frame_number{0};
  int64_t capture_unix_ms{0};
  bool using_custom_asset{false};
  std::string active_asset_name;
  uint64_t active_asset_generation{0};
  bool parallel_recording_enabled{false};
  uint32_t parallel_waves_dispatched{0};
  uint32_t parallel_passes_recorded{0};
  uint32_t command_buffers_submitted{0};
  FrameGraphLivePoolStats pool_stats{};
  /// Optional pass_index -> RenderGraphNodeEntry::id map from RenderGraphCompiler.
  std::unordered_map<uint32_t, std::string> pass_to_node_id;
  /// Per-pass CPU record times (empty if timing was disabled).
  std::vector<FrameGraphPassCpuTiming> pass_cpu_timings;
  /// Harvested real GPU zone timings (empty if unavailable).
  std::vector<FrameGraphPassGpuTiming> gpu_zone_timings;
  bool has_gpu_total{false};
  double total_gpu_ms{0.0};
};

/// Maps a FrameGraph pass debug name to its exact GpuTimestampZone name if
/// instrumented, or returns nullptr when the pass has no hardware timestamp.
BLUNDER_CORE_API const char* mapPassNameToGpuTimestampZone(std::string_view pass_name);

/// Builds a complete device-free FrameGraphLiveSnapshot from a compiled/planned
/// FrameGraph plus capture metadata. Matches GPU zone names strictly by exact
/// pass/zone name mapping (never invents GPU timing for unmatched passes).
BLUNDER_CORE_API FrameGraphLiveSnapshot buildFrameGraphLiveSnapshot(
    const FrameGraph& graph, const FrameGraphLiveCaptureMetadata& meta);

/// Thread-safe single-producer / multi-consumer snapshot mailbox.
class BLUNDER_CORE_API FrameGraphLiveSnapshotStore final {
 public:
  void setCaptureEnabled(bool enabled) {
    m_capture_enabled.store(enabled, std::memory_order_release);
  }
  bool isCaptureEnabled() const {
    return m_capture_enabled.load(std::memory_order_acquire);
  }

  void publish(std::shared_ptr<const FrameGraphLiveSnapshot> snapshot);
  std::shared_ptr<const FrameGraphLiveSnapshot> latest(
      uint64_t* out_sequence = nullptr) const;
  uint64_t sequence() const {
    return m_sequence.load(std::memory_order_acquire);
  }
  void clear();

 private:
  std::atomic<bool> m_capture_enabled{false};
  std::atomic<uint64_t> m_sequence{0};
  mutable std::mutex m_mutex;
  std::shared_ptr<const FrameGraphLiveSnapshot> m_latest;
};

}  // namespace Blunder
