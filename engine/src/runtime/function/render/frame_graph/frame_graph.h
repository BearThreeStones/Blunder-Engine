#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "runtime/function/render/rhi/i_gpu_buffer.h"
#include "runtime/function/render/rhi/i_gpu_texture.h"

namespace Blunder {

enum class FrameGraphResourceKind : uint8_t {
  Transient = 0,
  External = 1,
};

enum class FrameGraphResourceShape : uint8_t {
  Texture = 0,
  Buffer = 1,
};

enum class FrameGraphAccessKind : uint8_t {
  Read = 0,
  Write = 1,
};

enum class FrameGraphUsage : uint8_t {
  Sampled = 0,
  ColorAttachment = 1,
  DepthAttachment = 2,
  Storage = 3,
  TransferSrc = 4,
  TransferDst = 5,
  IndirectArgs = 6,
  ShadingRate = 7,
};

enum class FrameGraphCompileReason : uint8_t {
  Ok = 0,
  Cycle = 1,
  DanglingAccess = 2,
  NoSink = 3,
  InvalidPass = 4,
  InvalidDesc = 5,
  InvalidImport = 6,
};

enum class FrameGraphFormat : uint8_t {
  Undefined = 0,
  R8G8B8A8_UNORM = 1,
  D32_SFLOAT = 2,
  R8_UNORM = 3,
  R8_UINT = 4,
  R16_SFLOAT = 5,
  R32_SFLOAT = 6,
  R32_UINT = 7,
  R8G8B8A8_SRGB = 8,
  R16G16B16A16_SFLOAT = 9,
  D24_UNORM_S8_UINT = 10,
  R16_UINT = 11,
};

enum class FrameGraphQueueKind : uint8_t {
  Graphics = 0,
  AsyncCompute = 1,
};

enum class FrameGraphQfotKind : uint8_t {
  None = 0,
  Release = 1,
  Acquire = 2,
};

inline constexpr uint32_t k_invalid_pool_slot = ~0u;

BLUNDER_CORE_API const char* frameGraphFormatName(FrameGraphFormat format);
BLUNDER_CORE_API bool isDepthFormat(FrameGraphFormat format);
BLUNDER_CORE_API const char* frameGraphUsageName(FrameGraphUsage usage);
BLUNDER_CORE_API const char* frameGraphQueueKindName(FrameGraphQueueKind queue);
BLUNDER_CORE_API const char* frameGraphQfotKindName(FrameGraphQfotKind kind);
BLUNDER_CORE_API const char* frameGraphAccessKindName(FrameGraphAccessKind access);
BLUNDER_CORE_API const char* frameGraphResourceKindName(FrameGraphResourceKind kind);
BLUNDER_CORE_API const char* frameGraphResourceShapeName(FrameGraphResourceShape shape);

struct FrameGraphResourceDesc {
  FrameGraphFormat format{FrameGraphFormat::Undefined};
  uint32_t width{0};
  uint32_t height{0};
  uint32_t depth{1};
  uint32_t sample_count{0};
  uint32_t mip_count{0};
  uint32_t array_layers{1};
  uint64_t size{0};
  uint32_t buffer_stride{0};
  uint32_t usage_flags{0};

  bool operator==(const FrameGraphResourceDesc& rhs) const = default;
  bool operator!=(const FrameGraphResourceDesc& rhs) const = default;
};

struct FrameGraphBufferDesc {
  uint64_t size{0};
  uint32_t stride{0};
  uint32_t usage_flags{0};

