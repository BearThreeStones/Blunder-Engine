#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include "runtime/function/render/gpu_driven/gpu_driven_types.h"
#include "runtime/function/render/slang/shader_resource_layout.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"

namespace Blunder {

class GpuMesh;
class JobSystem;
class MeshShadowSystem;
class SlangCompiler;
class ShadowMapTarget;
class VulkanAllocator;
class VulkanBuffer;
class VulkanContext;
class VulkanPipeline;
class VulkanTexture;
struct ForwardFrameState;
struct RenderPosePatch;

class BLUNDER_CORE_API GpuDrivenRenderer final {
 public:
  static constexpr uint32_t k_parallel_min_grain = 128u;

  GpuDrivenRenderer();
  ~GpuDrivenRenderer();

  void initialize(VulkanContext* context, VulkanAllocator* allocator,
                  SlangCompiler* compiler, VkRenderPass offscreen_pass,
                  VkRenderPass shadow_pass, VkRenderPass gbuffer_pass);
  void setMeshShadows(MeshShadowSystem* mesh_shadows) {
    m_mesh_shadows = mesh_shadows;
  }
  void shutdown();
  void resizeHiZ(uint32_t width, uint32_t height);
  /// Drop previous-scene HiZ so the first record of a new document does not
  /// occlusion-cull courtyard meshlets against the old depth pyramid.
  void invalidateSceneOcclusion();
  /// Force packDraws / instance upload without resetting Hi-Z pyramids.
  void invalidatePackedIdentity();
  /// RenderSystem draw-list generation. Unchanged + packed identity means
  /// `uploadAndCull` reuses the last sorted list and skips copy/sort/hash.
  void setDrawListGeneration(uint64_t generation) {
    m_source_draw_generation = generation;
  }
  /// Pose-only update of one packed / sorted instance. Does not change identity.
  void patchInstanceWorld(EntityId entity_id, const glm::mat4& model);
  /// Batch pose-only update of packed / sorted instances with O(1) stamp
  /// deduplication and parallel normal-matrix computation.
  void patchInstanceWorldsBatch(const RenderPosePatch* patches, size_t count,
                                JobSystem* job_system = nullptr);

  /// Optional JobSystem override mirrored from RenderSystem. Setting nullptr
  /// forces serial execution in uploadAndCull even when the global JobSystem
  /// is live.
  void setJobSystem(JobSystem* job_system) {
    m_job_system_override = job_system;
    m_has_job_system_override = true;
  }
  void clearJobSystemOverride() {
    m_job_system_override = nullptr;
    m_has_job_system_override = false;
  }
  JobSystem* resolveJobSystem() const;

  /// Headless test helpers (no Vulkan initialization required).
  void seedInstancesForHeadlessTest(const GpuDrivenDraw* draws, uint32_t count);
  void setPackedIndexForHeadlessTest(uint32_t slot, uint32_t packed_index);
  void updateInstanceTransformsForHeadlessTest(const GpuDrivenDraw* draws,
                                               uint32_t count,
                                               JobSystem* job_system = nullptr);
  const eastl::vector<GpuDrivenDraw>& sortedDraws() const {
    return m_sorted_draws;
  }
  const eastl::vector<GpuDrivenInstanceGpu>& instanceCpu() const {
    return m_instance_cpu;
  }
  uint64_t packedFingerprint() const { return m_packed_fingerprint; }
  uint64_t uploadedFingerprint(uint32_t frame) const {
    return m_uploaded_fingerprint[frame % k_frames];
  }

  static constexpr uint32_t k_viewport_view_slot = 0u;
  static constexpr uint32_t k_camera_preview_view_slot = 1u;
  static constexpr uint32_t k_view_slots = 2u;

  static uint32_t viewSlotForCameraPreview(bool is_camera_preview) {
    return is_camera_preview ? k_camera_preview_view_slot : k_viewport_view_slot;
  }

