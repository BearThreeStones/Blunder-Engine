#pragma once

#include <cstdint>

#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include "runtime/function/render/overlay/overlay_base.h"

namespace Blunder {

class OffscreenRenderTarget;
class OverlayLineTargets;
class SlangCompiler;
class VulkanAllocator;
class VulkanContext;

namespace rhi {
class IOffscreenRenderTarget;
}  // namespace rhi

/// Fullscreen composite of MRT overlay lines onto the main offscreen color.
class OverlayAntiAliasing final : public Overlay {
 public:
  OverlayAntiAliasing() = default;
  ~OverlayAntiAliasing();

  void initialize(VulkanContext* ctx, VulkanAllocator* alloc,
                  rhi::IOffscreenRenderTarget* offscreen,
                  SlangCompiler* compiler,
                  OverlayLineTargets* line_targets);
  void shutdown();
  void resize(uint32_t width, uint32_t height);

  void begin_sync(OverlayResources& res, const OverlayState& state) override;
  void applyWithSnapshot(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
                         VkImageView snapshot_view, const OverlayState& state,
                         uint64_t snapshot_id = 0);

 private:
  void createRenderPass();
  void destroyRenderPass();
  void createPipeline();
  void destroyPipeline();
  void createDescriptorResources();
  void destroyDescriptorResources();
  void writeDescriptorsForSnapshot(uint32_t slot, VkImageView snapshot_view,
                                   uint64_t snapshot_id);

  static constexpr uint32_t k_slots = 2;

  VulkanContext* m_context{nullptr};
  VulkanAllocator* m_allocator{nullptr};
  SlangCompiler* m_compiler{nullptr};
  OverlayLineTargets* m_line_targets{nullptr};

  uint32_t m_width{0};
  uint32_t m_height{0};

  VkRenderPass m_render_pass{VK_NULL_HANDLE};
  VkSampler m_linear_sampler{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_descriptor_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_pipeline_layout{VK_NULL_HANDLE};
  VkPipeline m_pipeline{VK_NULL_HANDLE};
  VkDescriptorPool m_descriptor_pool{VK_NULL_HANDLE};
  VkDescriptorSet m_descriptor_set[k_slots]{};
  bool m_desc_valid[k_slots]{false, false};
  VkImageView m_desc_snapshot_view[k_slots]{};
  uint64_t m_desc_snapshot_id[k_slots]{};
  VkImageView m_desc_overlay_view[k_slots]{};
  VkImageView m_desc_line_view[k_slots]{};
  eastl::unique_ptr<class VulkanBuffer> m_uniform_buffer[k_slots];
};

}  // namespace Blunder