  FrameGraphResourceDesc toResourceDesc() const {
    FrameGraphResourceDesc desc{};
    desc.size = size;
    desc.buffer_stride = stride;
    desc.usage_flags = usage_flags;
    return desc;
  }
};

enum class FrameGraphExecuteReason : uint8_t {
  Ok = 0,
  NotCompiled = 1,
  NotAllocated = 2,
  NotPlanned = 3,
};

enum class FrameGraphAllocateReason : uint8_t {
  Ok = 0,
  NotCompiled = 1,
  AllocFailed = 2,
};

enum class FrameGraphPlanBarriersReason : uint8_t {
  Ok = 0,
  NotCompiled = 1,
};

enum class FrameGraphImageLayout : uint8_t {
  Undefined = 0,
  General = 1,
  ColorAttachmentOptimal = 2,
  DepthStencilAttachmentOptimal = 3,
  DepthStencilReadOnlyOptimal = 4,
  ShaderReadOnlyOptimal = 5,
  TransferSrcOptimal = 6,
  TransferDstOptimal = 7,
  FragmentShadingRateAttachmentOptimal = 8,
};

using FrameGraphStageFlags = uint32_t;
namespace FrameGraphStage {
inline constexpr FrameGraphStageFlags k_none = 0u;
inline constexpr FrameGraphStageFlags k_top_of_pipe = 1u << 0;
inline constexpr FrameGraphStageFlags k_draw_indirect = 1u << 1;
inline constexpr FrameGraphStageFlags k_early_fragment_tests = 1u << 2;
inline constexpr FrameGraphStageFlags k_fragment_shader = 1u << 3;
inline constexpr FrameGraphStageFlags k_late_fragment_tests = 1u << 4;
inline constexpr FrameGraphStageFlags k_color_attachment_output = 1u << 5;
inline constexpr FrameGraphStageFlags k_compute_shader = 1u << 6;
inline constexpr FrameGraphStageFlags k_transfer = 1u << 7;
inline constexpr FrameGraphStageFlags k_fragment_shading_rate_attachment =
    1u << 8;
inline constexpr FrameGraphStageFlags k_bottom_of_pipe = 1u << 9;
inline constexpr FrameGraphStageFlags k_compute_queue_stage_mask =
    k_top_of_pipe | k_compute_shader | k_transfer | k_bottom_of_pipe;
}  // namespace FrameGraphStage

using FrameGraphAccessFlags = uint32_t;
namespace FrameGraphAccess {
inline constexpr FrameGraphAccessFlags k_none = 0u;
inline constexpr FrameGraphAccessFlags k_indirect_command_read = 1u << 0;
inline constexpr FrameGraphAccessFlags k_shader_read = 1u << 1;
inline constexpr FrameGraphAccessFlags k_shader_write = 1u << 2;
inline constexpr FrameGraphAccessFlags k_color_attachment_read = 1u << 3;
inline constexpr FrameGraphAccessFlags k_color_attachment_write = 1u << 4;
inline constexpr FrameGraphAccessFlags k_depth_stencil_attachment_read =
    1u << 5;
inline constexpr FrameGraphAccessFlags k_depth_stencil_attachment_write =
    1u << 6;
inline constexpr FrameGraphAccessFlags k_transfer_read = 1u << 7;
inline constexpr FrameGraphAccessFlags k_transfer_write = 1u << 8;
inline constexpr FrameGraphAccessFlags k_fragment_shading_rate_attachment_read =
    1u << 9;
}  // namespace FrameGraphAccess

struct FrameGraphSyncState {
  FrameGraphImageLayout layout{FrameGraphImageLayout::Undefined};
  FrameGraphAccessFlags access{FrameGraphAccess::k_none};
  FrameGraphStageFlags stage{FrameGraphStage::k_top_of_pipe};
};

struct FrameGraphHandle {
  uint32_t index{~0u};

  bool valid() const { return index != ~0u; }
};

struct FrameGraphPassHandle {
  uint32_t index{~0u};

