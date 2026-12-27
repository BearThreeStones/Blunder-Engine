#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <functional>
#include <vector>

#include <vulkan/vulkan.h>

#include "EASTL/vector.h"

#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/frame_graph/frame_graph_live_snapshot.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/render/vulkan_backend/vulkan_worker_command_pool.h"

namespace Blunder {

class JobSystem;
class VulkanContext;

namespace vulkan_backend {

class BLUNDER_CORE_API VulkanFrameGraphExecutor final {
 public:
  struct ExecuteSubmitParams {
    uint32_t frame_slot{0};
    uint64_t async_compute_external_wait_value{0};
    VkPipelineStageFlags async_compute_external_wait_stage{
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT};
    /// Optional per-call override (defaults to the JobSystem passed to
    /// initialize()). If null or !isInitialized() or dedicatedWorkerCount() ==
    /// 0, runs single-threaded.
    JobSystem* job_system{nullptr};
    bool enable_parallel_recording{true};
    bool capture_pass_timings{false};
    std::function<void(VkCommandBuffer)> graphics_prologue;
    std::function<void(VkCommandBuffer)> graphics_epilogue;
    std::function<void(VkCommandBuffer)> compute_prologue;
  };

  struct ExecuteSubmitResult {
    bool ok{false};
    uint64_t final_graphics_timeline{0};
    uint64_t final_compute_timeline{0};
    uint32_t graphics_submissions{0};
    uint32_t compute_submissions{0};
    uint32_t parallel_waves_dispatched{0};
    uint32_t parallel_passes_recorded{0};
    uint32_t command_buffers_submitted{0};
    std::vector<FrameGraphPassCpuTiming> pass_timings;
  };

  VulkanFrameGraphExecutor() = default;
  ~VulkanFrameGraphExecutor();
  VulkanFrameGraphExecutor(const VulkanFrameGraphExecutor&) = delete;
  VulkanFrameGraphExecutor& operator=(const VulkanFrameGraphExecutor&) = delete;

  /// `job_system` may be nullptr (single-threaded mode: 1 worker slot).
  void initialize(VulkanContext* context, VulkanSync* sync,
                  uint32_t frames_in_flight = VulkanSync::k_max_frames_in_flight,
                  JobSystem* job_system = nullptr);
  void shutdown();
  void beginFrame(uint32_t frame_slot);
  bool isFrameSlotComplete(uint32_t frame_slot) const;

  ExecuteSubmitResult executeAndSubmit(FrameGraph& graph,
                                       const ExecuteSubmitParams& params);

  bool isInitialized() const { return m_context != nullptr && m_sync != nullptr; }
  uint32_t workerSlotCount() const { return m_pool_bank.workerSlotCount(); }

 private:
  struct SlotSyncState {
    uint64_t last_graphics_timeline{0};
    uint64_t last_compute_timeline{0};
    bool recording{false};
  };

  struct PassRecordJob {
    FrameGraph* graph{nullptr};
    VulkanWorkerCommandPool* pools{nullptr};
    JobSystem* jobs{nullptr};
    uint32_t frame_slot{0};
    FrameGraphPassHandle pass{};
    FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
    uint32_t gfx_family{VK_QUEUE_FAMILY_IGNORED};
    uint32_t comp_family{VK_QUEUE_FAMILY_IGNORED};
    bool use_compute{false};
    VkCommandBuffer* out_cmd{nullptr};
    uint8_t* out_ok{nullptr};
    bool capture_timing{false};
    double* out_cpu_ms{nullptr};
  };

  static void recordPassJob(void* data);

  VulkanContext* m_context{nullptr};
  VulkanSync* m_sync{nullptr};
  JobSystem* m_job_system{nullptr};
  VulkanWorkerCommandPool m_pool_bank;
  eastl::vector<SlotSyncState> m_slot_sync;
  eastl::vector<PassRecordJob> m_job_scratch;
  eastl::vector<VkCommandBuffer> m_wave_cmds;
  eastl::vector<uint8_t> m_wave_ok;
  eastl::vector<double> m_wave_cpu_ms;
  bool m_warned_worker_mismatch{false};
  bool m_warned_non_owner{false};
};

}  // namespace vulkan_backend
}  // namespace Blunder
