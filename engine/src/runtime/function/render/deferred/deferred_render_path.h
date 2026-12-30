#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <glm/ext/vector_uint4.hpp>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include "EASTL/array.h"
#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include "runtime/function/render/clustered/froxel_grid.h"
#include "runtime/function/render/forward/forward_render_path.h"
#include "runtime/function/render/forward/forward_shading.h"
#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/offscreen_render_target.h"
#include "runtime/function/render/sdfgi/sdfgi_cascade_math.h"
#include "runtime/function/render/shadow/virtual_shadow_map.h"
#include "runtime/function/render/vulkan/secondary_command_buffer_pool.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/scene/light_eval.h"

namespace Blunder {

class GpuDrivenRenderer;
class MeshShadowSystem;
class SdfgiCascadePass;
class ShadowMapTarget;
class SlangCompiler;
class VulkanAllocator;
class VulkanBuffer;
class VulkanContext;
class VulkanTexture;

namespace vulkan_backend {
class VulkanGraphicsPipeline;
}

struct ForwardFrameState;
struct ForwardOpaqueDraw;
struct GpuDrivenDraw;

struct DeferredRenderPathInit {
  VulkanContext* vk_context{nullptr};
  VulkanAllocator* vk_allocator{nullptr};
  SlangCompiler* slang_compiler{nullptr};
  OffscreenRenderTarget* offscreen{nullptr};
  /// Records the shared shadow pass and the post-lighting scene overlay +
  /// transparent secondaries (same UBO ring and Bindless gather as Forward).
  ForwardRenderPath* forward_path{nullptr};
  ShadowMapTarget* shadow_map{nullptr};
  VulkanTexture* fallback_texture{nullptr};
  MeshShadowSystem* mesh_shadows{nullptr};
  SdfgiCascadePass* sdfgi_cascade{nullptr};
  /// When true (Main Viewport & Player), G-buffer / HDR images are owned by
  /// VulkanTransientPool and RenderPasses leave attachments in optimal
  /// attachment layouts for FrameGraph barriers.
  bool frame_graph_managed{false};
};

/// G-buffer mesh UBO shared with engine/shaders/gbuffer.slang /
/// gbuffer_skinned.slang (std140). Bone palettes are a separate SSBO.
struct GBufferMeshUniformData {
  glm::mat4 model{1.0f};
  glm::mat4 view{1.0f};
  glm::mat4 projection{1.0f};
  glm::mat4 normal_matrix{1.0f};
  glm::vec4 base_color_factor{1.0f};
  glm::vec4 material_flags{0.0f};  // x unlit, y has base-color texture
  glm::vec4 metallic_roughness_factors{1.0f, 1.0f, 0.5f, 0.0f};
  glm::vec4 pbr_texture_flags{0.0f};
  glm::uvec4 bindless_texture_indices{0};
  glm::uvec4 receiver{0};
};

/// Lighting UBO shared with engine/shaders/deferred_lighting.slang (std140).
/// Per-receiver light masks live in a storage buffer (14-bit MeshRenderer
/// slots, 16384 entries) so GPU-driven static is not capped at 256.
struct DeferredLightingUniformData {
  glm::mat4 inv_view_projection{1.0f};
  glm::mat4 light_view_projection{1.0f};
  glm::vec4 camera_position{0.0f};
  glm::vec4 shadow_params{0.0f};
  glm::vec4 ambient_color{0.0f};
  glm::vec4 background_color{0.0f};
  glm::vec4 light_count{0.0f};
  glm::mat4 view{1.0f};
  glm::vec4 froxel_screen{1.0f, 1.0f, 1.0f, 1.0f};
  glm::vec4 froxel_z{0.1f, 1000.0f, 32.0f, 64.0f};
  glm::vec4 clustered_params{0.0f};
  GpuSceneLight lights[k_max_deferred_light_list];
  ShadowSamplingUniform shadow_sampling{};
  glm::mat4 view_projection{1.0f};
  glm::vec4 paper_wear_focus_0{0.0f};
  glm::vec4 paper_wear_focus_1{0.0f};
  glm::vec4 sky_top_energy{0.0f};
  glm::vec4 sky_horizon_curve{0.0f};
  glm::vec4 look_flags{0.0f};
  glm::vec4 ssr_params{0.0f};
  glm::vec4 glow_lut{0.0f};
  glm::vec4 sky_sun{0.0f};
  glm::vec4 sdfgi_cascade_origin_cell[k_sdfgi_cascade_count]{};
  glm::vec4 sky_cover{0.0f};
};

static_assert(sizeof(DeferredLightingUniformData) <= 16384,
              "DeferredLightingUniformData must fit minimum Vulkan UBO range");

/// Compute UBO shared with engine/shaders/vrs_sobel.slang (std140).
struct VrsSobelUniformData {
  glm::uvec4 sizes{1, 1, 1, 1};
  glm::vec4 texel{1.0f, 1.0f, 0.1f, 0.0f};
};

/// Graphics UBO shared with engine/shaders/vrs_rate_mask.slang (std140).
struct VrsRateMaskUniformData {
  glm::uvec4 sizes{1, 1, 1, 1};
  glm::vec4 texel{1.0f, 1.0f, 0.0f, 0.0f};
};

/// Compute UBO shared with engine/shaders/froxel_fill.slang (std140).
struct FroxelFillUniformData {
  glm::mat4 view{1.0f};
  glm::mat4 inv_projection{1.0f};
  glm::vec4 screen{1.0f, 1.0f, 1.0f, 1.0f};
  glm::vec4 z_params{0.1f, 1000.0f, 32.0f, 64.0f};
  glm::vec4 light_count{0.0f};
};

static_assert(k_max_deferred_light_list <= 32,
              "receiver light masks store one uint32 bit per list entry");
static_assert(ForwardRenderPath::k_max_opaque_draws <= 256);
static_assert(ForwardRenderPath::k_max_opaque_draws % 4 == 0);

/// Deferred Render Path: opaque static + skinned draws write a G-buffer (three
/// path-owned planes sharing the viewport offscreen depth), a fullscreen
/// lighting pass writes the offscreen color, then scene overlays and
/// blend-transparent draws run Forward inside an offscreen LOAD pass. Editor
/// Viewport, Player, Camera Preview, Mesh Preview, and Thumbnail use this path.
/// `BLUNDER_EDITOR_DEFERRED=0` forces only the editor Viewport back to Forward.
/// Decision: docs/adr/0062-deferred-render-path.md. VRS: docs/adr/0074.
class BLUNDER_CORE_API DeferredRenderPath final {
 public:
  static constexpr uint32_t k_max_receiver_slots =
      ForwardRenderPath::k_max_opaque_draws;
  static constexpr uint32_t k_gbuffer_plane_count = 3;
  /// R32_UINT receiver clear: no opaque geometry wrote this pixel.
  static constexpr uint32_t k_receiver_no_geometry = 0xFFFFFFFFu;
  static constexpr VkFormat k_albedo_ao_format = VK_FORMAT_R8G8B8A8_UNORM;
  static constexpr VkFormat k_normal_metal_rough_format =
      VK_FORMAT_R8G8B8A8_UNORM;
  /// Preferred receiver format (supports >16k GPU-driven instances + flag bits).
  static constexpr VkFormat k_receiver_format = VK_FORMAT_R32_UINT;