  bool valid() const { return index != ~0u; }
};

struct FrameGraphCompileResult {
  bool ok{false};
  FrameGraphCompileReason reason{FrameGraphCompileReason::NoSink};
};

struct FrameGraphExecuteResult {
  bool ok{false};
  FrameGraphExecuteReason reason{FrameGraphExecuteReason::NotCompiled};
};

struct FrameGraphAllocateResult {
  bool ok{false};
  FrameGraphAllocateReason reason{FrameGraphAllocateReason::NotCompiled};
};

struct FrameGraphPlanBarriersResult {
  bool ok{false};
  FrameGraphPlanBarriersReason reason{FrameGraphPlanBarriersReason::NotCompiled};
};

struct FrameGraphResourceState {
  bool undefined{false};
  FrameGraphAccessKind access{FrameGraphAccessKind::Read};
  FrameGraphUsage usage{FrameGraphUsage::Sampled};
};

struct FrameGraphCompileOptions {
  bool dedicated_async_compute{false};
  /// When true, intra-submission scheduling uses wave-first level ordering
  /// and wave-safe transient pool aliasing (slot.last_wave < res.first_wave)
  /// so independent passes in the same wave never alias transient memory.
  /// Defaults to false for 100% backward compatibility with Slice 1-3 tests.
  bool enable_parallel_waves{false};
};

struct FrameGraphSemaphoreWait {
  uint64_t timeline_value{0};
  FrameGraphQueueKind source_queue{FrameGraphQueueKind::Graphics};
  FrameGraphStageFlags dst_stages{FrameGraphStage::k_top_of_pipe};
};

struct FrameGraphBarrier {
  FrameGraphHandle resource{};
  FrameGraphResourceState from{};
  FrameGraphResourceState to{};
  FrameGraphPassHandle after{};
  FrameGraphPassHandle before{};
  bool aliasing{false};
  FrameGraphStageFlags aliasing_src_stages{FrameGraphStage::k_none};
  FrameGraphAccessFlags aliasing_src_access{FrameGraphAccess::k_none};
  FrameGraphQfotKind qfot{FrameGraphQfotKind::None};
  FrameGraphQueueKind src_queue{FrameGraphQueueKind::Graphics};
  FrameGraphQueueKind dst_queue{FrameGraphQueueKind::Graphics};
};

struct FrameGraphWave {
  uint32_t wave_index{0};
  FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
  std::vector<FrameGraphPassHandle> passes;
  bool allow_parallel{false};
};

struct FrameGraphSubmission {
  uint32_t submission_index{0};
  FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
  std::vector<FrameGraphPassHandle> passes;
  std::vector<FrameGraphWave> waves;
  std::vector<FrameGraphSemaphoreWait> waits;
  uint64_t signal_value{0};
  std::vector<FrameGraphBarrier> release_barriers;
};

struct FrameGraphBarrierSync {
  FrameGraphSyncState src{};
  FrameGraphSyncState dst{};
  bool is_buffer{false};
};

BLUNDER_CORE_API const char* frameGraphImageLayoutName(FrameGraphImageLayout layout);
BLUNDER_CORE_API std::string frameGraphStageFlagsName(FrameGraphStageFlags flags);
BLUNDER_CORE_API std::string frameGraphAccessFlagsName(FrameGraphAccessFlags flags);

BLUNDER_CORE_API FrameGraphSyncState deriveFrameGraphSyncState(
    const FrameGraphResourceState& state, FrameGraphResourceShape shape);
BLUNDER_CORE_API FrameGraphBarrierSync deriveFrameGraphBarrierSync(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape);
BLUNDER_CORE_API FrameGraphSyncState deriveFrameGraphSyncState(
    const FrameGraphResourceState& state, FrameGraphResourceShape shape,
    FrameGraphFormat format);
BLUNDER_CORE_API FrameGraphBarrierSync deriveFrameGraphBarrierSync(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape,
    FrameGraphFormat format);

class BLUNDER_CORE_API IFrameGraphAllocator {
 public:
  virtual ~IFrameGraphAllocator() = default;

  virtual std::unique_ptr<rhi::IGpuTexture> createTexture(
      const FrameGraphResourceDesc& desc) = 0;
  virtual std::unique_ptr<rhi::IGpuBuffer> createBuffer(
      const FrameGraphResourceDesc& desc) = 0;
};

class BLUNDER_CORE_API IFrameGraphRecorder {
 public:
  virtual ~IFrameGraphRecorder() = default;

  virtual void beginSubmission(const FrameGraphSubmission&) {}
  virtual void pipelineBarrier(const FrameGraphBarrier& barrier) = 0;
  virtual void endSubmission(const FrameGraphSubmission&) {}
};

struct FrameGraphLifetime {
  uint32_t first{0};
  uint32_t last{0};
};

struct FrameGraphTransientSlot {
  uint32_t slot_index{k_invalid_pool_slot};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphResourceDesc desc{};
  uint32_t combined_usage_mask{0};
  uint32_t first_use{0};
  uint32_t last_use{0};
  std::vector<FrameGraphHandle> resources;
};

struct FrameGraphTransientPoolStats {
  uint32_t active_slots{0};
  uint32_t cached_textures{0};
  uint32_t cached_buffers{0};
  uint64_t cache_hits{0};
  uint64_t cache_misses{0};
};

class FrameGraph;

// Lifetime contract:
// - FrameGraphTransientPool must outlive every FrameGraph::execute() that
//   borrows from it.
// - Call FrameGraph::reset() before calling pool.clear() (or destroying the
//   pool). If clear()/destruction happens earlier, bound graphs are detached so
//   they never retain dangling raw pointers.
// - Call beginFrame() only after the previous frame's execute() has completed.
//   beginFrame() detaches all previously bound graphs (clearing borrowed slot
//   pointers and marking them unallocated) while keeping cached physical
//   resources for reuse; same-frame graph.reset() / setup mutation releases
//   borrowed slots back to the pool immediately when the pool frame epoch has
//   not advanced.
class BLUNDER_CORE_API FrameGraphTransientPool final {
 public:
  struct BackendCallbacks {
    std::function<std::unique_ptr<rhi::IGpuTexture>(
        const FrameGraphResourceDesc&, uint32_t usage_mask)>
        create_texture;
    std::function<std::unique_ptr<rhi::IGpuBuffer>(
        const FrameGraphResourceDesc&, uint32_t usage_mask)>
        create_buffer;
  };

