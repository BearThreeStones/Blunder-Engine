#pragma once

#include <cstdint>
#include <functional>

#include <vulkan/vulkan.h>

#include "EASTL/array.h"
#include "EASTL/vector.h"

#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"

namespace Blunder {

class VulkanContext;

namespace vulkan_backend {

class VulkanFrameGraphExecutor final {
 public:
  struct ExecuteSubmitParams {
    uint32_t frame_slot{0};
    uint64_t async_compute_external_wait_value{0};
    VkPipelineStageFlags async_compute_external_wait_stage{
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT};
    std::function<void(VkCommandBuffer)> graphics_prologue;
    std::function<void(VkCommandBuffer)> graphics_epilogue;
  };

  struct ExecuteSubmitResult {
    bool ok{false};
    uint64_t final_graphics_timeline{0};
    uint64_t final_compute_timeline{0};
    uint32_t graphics_submissions{0};
    uint32_t compute_submissions{0};
  };

  VulkanFrameGraphExecutor() = default;
  ~VulkanFrameGraphExecutor();
  VulkanFrameGraphExecutor(const VulkanFrameGraphExecutor&) = delete;
  VulkanFrameGraphExecutor& operator=(const VulkanFrameGraphExecutor&) = delete;

  void initialize(VulkanContext* context, VulkanSync* sync,
                  uint32_t frames_in_flight = VulkanSync::k_max_frames_in_flight);
  void shutdown();
  void beginFrame(uint32_t frame_slot);

  ExecuteSubmitResult executeAndSubmit(FrameGraph& graph,
                                       const ExecuteSubmitParams& params);

  bool isInitialized() const { return m_context != nullptr && m_sync != nullptr; }

 private:
  struct FrameSlot {
    VkCommandPool graphics_pool{VK_NULL_HANDLE};
    eastl::vector<VkCommandBuffer> graphics_cmds;
    uint32_t graphics_cursor{0};

    VkCommandPool compute_pool{VK_NULL_HANDLE};
    eastl::vector<VkCommandBuffer> compute_cmds;
    uint32_t compute_cursor{0};
  };

  VkCommandBuffer acquireCommandBuffer(uint32_t frame_slot, bool is_compute);

  VulkanContext* m_context{nullptr};
  VulkanSync* m_sync{nullptr};
  eastl::vector<FrameSlot> m_slots;
};

}  // namespace vulkan_backend
}  // namespace Blunder