  void uploadAndCull(VkCommandBuffer cmd, uint32_t frame,
                     const GpuDrivenDraw* draws, uint32_t count,
                     const ForwardFrameState& frame_state, bool enable_hiz,
                     bool copy_hud_counts, uint32_t view_slot = k_viewport_view_slot);
  void recordShadowCull(VkCommandBuffer cmd, uint32_t frame,
                        const ForwardFrameState& frame_state);

  void recordOpaqueIndirect(VkCommandBuffer cmd, uint32_t frame,
                            const ForwardFrameState& frame_state, bool late,
                            ShadowMapTarget* shadow, VulkanTexture* fallback);
  void recordGBufferIndirect(VkCommandBuffer cmd, uint32_t frame,
                             const ForwardFrameState& frame_state, bool late,
                             VulkanTexture* fallback,
                             uint32_t view_slot = k_viewport_view_slot);
  void recordShadowIndirect(VkCommandBuffer cmd, uint32_t frame,
                            const ForwardFrameState& frame_state);
  /// Frustum-cull opaque casters for one shadow view into the shadow compact
  /// buffers, optionally packing indirect mesh-task commands. False when this
  /// frame's per-page uniform ring is full; the caller must not draw that page.
  bool cullShadowView(VkCommandBuffer cmd, uint32_t frame,
                      const glm::mat4& view_projection, const uint32_t* link_ids,
                      uint32_t link_count, bool pack_mesh_tasks = false);
  /// True when `prepareShadowIndexedPage` / `recordShadowIndexedPage` can run.
  bool canUseShadowIndexedPage() const;
  /// Next `cullShadowView` calls in `frame` start at ring slot 0.
  void resetShadowPageCull(uint32_t frame);
  /// Flush persistently-mapped shadow UBO ranges written during the frame.
  void flushShadowUbos(uint32_t frame);
  /// Store this page's view-projection in the shadow uniform ring. Call after
  /// `cullShadowView` and before the depth render pass.
  bool prepareShadowIndexedPage(VkCommandBuffer cmd, uint32_t frame,
                                const glm::mat4& view_projection);
  /// Indexed meshlet draw of the page prepared above. Mesh-task shadow draws
  /// on this GPU packed casters and then wrote no real triangles, so pages
  /// stayed cleared (blank lit gaps) or picked up a few blocks that did not
  /// sit on the trunks.
  void recordShadowIndexedPage(VkCommandBuffer cmd, uint32_t frame);
  /// Retest the Hi-Z late list against the current-frame pyramid and rebuild
  /// late indirect commands. Call after the early draw and Hi-Z build.
  void resolveLateOcclusion(VkCommandBuffer cmd, uint32_t frame,
                            const glm::mat4& view_projection,
                            const glm::vec3& camera);

  struct MeshBatchView {
    GpuMesh* mesh{nullptr};
    uint32_t meshlet_first{0};
    uint32_t meshlet_count{0};
    uint32_t expanded_first{0};
  };
  uint32_t meshBatchCount() const {
    return static_cast<uint32_t>(m_batches.size());
  }
  bool copyMeshBatch(uint32_t index, MeshBatchView& out) const;
  VkBuffer gpuInstanceBuffer(uint32_t frame) const;
  VkBuffer gpuMeshletBuffer(uint32_t frame) const;
  VkBuffer earlyIndirectBuffer(uint32_t frame, uint64_t* out_size = nullptr) const;
  VkBuffer lateIndirectBuffer(uint32_t frame, uint64_t* out_size = nullptr) const;
  VkBuffer shadowIndirectCommands(uint32_t frame) const;
  VkBuffer shadowCompactIds(uint32_t frame) const;
  void recordShadowMeshTaskDraw(VkCommandBuffer cmd, uint32_t frame,
                                uint32_t batch_index, uint32_t meshlet_count);

  void recordBuildHiZ(VkCommandBuffer cmd, uint32_t frame, VkImageView depth_view,
                      uint32_t width, uint32_t height,
                      VkImage depth_image = VK_NULL_HANDLE);