  DeferredRenderPath();
  ~DeferredRenderPath();
  DeferredRenderPath(const DeferredRenderPath&) = delete;
  DeferredRenderPath& operator=(const DeferredRenderPath&) = delete;

  void initialize(const DeferredRenderPathInit& init);
  void shutdown();
  void setSdfgiCascadePass(SdfgiCascadePass* sdfgi_cascade);
  /// Owner-thread hook to reload the world 3D LUT (and wait idle if changed)
  /// before FrameGraph recording starts so worker threads never call
  /// vkDeviceWaitIdle.
  void syncWorldLut(const ForwardFrameState& frame_state);
  float lastSdfgiLookFlag() const { return m_last_sdfgi_look_flag; }

  /// Recreates the G-buffer planes and framebuffers for the offscreen extent.
  /// Must run after `OffscreenRenderTarget::resize` (framebuffers reference
  /// the offscreen depth and color views).
  void resize(uint32_t width, uint32_t height);

  /// Destroys G-buffer framebuffers and planes so the offscreen color/depth
  /// views they reference can be destroyed. Call after `vkDeviceWaitIdle`
  /// and before `OffscreenRenderTarget::resize`.
  void dropGpuTargets();

  /// Records the Directional shadow pass then the G-buffer render pass.
  /// Frame graph G-buffer Pass callback (ADR 0069). Barriers stay on the
  /// PRIMARY (ADR 0059).
  void recordGBufferPass(VkCommandBuffer command_buffer,
                         const ForwardFrameState& frame_state,
                         const ForwardOpaqueDraw* opaque_draws,
                         uint32_t opaque_draw_count, uint32_t frame_index,
                         GpuDrivenRenderer* gpu_driven = nullptr,
                         const GpuDrivenDraw* gpu_draws = nullptr,
                         uint32_t gpu_draw_count = 0,
                         SecondaryStream stream = SecondaryStream::viewport);