  FrameGraphTransientPool() = default;
  ~FrameGraphTransientPool();
  FrameGraphTransientPool(const FrameGraphTransientPool&) = delete;
  FrameGraphTransientPool& operator=(const FrameGraphTransientPool&) = delete;
  explicit FrameGraphTransientPool(IFrameGraphAllocator& allocator);
  explicit FrameGraphTransientPool(BackendCallbacks callbacks);

  void setAllocator(IFrameGraphAllocator& allocator);
  void setCallbacks(BackendCallbacks callbacks);

  void beginFrame();
  void trim(uint32_t max_idle_frames);
  void clear();

  rhi::IGpuTexture* acquireTexture(const FrameGraphResourceDesc& desc,
                                   uint32_t usage_mask = 0);
  rhi::IGpuBuffer* acquireBuffer(const FrameGraphResourceDesc& desc,
                                 uint32_t usage_mask = 0);

  FrameGraphTransientPoolStats stats() const;

 private:
  friend class FrameGraph;

  struct TextureEntry {
    FrameGraphResourceDesc desc{};
    uint32_t usage_mask{0};
    std::unique_ptr<rhi::IGpuTexture> texture;
    uint64_t last_used_frame{0};
    bool in_use{false};
  };
  struct BufferEntry {
    FrameGraphResourceDesc desc{};
    uint32_t usage_mask{0};
    std::unique_ptr<rhi::IGpuBuffer> buffer;
    uint64_t last_used_frame{0};
    bool in_use{false};
  };

  void releaseTexturePtr(const rhi::IGpuTexture* ptr);
  void releaseBufferPtr(const rhi::IGpuBuffer* ptr);
  void bindGraph(FrameGraph* graph);
  void unbindGraph(FrameGraph* graph);
  void detachBoundGraphs();

  IFrameGraphAllocator* m_allocator{nullptr};
  BackendCallbacks m_callbacks{};
  uint64_t m_frame_index{0};
  uint64_t m_cache_hits{0};
  uint64_t m_cache_misses{0};
  std::vector<TextureEntry> m_textures;
  std::vector<BufferEntry> m_buffers;
  std::vector<FrameGraph*> m_bound_graphs;
};

struct FrameGraphCapacityStats {
  std::size_t resources_capacity{0};
  std::size_t passes_capacity{0};
  std::size_t accesses_capacity{0};
  std::size_t live_passes_capacity{0};
  std::size_t barriers_capacity{0};
  std::size_t transient_slots_capacity{0};
  std::size_t submissions_capacity{0};
  std::size_t pass_wave_capacity{0};
};

struct FrameGraphSnapshotPass {
  uint32_t index{0};
  std::string name;
  FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
  FrameGraphQueueKind effective_queue{FrameGraphQueueKind::Graphics};
  bool sink{false};
  bool live{false};
  bool allow_parallel_record{true};
  uint32_t live_order{~0u};
  uint32_t submission_index{~0u};
  uint32_t wave_index{~0u};
};

struct FrameGraphSnapshotResource {
  uint32_t index{0};
  std::string name;
  FrameGraphResourceKind kind{FrameGraphResourceKind::Transient};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphResourceDesc desc{};
  bool live{false};
  FrameGraphLifetime lifetime{};
  uint32_t pool_slot{k_invalid_pool_slot};
};

struct FrameGraphSnapshot {
  bool compiled{false};
  bool barriers_planned{false};
  bool dedicated_async_compute{false};
  bool enable_parallel_waves{false};
  std::vector<FrameGraphSnapshotPass> passes;
  std::vector<uint32_t> live_pass_order;
  std::vector<FrameGraphSnapshotResource> resources;
  std::vector<FrameGraphTransientSlot> transient_slots;
  std::vector<FrameGraphBarrier> barriers;
  std::vector<FrameGraphSubmission> submissions;
};

class BLUNDER_CORE_API GraphBuilder final {
 public:
  explicit GraphBuilder(FrameGraph& graph);