  bool meshShadersEnabled() const { return m_mesh_shaders_enabled; }
  bool hizEnabled() const { return m_hiz_effective_enabled; }
  bool latePassEnabled() const;
  uint32_t instanceCount() const { return m_instance_count; }
  uint32_t batchCount() const {
    return static_cast<uint32_t>(m_batches.size());
  }
  /// Early + late compact surviving meshlet indirect commands (last harvested
  /// in-flight slot). Not a vkCmd* count.
  uint32_t survivingIndirectCount() const {
    return m_surviving_early + m_surviving_late;
  }
  void harvestHudCounts(uint32_t frame);
  const eastl::vector<GpuDrivenDraw>& packedDraws() const {
    return m_packed_draws;
  }

 private:
  static constexpr uint32_t k_frames = VulkanSync::k_max_frames_in_flight;
  static constexpr uint32_t k_shadow_page_slots = 640u;
  static constexpr uint32_t k_max_hiz_mips = 12u;
  static constexpr uint32_t k_max_mesh_batches = 1024u;

  struct MeshBatch {
    GpuMesh* mesh{nullptr};
    uint32_t meshlet_first{0};
    uint32_t meshlet_count{0};
    uint32_t expanded_first{0};
    uint32_t instance_first{0};
    uint32_t instance_count{0};
    glm::vec3 world_min{0.0f};
    glm::vec3 world_max{0.0f};
    bool has_world_bounds{false};
  };

  struct FrameBuffers {
    eastl::unique_ptr<VulkanBuffer> instances;
    eastl::unique_ptr<VulkanBuffer> meshlets;
    eastl::unique_ptr<VulkanBuffer> early_cmds;
    eastl::unique_ptr<VulkanBuffer> late_cmds;
    eastl::unique_ptr<VulkanBuffer> shadow_cmds;
    eastl::unique_ptr<VulkanBuffer> early_counts;
    eastl::unique_ptr<VulkanBuffer> late_counts;
    eastl::unique_ptr<VulkanBuffer> shadow_counts;
    /// One VkDrawMeshTasksIndirectCommandEXT per MeshBatch (surviving groupCount).
    eastl::unique_ptr<VulkanBuffer> early_mesh_task_cmds;
    eastl::unique_ptr<VulkanBuffer> late_mesh_task_cmds;
    eastl::unique_ptr<VulkanBuffer> shadow_mesh_task_cmds;
    /// 0/1 draw counts for DrawMeshTasksIndirectCountEXT (skip empty batches).
    eastl::unique_ptr<VulkanBuffer> early_mesh_task_draw_counts;
    eastl::unique_ptr<VulkanBuffer> late_mesh_task_draw_counts;
    eastl::unique_ptr<VulkanBuffer> shadow_mesh_task_draw_counts;
    eastl::unique_ptr<VulkanBuffer> early_count_readback;
    eastl::unique_ptr<VulkanBuffer> late_count_readback;
    eastl::unique_ptr<VulkanBuffer> batch_bases;
    eastl::unique_ptr<VulkanBuffer> unique_counts;
    eastl::unique_ptr<VulkanBuffer> unique_firsts;
    eastl::unique_ptr<VulkanBuffer> compact_bases;
    eastl::unique_ptr<VulkanBuffer> unique_batch;
    eastl::unique_ptr<VulkanBuffer> unique_expanded;
    eastl::unique_ptr<VulkanBuffer> early_instance_counts;
    eastl::unique_ptr<VulkanBuffer> late_instance_counts;
    eastl::unique_ptr<VulkanBuffer> shadow_instance_counts;
    eastl::unique_ptr<VulkanBuffer> early_compact_ids;
    eastl::unique_ptr<VulkanBuffer> late_compact_ids;
    eastl::unique_ptr<VulkanBuffer> shadow_compact_ids;
    eastl::unique_ptr<VulkanBuffer> cull_ubo[k_view_slots];
    eastl::unique_ptr<VulkanBuffer> shadow_cull_ubo;
    eastl::unique_ptr<VulkanBuffer> retest_ubo;
    eastl::unique_ptr<VulkanBuffer> emit_ubo[k_view_slots];
    eastl::unique_ptr<VulkanBuffer> shadow_emit_ubo;
    eastl::unique_ptr<VulkanBuffer> mesh_task_pack_ubo[k_view_slots];
    eastl::unique_ptr<VulkanBuffer> shadow_mesh_task_pack_ubo;
    eastl::unique_ptr<VulkanBuffer> view_ubo;
    eastl::unique_ptr<VulkanBuffer> gbuffer_ubo[k_view_slots];
    eastl::unique_ptr<VulkanBuffer> shadow_ubo;
    eastl::unique_ptr<VulkanBuffer> hiz_ubos[k_max_hiz_mips];
  };