  /// Records lighting into the offscreen color, then LOAD scene overlay +
  /// transparent. Frame graph Lighting Pass callback (ADR 0069).
  void recordLightingPass(VkCommandBuffer command_buffer,
                          const ForwardFrameState& frame_state,
                          const ForwardOpaqueDraw* opaque_draws,
                          uint32_t opaque_draw_count,
                          const ForwardOpaqueDraw* transparent_draws,
                          uint32_t transparent_draw_count, uint32_t frame_index,
                          GpuDrivenRenderer* gpu_driven = nullptr,
                          SecondaryStream stream = SecondaryStream::viewport,
                          bool draw_overlays = true);

  /// Records lit 3D ribbons into the pre-fog HDR scene buffer (depth-tested
  /// LessOrEqual against scene depth, no depth write) so they participate in
  /// volumetric fog, AgX tonemapping, and the 3D LUT.
  void recordHdrLitRibbons(VkCommandBuffer command_buffer,
                           const ForwardFrameState& frame_state,
                           uint32_t frame_index);

  /// Records the LOAD overlay + blend-transparent pass after an external
  /// fog composite pass when `frame_state.defer_display_to_fog` was true.
  void recordPostLightingPass(VkCommandBuffer command_buffer,
                              const ForwardFrameState& frame_state,
                              const ForwardOpaqueDraw* transparent_draws,
                              uint32_t transparent_draw_count,
                              uint32_t frame_index,
                              SecondaryStream stream = SecondaryStream::viewport,
                              bool draw_overlays = true);