  FrameGraphHandle createTransient(FrameGraphResourceShape shape,
                                   const FrameGraphResourceDesc& desc,
                                   const char* debug_name = nullptr);
  FrameGraphHandle createTransientBuffer(const FrameGraphBufferDesc& desc,
                                         const char* debug_name = nullptr);
  FrameGraphHandle importExternal(const FrameGraphResourceDesc& desc,
                                  rhi::IGpuTexture* texture,
                                  const char* debug_name = nullptr,
                                  bool concurrent_queues = false);
  FrameGraphHandle importExternal(const FrameGraphResourceDesc& desc,
                                  rhi::IGpuBuffer* buffer,
                                  const char* debug_name = nullptr,
                                  bool concurrent_queues = false);

  FrameGraphPassHandle addPass(
      const char* debug_name = nullptr,
      FrameGraphQueueKind queue = FrameGraphQueueKind::Graphics);
  void setQueue(FrameGraphPassHandle pass, FrameGraphQueueKind queue);
  void setAllowParallelRecord(FrameGraphPassHandle pass, bool allow);
  void markSink(FrameGraphPassHandle pass);
  void read(FrameGraphPassHandle pass, FrameGraphHandle resource,
            FrameGraphUsage usage);
  void write(FrameGraphPassHandle pass, FrameGraphHandle resource,
             FrameGraphUsage usage);
  void setExecute(FrameGraphPassHandle pass,
                  std::function<void(IFrameGraphRecorder&)> fn);

 private:
  FrameGraph* m_graph{nullptr};
};

class BLUNDER_CORE_API FrameGraph final {
 public:
  FrameGraph() = default;
  ~FrameGraph();
  FrameGraph(const FrameGraph&) = delete;
  FrameGraph& operator=(const FrameGraph&) = delete;

  void reset();

  FrameGraphCompileResult compile(const FrameGraphCompileOptions& options = {});
  FrameGraphAllocateResult allocate(IFrameGraphAllocator& allocator);
  // Borrows transient slot resources from `pool`. `pool` must outlive
  // execute(); call reset() before pool.clear(). When pool.beginFrame(),
  // pool.clear(), or pool destruction runs, this graph is detached and becomes
  // unallocated.
  FrameGraphAllocateResult allocate(FrameGraphTransientPool& pool);
  FrameGraphPlanBarriersResult planBarriers();
  FrameGraphExecuteResult execute(IFrameGraphRecorder& recorder);
  FrameGraphExecuteResult executeSubmission(uint32_t submission_index,
                                            IFrameGraphRecorder& recorder);
  FrameGraphExecuteResult executePass(FrameGraphPassHandle pass,
                                      IFrameGraphRecorder& recorder) const;

  bool waveHasPreBarriers(uint32_t submission_index, uint32_t wave_index) const;
  void emitWaveBarriers(uint32_t submission_index, uint32_t wave_index,
                        IFrameGraphRecorder& recorder) const;
  void emitSubmissionReleaseBarriers(uint32_t submission_index,
                                     IFrameGraphRecorder& recorder) const;

  const std::vector<FrameGraphPassHandle>& livePasses() const {
    return m_live_passes;
  }

  const std::vector<FrameGraphBarrier>& barriers() const;
  const std::vector<FrameGraphSubmission>& submissions() const;
  bool dedicatedAsyncComputeEnabled() const {
    return m_compile_options.dedicated_async_compute;
  }
  bool enableParallelWaves() const {
    return m_compile_options.enable_parallel_waves;
  }

  uint32_t passCount() const;
  uint32_t resourceCount() const;
  bool isPassLive(FrameGraphPassHandle pass) const;
  bool passAllowsParallelRecord(FrameGraphPassHandle pass) const;
  FrameGraphQueueKind passQueue(FrameGraphPassHandle pass) const;
  FrameGraphQueueKind effectivePassQueue(FrameGraphPassHandle pass) const;
  uint32_t passSubmissionIndex(FrameGraphPassHandle pass) const;
  uint32_t passWaveIndex(FrameGraphPassHandle pass) const;
  const std::string& passName(FrameGraphPassHandle pass) const;
  const std::string& resourceName(FrameGraphHandle resource) const;
  void passResourceAccesses(FrameGraphPassHandle pass,
                            std::vector<uint32_t>& out_reads,
                            std::vector<uint32_t>& out_writes) const;