  struct HizPyramid {
    VkImage image{VK_NULL_HANDLE};
    VmaAllocation allocation{VK_NULL_HANDLE};
    VkImageView sampled_view{VK_NULL_HANDLE};
    VkImageView mip_views[k_max_hiz_mips]{};
    uint32_t width{0};
    uint32_t height{0};
    uint32_t mip_count{0};
    bool built{false};
  };

  void createPipelines(VkRenderPass offscreen_pass, VkRenderPass shadow_pass,
                       VkRenderPass gbuffer_pass);
  void destroyPipelines();
  void createBuffers();
  void destroyBuffers();
  void createDescriptors();
  void destroyDescriptors();
  void createComputePipeline(const char* shader_path, const uint32_t* bindings,
                             const uint32_t* sets, uint32_t binding_count,
                             const ShaderDescriptorKind* kinds,
                             VkDescriptorSetLayout* layout, VkPipelineLayout* pipe_layout,
                             VkPipeline* pipeline, bool dynamic_uniform = false);
  void createMeshPipeline(VkRenderPass render_pass);
  void createGBufferMeshPipeline(VkRenderPass render_pass);
  void destroyHiz();
  void createHiz(uint32_t width, uint32_t height, bool allocate_full = false);
  void ensureHizAllocated(uint32_t frame);
  void packDraws(const GpuDrivenDraw* draws, uint32_t count,
                 const ForwardFrameState& frame_state);
  void updateBatchBoundsForInstance(uint32_t instance_index,
                                    const glm::mat4& model);
  void updateInstanceTransforms(const GpuDrivenDraw* draws, uint32_t count,
                                JobSystem* job_system = nullptr);
  void updateCullDescriptors(uint32_t frame, VkDescriptorSet set, VulkanBuffer* ubo,
                             VkImageView hiz_view, bool hiz_enabled, bool shadow);
  void updateEmitDescriptors(uint32_t frame, bool shadow,
                             uint32_t view_slot = k_viewport_view_slot);
  void dispatchCull(VkCommandBuffer cmd, uint32_t frame, VkDescriptorSet set,
                    VulkanBuffer* ubo, const glm::mat4& view_projection,
                    const glm::vec3& camera, bool hiz_enabled, bool skip_cone,
                    bool shadow, bool casters_only, const uint32_t* link_ids,
                    uint32_t link_count, VkDeviceSize ubo_offset);
  void dispatchHizRetest(VkCommandBuffer cmd, uint32_t frame,
                         const glm::mat4& view_projection, const glm::vec3& camera);
  void dispatchShadowMeshTaskPack(VkCommandBuffer cmd, uint32_t frame);
  bool compactIndirectEnabled() const;
  void dispatchEmit(VkCommandBuffer cmd, uint32_t frame, bool shadow,
                    uint32_t view_slot = k_viewport_view_slot,
                    bool pack_mesh_tasks = true);
  void updateMeshTaskPackDescriptors(uint32_t frame, bool shadow,
                                     uint32_t view_slot = k_viewport_view_slot);
  void dispatchMeshTaskCmdPack(VkCommandBuffer cmd, uint32_t frame,
                               uint32_t view_slot = k_viewport_view_slot);
  bool meshTaskSurvivingDispatchEnabled() const;
  void recordMeshTasksForBatch(VkCommandBuffer cmd, uint32_t frame, bool late,
                               uint32_t batch_i, uint32_t meshlet_count,
                               bool shadow_view);
  void copyHudCounts(VkCommandBuffer cmd, uint32_t frame);
  void recordIndirectBatches(VkCommandBuffer cmd, uint32_t frame, bool late,
                             bool gbuffer, bool shadow, ShadowMapTarget* shadow_map,
                             VulkanTexture* fallback, bool draw_all_unique = false,
                             uint32_t view_slot = k_viewport_view_slot);
  void recordGBufferMeshIndirect(VkCommandBuffer cmd, uint32_t frame, bool late);
  void writePbrDescriptors(uint32_t frame, ShadowMapTarget* shadow,
                           VulkanTexture* fallback, bool late);
  void writeGBufferDescriptors(uint32_t frame, bool late,
                               uint32_t view_slot = k_viewport_view_slot);
  void writeShadowDescriptors(uint32_t frame);