  // Fine-grained FrameGraph-managed stages (used when frame_graph_managed=true).
  void recordGBufferEarly(VkCommandBuffer command_buffer,
                          const ForwardFrameState& frame_state,
                          const ForwardOpaqueDraw* opaque_draws,
                          uint32_t opaque_draw_count, uint32_t frame_index,
                          GpuDrivenRenderer* gpu_driven,
                          VkImageView albedo_view, VkImageView normal_view,
                          VkImageView receiver_view,
                          SecondaryStream stream = SecondaryStream::viewport,
                          uint64_t albedo_id = 0, uint64_t normal_id = 0,
                          uint64_t receiver_id = 0);
  void recordGBufferLate(VkCommandBuffer command_buffer,
                         const ForwardFrameState& frame_state,
                         uint32_t frame_index, GpuDrivenRenderer* gpu_driven,
                         VkImageView albedo_view, VkImageView normal_view,
                         VkImageView receiver_view,
                         SecondaryStream stream = SecondaryStream::viewport,
                         uint64_t albedo_id = 0, uint64_t normal_id = 0,
                         uint64_t receiver_id = 0);
  void recordDepthPostStage(VkCommandBuffer command_buffer,
                            const ForwardFrameState& frame_state,
                            uint32_t frame_index,
                            GpuDrivenRenderer* gpu_driven);
  void recordFroxelFillStage(VkCommandBuffer command_buffer,
                             const ForwardFrameState& frame_state,
                             uint32_t frame_index,
                             bool use_clustered_froxels = true,
                             bool on_async_compute_queue = false);
  void recordLightingStage(VkCommandBuffer command_buffer,
                           const ForwardFrameState& frame_state,
                           const ForwardOpaqueDraw* opaque_draws,
                           uint32_t opaque_draw_count, uint32_t frame_index,
                           GpuDrivenRenderer* gpu_driven,
                           VkImageView albedo_view, VkImageView normal_view,
                           VkImageView receiver_view, VkImageView hdr_view,
                           SecondaryStream stream = SecondaryStream::viewport,
                           uint64_t albedo_id = 0, uint64_t normal_id = 0,
                           uint64_t receiver_id = 0, uint64_t hdr_id = 0,
                           bool use_clustered_froxels = true);
  void recordVrsSobelStage(VkCommandBuffer command_buffer, uint32_t frame_index,
                           uint32_t slot_index,
                           bool frame_graph_managed = false);
  void recordVrsRateMaskStage(VkCommandBuffer command_buffer,
                              uint32_t frame_index, uint32_t slot_index,
                              bool frame_graph_managed = false);
  void recordHdrLitRibbonsStage(VkCommandBuffer command_buffer,
                                const ForwardFrameState& frame_state,
                                uint32_t frame_index, VkImageView hdr_view,
                                uint64_t hdr_id = 0);
  void recordPostLightingStage(
      VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
      const ForwardOpaqueDraw* transparent_draws,
      uint32_t transparent_draw_count, uint32_t frame_index,
      SecondaryStream stream = SecondaryStream::viewport,
      bool draw_overlays = true);

  FrameGraphFormat receiverFormat() const {
    return m_receiver_format == VK_FORMAT_R16_UINT ? FrameGraphFormat::R16_UINT
                                                   : FrameGraphFormat::R32_UINT;
  }
  bool hasHdrPipeline() const {
    return m_lighting_hdr_render_pass != VK_NULL_HANDLE &&
           m_lighting_hdr_pipeline != nullptr;
  }
  VkBuffer froxelIndexBuffer(uint32_t frame_index,
                             uint64_t* out_size = nullptr) const;
  VkBuffer froxelCountBuffer(uint32_t frame_index,
                             uint64_t* out_size = nullptr) const;
  VkImage vrsRateImage(uint32_t slot_index) const;
  VkImageView vrsRateView(uint32_t slot_index) const;
  VkImageLayout vrsRateLayout(uint32_t slot_index) const;
  void setVrsRateLayout(uint32_t slot_index, VkImageLayout layout);
  VkExtent2D vrsRateExtent() const { return {m_rate_width, m_rate_height}; }

  VkImageView hdrSceneView(uint32_t frame_index) const;
  VkImageView worldLutView() const;
  VkSampler worldLutSampler() const { return m_world_lut_sampler; }

  VkRenderPass gbufferRenderPass() const { return m_gbuffer_render_pass; }
  VkRenderPass lightingRenderPass() const { return m_lighting_render_pass; }

  /// Last completed FIF's per-frame froxel overflow (dropped assignments).
  uint32_t froxelDroppedLightAssignments() const {
    return m_froxel_dropped_light_assignments;
  }
  uint64_t froxelDroppedLightAssignmentsTotal() const {
    return m_froxel_dropped_light_assignments_total;
  }
  uint32_t uploadedClusteredLightCount() const {
    return m_uploaded_clustered_light_count;
  }