  bool isResourceLive(FrameGraphHandle resource) const;
  bool isResourceConcurrent(FrameGraphHandle resource) const;
  FrameGraphLifetime lifetime(FrameGraphHandle resource) const;
  FrameGraphResourceKind resourceKind(FrameGraphHandle resource) const;
  FrameGraphResourceShape resourceShape(FrameGraphHandle resource) const;
  FrameGraphResourceDesc resourceDesc(FrameGraphHandle resource) const;
  rhi::IGpuTexture* resolvedTexture(FrameGraphHandle resource) const;
  rhi::IGpuBuffer* resolvedBuffer(FrameGraphHandle resource) const;

  uint32_t transientPoolSlot(FrameGraphHandle resource) const;
  uint32_t transientPoolSlotCount() const;
  const std::vector<FrameGraphTransientSlot>& transientPoolSlots() const;

  FrameGraphSnapshot snapshot() const;
  std::string exportDot() const;
  std::string exportJson() const;

  FrameGraphCapacityStats capacityStats() const;

 private:
  friend class GraphBuilder;
  friend class FrameGraphTransientPool;

  struct AccessNode {
    FrameGraphHandle resource{};
    FrameGraphAccessKind kind{FrameGraphAccessKind::Read};
    FrameGraphUsage usage{FrameGraphUsage::Sampled};
    uint32_t next{~0u};
  };

  struct Resource {
    FrameGraphResourceKind kind{FrameGraphResourceKind::Transient};
    FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
    FrameGraphResourceDesc desc{};
    rhi::IGpuTexture* texture{nullptr};
    rhi::IGpuBuffer* buffer{nullptr};
    std::unique_ptr<rhi::IGpuTexture> owned_texture;
    std::unique_ptr<rhi::IGpuBuffer> owned_buffer;
    std::string debug_name;
    bool concurrent_queues{false};
    bool live{false};
    FrameGraphLifetime lifetime{};
    uint32_t pool_slot{k_invalid_pool_slot};
    uint32_t usage_mask{0};
  };

  struct Pass {
    std::string debug_name;
    FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
    bool sink{false};
    bool allow_parallel_record{true};
    uint32_t first_access{~0u};
    uint32_t last_access{~0u};
    std::function<void(IFrameGraphRecorder&)> execute;
  };

  FrameGraphHandle addResource(FrameGraphResourceKind kind,
                               FrameGraphResourceShape shape,
                               const FrameGraphResourceDesc& desc,
                               const char* debug_name,
                               rhi::IGpuTexture* texture = nullptr,
                               rhi::IGpuBuffer* buffer = nullptr,
                               bool concurrent_queues = false);
  bool descIllegal(const Resource& resource) const;
  bool importIllegal(const Resource& resource) const;
  void addAccess(FrameGraphPassHandle pass, FrameGraphHandle resource,
                 FrameGraphAccessKind kind, FrameGraphUsage usage);
  bool resourceIndexOk(FrameGraphHandle resource) const;
  bool passIndexOk(FrameGraphPassHandle pass) const;
  void planTransientPool();
  void clearCompileOutput();
  void destroyOwnedTransients();
  void detachPoolAllocation();
  void clearBarrierPlan();
  void noteSetupMutation();
  FrameGraphCompileResult fail(FrameGraphCompileReason reason);

  std::vector<Resource> m_resources;
  std::vector<Pass> m_passes;
  std::vector<AccessNode> m_accesses;
  std::vector<FrameGraphPassHandle> m_live_passes;
  std::vector<uint32_t> m_pass_live_pos;
  std::vector<uint32_t> m_pass_submission;
  std::vector<uint32_t> m_pass_wave;
  std::vector<uint32_t> m_pass_global_wave;
  std::vector<std::vector<uint32_t>> m_live_adj;
  std::vector<FrameGraphSubmission> m_submissions;
  std::vector<FrameGraphSubmission> m_empty_submissions;
  std::vector<FrameGraphBarrier> m_barriers;
  std::vector<FrameGraphBarrier> m_empty_barriers;
  std::vector<std::pair<uint32_t, uint32_t>> m_pass_barrier_range;
  std::vector<FrameGraphTransientSlot> m_transient_slots;
  std::vector<rhi::IGpuTexture*> m_slot_textures;
  std::vector<rhi::IGpuBuffer*> m_slot_buffers;
  std::vector<uint32_t> m_compile_candidates;
  FrameGraphCompileOptions m_compile_options{};
  FrameGraphTransientPool* m_bound_pool{nullptr};
  uint64_t m_bound_pool_frame{0};
  bool m_invalid_pass{false};
  bool m_compiled{false};
  bool m_allocated{false};
  bool m_barriers_planned{false};
};

}  // namespace Blunder
