#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <vulkan/vulkan.h>

#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include "runtime/function/render/shadow/mesh_shadow_system.h"
#include "runtime/function/render/vulkan/secondary_command_buffer_pool.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"

namespace Blunder {

class VulkanAllocator;
class VulkanBuffer;
class VulkanContext;
class GpuDrivenRenderer;
class OverlaySystem;
class ShadowMapTarget;
class VulkanTexture;

namespace rhi {
class IOffscreenRenderTarget;
}

namespace vulkan_backend {
class VulkanGraphicsPipeline;
}

struct ForwardFrameState;
struct ForwardOpaqueDraw;
struct GpuDrivenDraw;

struct ForwardRenderPathInit {
  VulkanContext* vk_context{nullptr};
  VulkanAllocator* vk_allocator{nullptr};
  rhi::IOffscreenRenderTarget* offscreen{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* opaque_pipeline{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* transparent_pipeline{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* shadow_pipeline{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* skinned_opaque_pipeline{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* skinned_transparent_pipeline{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* skinned_shadow_pipeline{nullptr};
  ShadowMapTarget* shadow_map{nullptr};
  VulkanTexture* fallback_texture{nullptr};
  OverlaySystem* overlay_system{nullptr};
  MeshShadowSystem* mesh_shadows{nullptr};
};

/// Single offscreen forward pass: opaque + transparent draw list + overlays.
class BLUNDER_CORE_API ForwardRenderPath final {
 public:
  static constexpr uint32_t k_max_opaque_draws = 256;

  ForwardRenderPath();
  ~ForwardRenderPath();
  ForwardRenderPath(const ForwardRenderPath&) = delete;
  ForwardRenderPath& operator=(const ForwardRenderPath&) = delete;

  void initialize(const ForwardRenderPathInit& init);
  void shutdown();

  /// Host-visible mesh UBOs are uploaded at record time. Camera Preview records
  /// into the same command buffer as the main viewport, so it must use a second
  /// descriptor-frame half (main: 0..FIF-1, preview: FIF..2*FIF-1).
  static uint32_t cameraPreviewDescriptorFrame(uint32_t main_frame_index);

  /// Renders opaque+transparent into `target`. When draw_overlays is false, skips
  /// OverlaySystem (required for Camera Preview). Uses `target` extent for viewport.
  /// `descriptor_frame` indexes host-visible mesh UBOs. `secondary_stream` /
  /// `secondary_frame` select SECONDARY command buffers that must not alias an
  /// in-flight PRIMARY's already-executed slots.
  void renderFrameTo(rhi::IOffscreenRenderTarget* target,
                     VkCommandBuffer command_buffer,
                     const ForwardFrameState& frame_state,
                     const ForwardOpaqueDraw* opaque_draws,
                     uint32_t opaque_draw_count,
                     const ForwardOpaqueDraw* transparent_draws,
                     uint32_t transparent_draw_count,
                     uint32_t descriptor_frame, bool draw_overlays,
                     SecondaryStream secondary_stream,
                     uint32_t secondary_frame,
                     GpuDrivenRenderer* gpu_driven = nullptr,
                     const GpuDrivenDraw* gpu_draws = nullptr,
                     uint32_t gpu_draw_count = 0);

  /// Records opaque + transparent draws, overlays, and post-pass copy barriers.
  /// Submit, fence wait, and staging map remain the caller's responsibility.
  void renderFrame(VkCommandBuffer command_buffer,
                   const ForwardFrameState& frame_state,
                   const ForwardOpaqueDraw* opaque_draws,
                   uint32_t opaque_draw_count,
                   const ForwardOpaqueDraw* transparent_draws,
                   uint32_t transparent_draw_count,
                   uint32_t frame_index, GpuDrivenRenderer* gpu_driven = nullptr,
                   const GpuDrivenDraw* gpu_draws = nullptr,
                   uint32_t gpu_draw_count = 0);

  /// Directional shadow pass (PRIMARY begins the shadow map with SECONDARY
  /// contents, executes the `shadow` secondary, barriers to shader read).
  /// No-op when shadows are off or no shadow map exists. Shared with the
  /// Deferred Render Path so both paths use the same map.
  void recordShadowPass(VkCommandBuffer command_buffer,
                        const ForwardFrameState& frame_state,
                        const ForwardOpaqueDraw* opaque_draws,
                        uint32_t opaque_draw_count, uint32_t descriptor_frame,
                        SecondaryStream secondary_stream,
                        uint32_t secondary_frame,
                        GpuDrivenRenderer* gpu_driven = nullptr,
                        const GpuDrivenDraw* gpu_draws = nullptr,
                        uint32_t gpu_draw_count = 0,
                        bool frame_graph_managed = false);

  /// Records only the Forward scene pass (opaque + overlays + transparent)
  /// using the Frame-graph managed render pass (`getFgRenderPass()`).
  void recordScenePass(VkCommandBuffer command_buffer,
                       const ForwardFrameState& frame_state,
                       const ForwardOpaqueDraw* opaque_draws,
                       uint32_t opaque_draw_count,
                       const ForwardOpaqueDraw* transparent_draws,
                       uint32_t transparent_draw_count,
                       uint32_t descriptor_frame, bool draw_overlays,
                       SecondaryStream secondary_stream,
                       uint32_t secondary_frame,
                       GpuDrivenRenderer* gpu_driven = nullptr,
                       bool defer_overlay_and_transparent = false);

  /// Records Forward late-occlusion opaque draws + overlays + transparent draws
  /// into the Frame-graph managed LOAD pass (`getFgLoadRenderPass()`).
  void recordSceneLatePass(VkCommandBuffer command_buffer,
                           const ForwardFrameState& frame_state,
                           const ForwardOpaqueDraw* transparent_draws,
                           uint32_t transparent_draw_count,
                           uint32_t descriptor_frame, bool draw_overlays,
                           SecondaryStream secondary_stream,
                           uint32_t secondary_frame,
                           GpuDrivenRenderer* gpu_driven);

  /// Records the `forward_scene_overlay` then `forward_transparent`
  /// secondaries against `render_pass` / `framebuffer` and executes them on
  /// `command_buffer`, which must already be inside that render pass with
  /// SECONDARY contents. The Deferred Render Path calls this after lighting
  /// inside the offscreen LOAD pass.
  void recordSceneOverlayAndTransparent(
      VkCommandBuffer command_buffer, VkRenderPass render_pass,
      VkFramebuffer framebuffer, VkExtent2D extent,
      const ForwardFrameState& frame_state,
      const ForwardOpaqueDraw* transparent_draws,
      uint32_t transparent_draw_count, uint32_t descriptor_frame,
      bool draw_overlays, SecondaryStream secondary_stream,
      uint32_t secondary_frame);

 private:
  void bindViewportScissor(VkCommandBuffer cmd, uint32_t width, uint32_t height);
  void refreshSamplingDescriptorsIfNeeded();
  void drawOpaqueList(VkCommandBuffer cmd, const ForwardFrameState& frame_state,
                      const ForwardOpaqueDraw* opaque_draws,
                      uint32_t opaque_draw_count, uint32_t frame_index);
  void drawTransparentList(VkCommandBuffer cmd,
                           const ForwardFrameState& frame_state,
                           const ForwardOpaqueDraw* transparent_draws,
                           uint32_t transparent_draw_count, uint32_t frame_index);
  void drawShadowOpaqueList(VkCommandBuffer cmd,
                            const ForwardFrameState& frame_state,
                            const ForwardOpaqueDraw* opaque_draws,
                            uint32_t opaque_draw_count, uint32_t frame_index);

  VulkanContext* m_vk_context{nullptr};
  VulkanAllocator* m_vk_allocator{nullptr};
  rhi::IOffscreenRenderTarget* m_offscreen{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* m_opaque_pipeline{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* m_transparent_pipeline{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* m_shadow_pipeline{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* m_skinned_opaque_pipeline{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* m_skinned_transparent_pipeline{nullptr};
  vulkan_backend::VulkanGraphicsPipeline* m_skinned_shadow_pipeline{nullptr};
  ShadowMapTarget* m_shadow_map{nullptr};
  VulkanTexture* m_fallback_texture{nullptr};
  OverlaySystem* m_overlay_system{nullptr};
  MeshShadowSystem* m_mesh_shadows{nullptr};
  eastl::unique_ptr<MeshShadowSystem> m_owned_mesh_shadows;

  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_opaque_uniform_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_shadow_uniform_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_skinned_opaque_uniform_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_skinned_bone_palette_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_skinned_shadow_uniform_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_skinned_shadow_bone_palette_buffers;
  uintptr_t m_opaque_descriptor_pool{0};
  eastl::vector<uintptr_t> m_opaque_descriptor_sets;
  uintptr_t m_skinned_opaque_descriptor_pool{0};
  eastl::vector<uintptr_t> m_skinned_opaque_descriptor_sets;
  uintptr_t m_shadow_descriptor_pool{0};
  eastl::vector<uintptr_t> m_shadow_descriptor_sets;
  uintptr_t m_skinned_shadow_descriptor_pool{0};
  eastl::vector<uintptr_t> m_skinned_shadow_descriptor_sets;
  uint64_t m_shadow_sampling_version{0};
};

}  // namespace Blunder