  bool vrsAttachmentEnabled() const;
  bool vrsDevice() const { return m_vrs_device; }
  VkExtent2D fragmentShadingRateTexelSize() const { return m_fsr_texel; }

 private:
  struct GBufferSlot {
    VkImage images[k_gbuffer_plane_count]{};
    VmaAllocation allocations[k_gbuffer_plane_count]{};
    VkImageView views[k_gbuffer_plane_count]{};
    VkFramebuffer gbuffer_framebuffer{VK_NULL_HANDLE};
    VkFramebuffer lighting_framebuffer{VK_NULL_HANDLE};
    VkImage hdr_color_image{VK_NULL_HANDLE};
    VmaAllocation hdr_color_allocation{VK_NULL_HANDLE};
    VkImageView hdr_color_view{VK_NULL_HANDLE};
    VkFramebuffer lighting_hdr_framebuffer{VK_NULL_HANDLE};
    VkFramebuffer hdr_ribbon_framebuffer{VK_NULL_HANDLE};
    VkImage rate_image{VK_NULL_HANDLE};
    VmaAllocation rate_allocation{VK_NULL_HANDLE};
    VkImageView rate_view{VK_NULL_HANDLE};
    VkImageLayout rate_layout{VK_IMAGE_LAYOUT_UNDEFINED};
    VkFramebuffer lighting_vrs_framebuffer{VK_NULL_HANDLE};
  };

  void createRenderPasses();
  void destroyRenderPasses();
  void createLightingVrsRenderPass();
  /// Drop rate images, VRS FBs/pipelines/RPs, and keep 1×1 lighting. Never FATAL.
  void teardownAttachmentVrs();
  void createPipelines();
  void destroyPipelines();
  void createDescriptorResources();
  void destroyDescriptorResources();
  void createWorldLutResources(const eastl::string& lut_path = {});
  void destroyWorldLutResources();
  void createSdfgiFallbackResources();
  void destroySdfgiFallbackResources();
  void writeSdfgiProbeDescriptors(uint32_t frame_index);
  void createSlot(uint32_t slot_index);
  void createSlotFramebuffers(uint32_t slot_index);
  void destroySlot(uint32_t slot_index);
  void destroySlots();
  void clearRateImages();

  bool prepareViewportRecord(uint32_t frame_index, VkExtent2D* extent,
                             uint32_t* slot_index) const;
  void drawGBufferList(VkCommandBuffer cmd, const ForwardFrameState& frame_state,
                       const ForwardOpaqueDraw* opaque_draws,
                       uint32_t opaque_draw_count, uint32_t frame_index);
  void uploadFroxelUniforms(const ForwardFrameState& frame_state,
                            uint32_t frame_index, bool use_clustered_froxels);
  void uploadLightingUniforms(const ForwardFrameState& frame_state,
                              const ForwardOpaqueDraw* opaque_draws,
                              uint32_t opaque_draw_count, uint32_t frame_index,
                              GpuDrivenRenderer* gpu_driven,
                              bool use_clustered_froxels);
  void barrierLightingHostWrites(VkCommandBuffer cmd, uint32_t frame_index) const;
  void writeLightingDescriptors(uint32_t frame_index, uint32_t slot_index);
  void writeLightingDescriptorsForViews(uint32_t frame_index,
                                        uint32_t slot_index,
                                        VkImageView albedo_view,
                                        VkImageView normal_view,
                                        VkImageView receiver_view,
                                        uint64_t albedo_id = 0,
                                        uint64_t normal_id = 0,
                                        uint64_t receiver_id = 0);
  void ensureFgGBufferFramebuffer(uint32_t slot_index, VkImageView albedo_view,
                                  VkImageView normal_view,
                                  VkImageView receiver_view,
                                  VkImageView depth_view,
                                  uint64_t albedo_id = 0,
                                  uint64_t normal_id = 0,
                                  uint64_t receiver_id = 0);
  void ensureFgHdrFramebuffers(uint32_t slot_index, VkImageView hdr_view,
                               VkImageView depth_view, uint64_t hdr_id = 0);
  void writeFroxelDescriptors(uint32_t frame_index);
  void writeVrsSobelDescriptors(uint32_t frame_index, uint32_t slot_index);
  void writeVrsMaskDescriptors(uint32_t frame_index, uint32_t slot_index);
  void createFroxelFillPipeline();
  void destroyFroxelFillPipeline();
  void createVrsSobelPipeline();
  void destroyVrsSobelPipeline();
  void recreateFroxelGridBuffers(uint32_t width, uint32_t height);
  void recordFroxelFill(VkCommandBuffer cmd, const ForwardFrameState& frame_state,
                        uint32_t frame_index,
                        bool skip_output_shader_barriers = false);
  void recordVrsSobel(VkCommandBuffer cmd, uint32_t frame_index,
                      uint32_t slot_index, bool frame_graph_managed = false);
  void recordVrsRateMask(VkCommandBuffer cmd, uint32_t frame_index,
                         uint32_t slot_index, VkExtent2D extent,
                         bool frame_graph_managed = false);
  void cmdBarrierForLoadPass(VkCommandBuffer cmd);

