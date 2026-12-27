#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <vulkan/vulkan.h>

#include "runtime/function/render/frame_graph/render_graph_compiler.h"
#include "runtime/function/render/slang/shader_resource_layout.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"

namespace Blunder {
class SlangCompiler;
class VulkanContext;
}  // namespace Blunder

namespace Blunder::vulkan_backend {

class BLUNDER_CORE_API VulkanCustomPassRuntime final : public ICustomPassRuntime {
 public:
  VulkanCustomPassRuntime() = default;
  ~VulkanCustomPassRuntime() override;
  VulkanCustomPassRuntime(const VulkanCustomPassRuntime&) = delete;
  VulkanCustomPassRuntime& operator=(const VulkanCustomPassRuntime&) = delete;

  bool initialize(VulkanContext* context, SlangCompiler* slang_compiler,
                  uint32_t frames_in_flight =
                      VulkanSync::k_max_frames_in_flight);
  void shutdown();

  void beginFrame(uint32_t frame_slot, uint64_t completed_gfx_timeline,
                  uint64_t completed_comp_timeline);
  void notifySubmitted(uint64_t submitted_gfx_timeline,
                       uint64_t submitted_comp_timeline);
  void onResize(bool wait_idle_done);
  void collectGarbage(uint64_t completed_gfx_timeline,
                      uint64_t completed_comp_timeline);

  bool prepareCustomPass(
      const CustomPassCompileDesc& desc, uint64_t& out_runtime_handle,
      std::vector<RenderGraphDiagnostic>& out_diagnostics) override;
  bool lookupActivePass(std::string_view node_id,
                        uint64_t& out_runtime_handle) const override;
  void commitPreparedPasses(uint64_t staging_generation) override;
  void discardPreparedPasses(uint64_t staging_generation) override;
  void recordCustomPass(uint64_t runtime_handle,
                        const CustomPassRecordContext& ctx,
                        IFrameGraphRecorder& recorder) override;

  uint32_t activePassCount() const {
    return static_cast<uint32_t>(m_active_bundles.size());
  }
  uint32_t retiredBundleCount() const {
    return static_cast<uint32_t>(m_retired_bundles.size());
  }
  uint32_t cachedFramebufferCount() const {
    return static_cast<uint32_t>(m_framebuffer_cache.size());
  }
  uint32_t descriptorPoolChunkCount(uint32_t frame_slot) const {
    return frame_slot < m_frame_descriptor_pools.size()
               ? static_cast<uint32_t>(
                     m_frame_descriptor_pools[frame_slot].size())
               : 0u;
  }

 private:
  struct ReflectedBindingInfo {
    uint32_t set{0};
    uint32_t binding{0};
    ShaderDescriptorKind kind{ShaderDescriptorKind::SampledImage};
  };

  struct PipelineBundle {
    uint64_t handle{0};
    std::string node_id;
    CustomPassKind kind{CustomPassKind::Compute};
    CustomLoadOp load_op{CustomLoadOp::Clear};
    CustomSamplerFilter sampler_filter{CustomSamplerFilter::Linear};
    uint32_t color_target_count{0};
    uint32_t push_constant_size{0};
    VkShaderStageFlags push_constant_stages{0};
    VkDescriptorSetLayout desc_set_layout{VK_NULL_HANDLE};
    VkPipelineLayout pipeline_layout{VK_NULL_HANDLE};
    VkRenderPass render_pass{VK_NULL_HANDLE};
    VkPipeline pipeline{VK_NULL_HANDLE};
    std::vector<ReflectedBindingInfo> reflected_bindings;
  };

  struct RetiredBundle {
    PipelineBundle bundle{};
    uint64_t retire_gfx_timeline{0};
    uint64_t retire_comp_timeline{0};
  };

  struct FramebufferKey {
    VkRenderPass render_pass{VK_NULL_HANDLE};
    uint32_t width{0};
    uint32_t height{0};
    uint32_t view_count{0};
    VkImageView views[4]{VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE,
                         VK_NULL_HANDLE};
    uint64_t allocation_ids[4]{0, 0, 0, 0};

    bool operator==(const FramebufferKey& rhs) const;
  };

  struct FramebufferKeyHash {
    size_t operator()(const FramebufferKey& k) const;
  };

  struct CachedFramebuffer {
    VkFramebuffer framebuffer{VK_NULL_HANDLE};
    uint64_t last_used_frame{0};
    bool has_transient_attachment{false};
  };

  struct RetiredFramebuffer {
    VkFramebuffer framebuffer{VK_NULL_HANDLE};
    uint64_t retire_gfx_timeline{0};
    uint64_t retire_comp_timeline{0};
  };

  void destroyBundle(PipelineBundle& b);
  void retireFramebuffersForRenderPass(VkRenderPass rp);
  void retireIdleTransientFramebuffers();
  VkFramebuffer getOrCreateFramebuffer(const PipelineBundle& bundle,
                                       const VkImageView* views,
                                       const uint64_t* allocation_ids,
                                       uint32_t view_count, uint32_t width,
                                       uint32_t height);
  bool createSamplers();
  VkDescriptorPool createDescriptorPoolChunk();
  bool createDescriptorPools(uint32_t frames_in_flight);
  VkDescriptorSet allocateDescriptorSet(uint32_t slot,
                                        VkDescriptorSetLayout layout);

  VulkanContext* m_context{nullptr};
  SlangCompiler* m_slang{nullptr};
  uint32_t m_frames_in_flight{0};
  uint64_t m_next_handle{1};
  uint64_t m_frame_counter{0};
  uint64_t m_last_submitted_gfx{0};
  uint64_t m_last_submitted_comp{0};
  uint64_t m_last_completed_gfx{0};
  uint64_t m_last_completed_comp{0};

  VkSampler m_linear_sampler{VK_NULL_HANDLE};
  VkSampler m_nearest_sampler{VK_NULL_HANDLE};
  std::vector<std::vector<VkDescriptorPool>> m_frame_descriptor_pools;

  std::unordered_map<uint64_t, PipelineBundle> m_active_bundles;
  std::unordered_map<std::string, uint64_t> m_active_by_node_id;
  std::unordered_map<uint64_t, std::vector<PipelineBundle>> m_staged_bundles;
  std::vector<RetiredBundle> m_retired_bundles;

  std::unordered_map<FramebufferKey, CachedFramebuffer, FramebufferKeyHash>
      m_framebuffer_cache;
  std::vector<RetiredFramebuffer> m_retired_framebuffers;
};

}  // namespace Blunder::vulkan_backend
