#include "runtime/function/render/frame_graph/frame_graph_live_snapshot.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph core must remain device-free and must not include vulkan.h"
#endif

#include <algorithm>
#include <string_view>
#include <unordered_map>

namespace Blunder {
namespace {

struct GpuZoneMapEntry {
  std::string_view pass_name;
  const char* zone_name;
};

constexpr GpuZoneMapEntry k_gpu_zone_map[] = {
    {"viewport.gbuffer", "viewport.gbuffer"},
    {"viewport.lighting", "viewport.lighting"},
    {"viewport.scene", "viewport.scene"},
    {"viewport.ssao_composite", "viewport.ssao"},
    {"viewport.volumetric_fog", "viewport.volumetric_fog"},
    {"viewport.copy", "viewport.copy"},
    {"viewport.shadow", "shadow"},
    {"viewport.cull", "cull"},
    {"viewport.froxel_fill", "froxel"},
};

uint64_t packWaveKey(uint32_t submission_index, uint32_t wave_index) {
  return (static_cast<uint64_t>(submission_index) << 32u) |
         static_cast<uint64_t>(wave_index);
}

}  // namespace

uint32_t frameGraphFormatBytesPerPixel(FrameGraphFormat format) {
  switch (format) {
    case FrameGraphFormat::Undefined:
      return 0u;
    case FrameGraphFormat::R8_UNORM:
    case FrameGraphFormat::R8_UINT:
      return 1u;
    case FrameGraphFormat::R16_SFLOAT:
    case FrameGraphFormat::R16_UINT:
      return 2u;
    case FrameGraphFormat::R8G8B8A8_UNORM:
    case FrameGraphFormat::R8G8B8A8_SRGB:
    case FrameGraphFormat::D32_SFLOAT:
    case FrameGraphFormat::R32_SFLOAT:
    case FrameGraphFormat::R32_UINT:
    case FrameGraphFormat::D24_UNORM_S8_UINT:
      return 4u;
    case FrameGraphFormat::R16G16B16A16_SFLOAT:
      return 8u;
  }
  return 0u;
}

uint64_t estimateFrameGraphResourceBytes(FrameGraphResourceShape shape,
                                         const FrameGraphResourceDesc& desc) {
  if (shape == FrameGraphResourceShape::Buffer) {
    return desc.size;
  }
  const uint64_t bpp = frameGraphFormatBytesPerPixel(desc.format);
  if (bpp == 0u) {
    return 0u;
  }
  const uint64_t w = desc.width > 0u ? desc.width : 1u;
  const uint64_t h = desc.height > 0u ? desc.height : 1u;
  const uint64_t d = desc.depth > 0u ? desc.depth : 1u;
  const uint64_t layers = desc.array_layers > 0u ? desc.array_layers : 1u;
  const uint64_t samples = desc.sample_count > 0u ? desc.sample_count : 1u;
  uint64_t bytes = w * h * d * layers * samples * bpp;
  if (desc.mip_count > 1u) {
    // Standard geometric approximation for a full or partial mip chain.
    bytes = (bytes * 4u) / 3u;
  }
  return bytes;
}

const char* mapPassNameToGpuTimestampZone(std::string_view pass_name) {
  for (const auto& entry : k_gpu_zone_map) {
    if (entry.pass_name == pass_name) {
      return entry.zone_name;
    }
  }
  return nullptr;
}

FrameGraphLiveSnapshot buildFrameGraphLiveSnapshot(
    const FrameGraph& graph, const FrameGraphLiveCaptureMetadata& meta) {
  FrameGraphLiveSnapshot snap{};
  snap.frame_number = meta.frame_number;
  snap.capture_unix_ms = meta.capture_unix_ms;
  snap.using_custom_asset = meta.using_custom_asset;
  snap.active_asset_name = meta.active_asset_name;
  snap.active_asset_generation = meta.active_asset_generation;

  snap.dedicated_async_compute = graph.dedicatedAsyncComputeEnabled();
  snap.parallel_waves_enabled = graph.enableParallelWaves();
  snap.parallel_recording_enabled = meta.parallel_recording_enabled;
  snap.parallel_waves_dispatched = meta.parallel_waves_dispatched;
  snap.parallel_passes_recorded = meta.parallel_passes_recorded;
  snap.command_buffers_submitted = meta.command_buffers_submitted;
  snap.pool_stats = meta.pool_stats;
  snap.has_gpu_total = meta.has_gpu_total;
  snap.total_gpu_ms = meta.has_gpu_total ? meta.total_gpu_ms : 0.0;

  std::unordered_map<uint32_t, const FrameGraphPassCpuTiming*> cpu_by_pass;
  cpu_by_pass.reserve(meta.pass_cpu_timings.size());
  for (const auto& t : meta.pass_cpu_timings) {
    cpu_by_pass[t.pass_index] = &t;
  }

  std::unordered_map<std::string_view, double> gpu_by_zone;
  gpu_by_zone.reserve(meta.gpu_zone_timings.size());
  for (const auto& g : meta.gpu_zone_timings) {
    gpu_by_zone[g.zone_name] = g.gpu_ms;
  }

  const auto& live_passes = graph.livePasses();
  snap.live_pass_count = static_cast<uint32_t>(live_passes.size());
  const uint32_t total_passes = graph.passCount();
  snap.culled_pass_count =
      total_passes >= snap.live_pass_count ? (total_passes - snap.live_pass_count)
                                           : 0u;

  std::unordered_map<uint64_t, size_t> wave_lookup;
  const auto& subs = graph.submissions();
  snap.submissions.reserve(subs.size());
  for (const auto& sub : subs) {
    if (sub.queue == FrameGraphQueueKind::AsyncCompute) {
      ++snap.compute_submissions;
    } else {
      ++snap.graphics_submissions;
    }
    FrameGraphLiveSyncEntry sync_entry{};
    sync_entry.submission_index = sub.submission_index;
    sync_entry.queue = sub.queue;
    sync_entry.signal_value = sub.signal_value;
    sync_entry.waits = sub.waits;
    snap.cross_queue_waits += static_cast<uint32_t>(sub.waits.size());
    for (const auto& b : sub.release_barriers) {
      if (b.qfot == FrameGraphQfotKind::Release) {
        ++sync_entry.qfot_release_count;
      } else if (b.qfot == FrameGraphQfotKind::Acquire) {
        ++sync_entry.qfot_acquire_count;
      }
      if (b.aliasing) {
        ++sync_entry.aliasing_barrier_count;
      }
    }
    snap.submissions.push_back(std::move(sync_entry));

    for (const auto& wave : sub.waves) {
      FrameGraphLiveWaveEntry w{};
      w.submission_index = sub.submission_index;
      w.wave_index = wave.wave_index;
      w.queue = wave.queue;
      w.allow_parallel = wave.allow_parallel;
      w.pass_count = static_cast<uint32_t>(wave.passes.size());
      w.dispatched_parallel = meta.parallel_recording_enabled &&
                              wave.allow_parallel && wave.passes.size() > 1u &&
                              meta.pass_cpu_timings.empty() &&
                              meta.parallel_waves_dispatched > 0u;
      const size_t idx = snap.waves.size();
      wave_lookup[packWaveKey(sub.submission_index, wave.wave_index)] = idx;
      snap.waves.push_back(w);
    }
  }

  for (const auto& b : graph.barriers()) {
    ++snap.total_barriers;
    if (b.aliasing) {
      ++snap.aliasing_barriers;
    }
    if (b.qfot != FrameGraphQfotKind::None) {
      ++snap.qfot_barriers;
    }
    if (b.qfot == FrameGraphQfotKind::Release) {
      // Attributed to its source submission via sub.release_barriers above.
      continue;
    }
    const uint32_t sub_idx =
        b.before.valid() ? graph.passSubmissionIndex(b.before)
                         : (b.after.valid() ? graph.passSubmissionIndex(b.after)
                                            : ~0u);
    if (sub_idx < snap.submissions.size()) {
      FrameGraphLiveSyncEntry& se = snap.submissions[sub_idx];
      if (b.qfot == FrameGraphQfotKind::Acquire) {
        ++se.qfot_acquire_count;
      } else if (b.aliasing) {
        ++se.aliasing_barrier_count;
      } else {
        ++se.intra_barrier_count;
      }
    }
  }

  snap.passes.reserve(live_passes.size());
  for (size_t i = 0; i < live_passes.size(); ++i) {
    const FrameGraphPassHandle ph = live_passes[i];
    FrameGraphLivePassEntry pe{};
    pe.pass_index = ph.index;
    pe.live_order = static_cast<uint32_t>(i);
    pe.name = graph.passName(ph);
    auto node_it = meta.pass_to_node_id.find(ph.index);
    if (node_it != meta.pass_to_node_id.end()) {
      pe.node_id = node_it->second;
    }
    pe.declared_queue = graph.passQueue(ph);
    pe.effective_queue = graph.effectivePassQueue(ph);
    pe.submission_index = graph.passSubmissionIndex(ph);
    pe.wave_index = graph.passWaveIndex(ph);
    pe.allow_parallel_record = graph.passAllowsParallelRecord(ph);

    // Determine sink flag from snapshot pass info if needed via resource access.
    graph.passResourceAccesses(ph, pe.read_resources, pe.written_resources);

    auto cpu_it = cpu_by_pass.find(ph.index);
    if (cpu_it != cpu_by_pass.end()) {
      pe.cpu_record_ms = cpu_it->second->cpu_record_ms;
      pe.recorded_in_parallel = cpu_it->second->recorded_in_parallel;
      snap.total_cpu_record_ms += pe.cpu_record_ms;
      auto wave_it = wave_lookup.find(packWaveKey(pe.submission_index, pe.wave_index));
      if (wave_it != wave_lookup.end()) {
        FrameGraphLiveWaveEntry& w = snap.waves[wave_it->second];
        if (pe.recorded_in_parallel) {
          w.cpu_wave_ms = std::max(w.cpu_wave_ms, pe.cpu_record_ms);
          w.dispatched_parallel = true;
        } else {
          w.cpu_wave_ms += pe.cpu_record_ms;
        }
      }
    }

    if (const char* zone = mapPassNameToGpuTimestampZone(pe.name)) {
      auto gpu_it = gpu_by_zone.find(zone);
      if (gpu_it != gpu_by_zone.end()) {
        pe.has_gpu_time = true;
        pe.gpu_ms = gpu_it->second;
      }
    }

    snap.passes.push_back(std::move(pe));
  }

  // Copy sink flags cleanly from FrameGraph::snapshot().
  const FrameGraphSnapshot fg_snap = graph.snapshot();
  for (auto& pe : snap.passes) {
    if (pe.pass_index < fg_snap.passes.size()) {
      pe.sink = fg_snap.passes[pe.pass_index].sink;
    }
  }

  const auto& slots = graph.transientPoolSlots();
  snap.transient_slot_count = static_cast<uint32_t>(slots.size());
  snap.transient_slots.reserve(slots.size());
  for (const auto& s : slots) {
    FrameGraphLiveTransientSlotEntry te{};
    te.slot_index = s.slot_index;
    te.shape = s.shape;
    te.format = s.desc.format;
    te.width = s.desc.width;
    te.height = s.desc.height;
    te.estimated_bytes = estimateFrameGraphResourceBytes(s.shape, s.desc);
    te.first_use = s.first_use;
    te.last_use = s.last_use;
    te.resource_indices.reserve(s.resources.size());
    te.resource_names.reserve(s.resources.size());
    for (const FrameGraphHandle rh : s.resources) {
      te.resource_indices.push_back(rh.index);
      te.resource_names.push_back(graph.resourceName(rh));
    }
    snap.aliased_transient_bytes += te.estimated_bytes;
    snap.transient_slots.push_back(std::move(te));
  }

  const uint32_t res_count = graph.resourceCount();
  snap.resources.reserve(res_count);
  for (uint32_t r = 0; r < res_count; ++r) {
    const FrameGraphHandle rh{r};
    const FrameGraphResourceDesc desc = graph.resourceDesc(rh);
    const FrameGraphLifetime lt = graph.lifetime(rh);
    const uint32_t slot = graph.transientPoolSlot(rh);
    FrameGraphLiveResourceEntry re{};
    re.resource_index = r;
    re.name = graph.resourceName(rh);
    re.kind = graph.resourceKind(rh);
    re.shape = graph.resourceShape(rh);
    re.format = desc.format;
    re.width = desc.width;
    re.height = desc.height;
    re.depth = desc.depth > 0u ? desc.depth : 1u;
    re.mip_count = desc.mip_count > 0u ? desc.mip_count : 1u;
    re.array_layers = desc.array_layers > 0u ? desc.array_layers : 1u;
    re.sample_count = desc.sample_count > 0u ? desc.sample_count : 1u;
    re.buffer_size = desc.size;
    re.live = graph.isResourceLive(rh);
    re.first_pass = lt.first;
    re.last_pass = lt.last;
    re.pool_slot = slot;
    re.estimated_bytes = estimateFrameGraphResourceBytes(re.shape, desc);
    if (slot != k_invalid_pool_slot && slot < slots.size()) {
      re.alias_group_size = static_cast<uint32_t>(slots[slot].resources.size());
    }
    if (re.kind == FrameGraphResourceKind::Transient && re.live) {
      ++snap.transient_resource_count;
      snap.unaliased_transient_bytes += re.estimated_bytes;
    }
    snap.resources.push_back(std::move(re));
  }

  return snap;
}

void FrameGraphLiveSnapshotStore::publish(
    std::shared_ptr<const FrameGraphLiveSnapshot> snapshot) {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_latest = std::move(snapshot);
  m_sequence.fetch_add(1u, std::memory_order_release);
}

std::shared_ptr<const FrameGraphLiveSnapshot>
FrameGraphLiveSnapshotStore::latest(uint64_t* out_sequence) const {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (out_sequence != nullptr) {
    *out_sequence = m_sequence.load(std::memory_order_acquire);
  }
  return m_latest;
}

void FrameGraphLiveSnapshotStore::clear() {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_latest.reset();
  m_sequence.fetch_add(1u, std::memory_order_release);
}

}  // namespace Blunder