  VulkanContext* m_vk_context{nullptr};
  VulkanAllocator* m_vk_allocator{nullptr};
  SlangCompiler* m_slang_compiler{nullptr};
  OffscreenRenderTarget* m_offscreen{nullptr};
  ForwardRenderPath* m_forward_path{nullptr};
  ShadowMapTarget* m_shadow_map{nullptr};
  VulkanTexture* m_fallback_texture{nullptr};
  MeshShadowSystem* m_mesh_shadows{nullptr};
  SdfgiCascadePass* m_sdfgi_cascade{nullptr};

  uint32_t m_width{0};
  uint32_t m_height{0};
  VkFormat m_receiver_format{k_receiver_format};
  bool m_frame_graph_managed{false};

  VkRenderPass m_gbuffer_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_gbuffer_load_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_lighting_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_lighting_hdr_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_hdr_ribbon_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_lighting_vrs_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_rate_mask_render_pass{VK_NULL_HANDLE};
  eastl::array<GBufferSlot, OffscreenRenderTarget::k_buffer_count> m_slots{};
  bool m_vrs_device{false};
  VkExtent2D m_fsr_texel{1, 1};
  uint32_t m_rate_width{0};
  uint32_t m_rate_height{0};

  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline> m_gbuffer_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline>
      m_skinned_gbuffer_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline> m_lighting_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline>
      m_lighting_hdr_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline>
      m_lit_ribbon_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline>
      m_lighting_vrs_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline> m_rate_mask_pipeline;
  VkDescriptorPool m_hdr_ribbon_descriptor_pool{VK_NULL_HANDLE};
  eastl::array<VkDescriptorSet, VulkanSync::k_max_frames_in_flight>
      m_hdr_ribbon_descriptor_sets{};
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_hdr_ribbon_uniform_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_hdr_ribbon_segment_buffers;
  void createHdrRibbonResources();
  void destroyHdrRibbonResources();
  void ensureHdrRibbonCapacity(uint32_t frame_slot, uint32_t segment_count);

  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_gbuffer_uniform_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_skinned_gbuffer_uniform_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_skinned_bone_palette_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_lighting_uniform_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_receiver_mask_buffers;
  VkDescriptorPool m_descriptor_pool{VK_NULL_HANDLE};
  eastl::vector<VkDescriptorSet> m_gbuffer_descriptor_sets;
  eastl::vector<VkDescriptorSet> m_skinned_gbuffer_descriptor_sets;
  eastl::array<VkDescriptorSet, VulkanSync::k_max_frames_in_flight>
      m_lighting_descriptor_sets{};