  VulkanContext* m_context{nullptr};
  VulkanAllocator* m_allocator{nullptr};
  SlangCompiler* m_compiler{nullptr};
  MeshShadowSystem* m_mesh_shadows{nullptr};
  JobSystem* m_job_system_override{nullptr};
  bool m_has_job_system_override{false};
  bool m_mesh_shaders_enabled{false};

  eastl::unique_ptr<VulkanPipeline> m_pbr_pipeline;
  eastl::unique_ptr<VulkanPipeline> m_gbuffer_pipeline;
  eastl::unique_ptr<VulkanPipeline> m_shadow_pipeline;

  VkDescriptorSetLayout m_cull_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_cull_pipe_layout{VK_NULL_HANDLE};
  VkPipeline m_cull_pipeline{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_emit_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_emit_pipe_layout{VK_NULL_HANDLE};
  VkPipeline m_emit_pipeline{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_mesh_task_pack_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_mesh_task_pack_pipe_layout{VK_NULL_HANDLE};
  VkPipeline m_mesh_task_pack_pipeline{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_hiz_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_hiz_pipe_layout{VK_NULL_HANDLE};
  VkPipeline m_hiz_pipeline{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_retest_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_retest_pipe_layout{VK_NULL_HANDLE};
  VkPipeline m_retest_pipeline{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_mesh_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_mesh_pipe_layout{VK_NULL_HANDLE};
  VkPipeline m_mesh_pipeline{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_gbuffer_mesh_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_gbuffer_mesh_pipe_layout{VK_NULL_HANDLE};
  VkPipeline m_gbuffer_mesh_pipeline{VK_NULL_HANDLE};

  VkDescriptorPool m_descriptor_pool{VK_NULL_HANDLE};
  VkDescriptorSet m_cull_sets[k_frames][k_view_slots]{};
  VkDescriptorSet m_shadow_cull_sets[k_frames]{};
  VkDescriptorSet m_emit_sets[k_frames][k_view_slots]{};
  VkDescriptorSet m_shadow_emit_sets[k_frames]{};
  VkDescriptorSet m_mesh_task_pack_sets[k_frames][k_view_slots]{};
  VkDescriptorSet m_shadow_mesh_task_pack_sets[k_frames]{};
  VkDescriptorSet m_hiz_sets[k_frames][k_max_hiz_mips]{};
  VkDescriptorSet m_retest_sets[k_frames]{};
  VkDescriptorSet m_pbr_sets[k_frames]{};
  VkDescriptorSet m_gbuffer_sets[k_frames][k_view_slots][2]{};
  VkDescriptorSet m_shadow_sets[k_frames]{};
  VkDescriptorSet m_shadow_page_sets[k_frames][k_shadow_page_slots]{};
  uint32_t m_shadow_page_cursor[k_frames]{};
  uint32_t m_shadow_page_bound[k_frames]{};
  VkDescriptorSet m_mesh_sets[k_frames][2][k_max_mesh_batches]{};
  VkDescriptorSet m_gbuffer_mesh_sets[k_frames][2][k_max_mesh_batches]{};

  FrameBuffers m_frames[k_frames];
  eastl::unique_ptr<VulkanBuffer> m_shadow_dummy_ssbo;
  HizPyramid m_hiz[k_frames];
  bool m_shadow_cull_desc_written[k_frames]{};
  bool m_shadow_emit_desc_written[k_frames]{};
  bool m_shadow_page_desc_written[k_frames][k_shadow_page_slots]{};
  bool m_static_buffers_barriered[k_frames]{};
  glm::vec4 m_shadow_page_planes[k_frames][6]{};
  uint32_t m_shadow_cull_flushed[k_frames]{};
  uint32_t m_shadow_page_flushed[k_frames]{};
  eastl::vector<uint32_t> m_instance_batch_index;
  VkSampler m_hiz_sampler{VK_NULL_HANDLE};
  VkImage m_dummy_hiz_image{VK_NULL_HANDLE};
  VmaAllocation m_dummy_hiz_alloc{VK_NULL_HANDLE};
  VkImageView m_dummy_hiz_view{VK_NULL_HANDLE};

  eastl::vector<GpuDrivenDraw> m_sorted_draws;
  uint64_t m_source_draw_generation{0};
  uint64_t m_sorted_draw_generation{~0ull};
  eastl::vector<GpuDrivenDraw> m_packed_draws;
  eastl::vector<uint32_t> m_packed_index_by_entity;
  struct ResolvedInstancePatch {
    uint32_t packed_index{0};
    EntityId entity_id{k_invalid_entity_id};
    glm::mat4 model{1.0f};
  };
  eastl::vector<uint32_t> m_batch_slot_stamp;
  eastl::vector<uint32_t> m_batch_slot_task_idx;
  uint32_t m_batch_stamp{0};
  eastl::vector<ResolvedInstancePatch> m_patch_batch_scratch;
  eastl::vector<MeshBatch> m_batches;
  eastl::vector<GpuDrivenInstanceGpu> m_instance_cpu;
  eastl::vector<GpuDrivenMeshletGpu> m_meshlet_cpu;
  eastl::vector<uint32_t> m_batch_base_cpu;
  eastl::vector<uint32_t> m_unique_count_cpu;
  eastl::vector<uint32_t> m_unique_first_cpu;
  eastl::vector<uint32_t> m_compact_base_cpu;
  eastl::vector<uint32_t> m_unique_batch_cpu;
  eastl::vector<uint32_t> m_unique_expanded_cpu;
  uint32_t m_instance_count{0};
  uint32_t m_meshlet_count{0};
  uint32_t m_unique_meshlet_count{0};
  uint32_t m_surviving_early{0};
  uint32_t m_surviving_late{0};
  uint32_t m_hud_copied_batches[k_frames]{};
  uint32_t m_shadow_cull_cursor[k_frames]{};
  bool m_logged_shadow_cull_overflow{false};
  uint32_t m_hiz_width{0};
  uint32_t m_hiz_height{0};
  bool m_hiz_effective_enabled{false};
  bool m_late_pass_enabled{false};
  uint64_t m_packed_fingerprint{0};
  uint64_t m_identity_fingerprint{0};
  uint64_t m_transform_fingerprint{0};
  uint64_t m_mask_fingerprint{0};
  uint64_t m_lights_fingerprint{0};
  uint64_t m_uploaded_fingerprint[k_frames]{};
  uint64_t m_uploaded_identity_fingerprint[k_frames]{};
  VkImageView m_hiz_bound_src[k_frames][k_max_hiz_mips]{};
  VkImageView m_hiz_bound_dst[k_frames][k_max_hiz_mips]{};
  VkImageView m_cull_hiz_bound[k_frames][k_view_slots]{};
  VkImageView m_shadow_cull_hiz_bound[k_frames]{};
};

}  // namespace Blunder