  VkDescriptorSetLayout m_froxel_fill_set_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_froxel_fill_pipe_layout{VK_NULL_HANDLE};
  VkPipeline m_froxel_fill_pipeline{VK_NULL_HANDLE};
  eastl::array<VkDescriptorSet, VulkanSync::k_max_frames_in_flight>
      m_froxel_fill_descriptor_sets{};
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_froxel_fill_ubos;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_clustered_light_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_froxel_index_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_froxel_count_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_froxel_overflow_buffers;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_froxel_overflow_readbacks;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_clustered_mask_buffers;
  FroxelGridDim m_froxel_dim{};
  uint32_t m_uploaded_clustered_light_count{0};
  uint32_t m_froxel_dropped_light_assignments{0};
  uint64_t m_froxel_dropped_light_assignments_total{0};

  eastl::vector<uint32_t> m_receiver_mask_cpu;
  eastl::vector<uint32_t> m_clustered_mask_cpu;
  GpuSceneLight m_cached_clustered_gpu[k_max_clustered_lights]{};
  uint64_t m_lighting_mask_fingerprint{0};
  uint64_t m_uploaded_lighting_mask_fingerprint[VulkanSync::k_max_frames_in_flight]{};
  uint64_t m_light_membership_fingerprint{0};
  uint64_t m_clustered_light_data_fingerprint{0};
  uint64_t m_uploaded_clustered_light_data_fingerprint[VulkanSync::k_max_frames_in_flight]{};
  eastl::array<uint32_t, VulkanSync::k_max_frames_in_flight> m_lighting_desc_slot{
      ~0u, ~0u};
  eastl::array<eastl::array<VkImageView, k_gbuffer_plane_count>,
               VulkanSync::k_max_frames_in_flight>
      m_lighting_desc_views{};
  eastl::array<eastl::array<uint64_t, k_gbuffer_plane_count>,
               VulkanSync::k_max_frames_in_flight>
      m_lighting_desc_ids{};
  eastl::array<eastl::array<VkImageView, k_gbuffer_plane_count + 1>,
               OffscreenRenderTarget::k_buffer_count>
      m_bound_gbuffer_views{};
  eastl::array<eastl::array<uint64_t, k_gbuffer_plane_count>,
               OffscreenRenderTarget::k_buffer_count>
      m_bound_gbuffer_ids{};
  eastl::array<eastl::array<VkImageView, 2>,
               OffscreenRenderTarget::k_buffer_count>
      m_bound_hdr_views{};
  eastl::array<uint64_t, OffscreenRenderTarget::k_buffer_count>
      m_bound_hdr_ids{};
  eastl::array<uint8_t, VulkanSync::k_max_frames_in_flight> m_froxel_desc_written{};

  VkDescriptorSetLayout m_vrs_sobel_set_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_vrs_sobel_pipe_layout{VK_NULL_HANDLE};
  VkPipeline m_vrs_sobel_pipeline{VK_NULL_HANDLE};
  eastl::array<VkDescriptorSet, VulkanSync::k_max_frames_in_flight>
      m_vrs_sobel_descriptor_sets{};
  eastl::array<VkDescriptorSet, VulkanSync::k_max_frames_in_flight>
      m_vrs_mask_descriptor_sets{};
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_vrs_sobel_ubos;
  eastl::vector<eastl::unique_ptr<VulkanBuffer>> m_vrs_mask_ubos;
  eastl::unique_ptr<VulkanTexture> m_world_lut_texture;
  VkSampler m_world_lut_sampler{VK_NULL_HANDLE};
  eastl::string m_loaded_lut_path;
  VkImage m_sdfgi_fallback_image{VK_NULL_HANDLE};
  VmaAllocation m_sdfgi_fallback_allocation{VK_NULL_HANDLE};
  VkImageView m_sdfgi_fallback_view{VK_NULL_HANDLE};
  eastl::array<eastl::array<VkImageView, k_sdfgi_cascade_count>,
               VulkanSync::k_max_frames_in_flight>
      m_bound_sdfgi_probe_views{};
  float m_last_sdfgi_look_flag{0.0f};
};

}  // namespace Blunder
