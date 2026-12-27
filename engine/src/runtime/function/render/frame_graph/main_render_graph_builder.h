#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <functional>

#include "runtime/function/render/frame_graph/frame_graph.h"

namespace Blunder {

enum class MainRenderSurfaceOutput : uint8_t {
  ZeroCopyShaderRead = 0,
  CpuReadbackTransferSrc = 1,
};

struct MainRenderGraphConfig {
  uint32_t width{0};
  uint32_t height{0};
  uint32_t shadow_width{1024};
  uint32_t shadow_height{1024};
  uint32_t vrs_rate_width{1};
  uint32_t vrs_rate_height{1};
  uint32_t fog_grid_x{1};
  uint32_t fog_grid_y{1};
  uint32_t fog_grid_z{1};
  FrameGraphFormat color_format{FrameGraphFormat::R8G8B8A8_UNORM};
  FrameGraphFormat depth_format{FrameGraphFormat::D32_SFLOAT};
  FrameGraphFormat gbuffer_receiver_format{FrameGraphFormat::R32_UINT};

  bool use_deferred{true};
  bool use_hdr_for_fog{false};
  bool enable_shadows{false};
  bool enable_gpu_driven{false};
  bool enable_late_occlusion{false};
  bool enable_vsm_page_mark{false};
  bool enable_vrs{false};
  bool enable_vrs_rate_mask{false};
  bool enable_froxel_heatmap{false};
  bool enable_hdr_ribbons{false};
  bool enable_post_lighting{true};
  bool enable_outline{false};
  bool enable_overlay_lines{false};
  bool enable_overlay_aa{false};
  bool enable_volumetric_fog{false};
  bool enable_ssao{false};
  bool enable_dof{false};
  bool enable_sdfgi_update{false};
  bool enable_sdfgi_slice_debug{false};
  bool enable_debug_draw{false};
  bool enable_screen_overlays{false};
  MainRenderSurfaceOutput surface_output{
      MainRenderSurfaceOutput::ZeroCopyShaderRead};
};

struct MainRenderGraphExternalResources {
  rhi::IGpuTexture* viewport_color{nullptr};
  rhi::IGpuTexture* viewport_depth{nullptr};
  rhi::IGpuTexture* shadow_map{nullptr};
  rhi::IGpuTexture* vrs_rate_prev{nullptr};
  rhi::IGpuTexture* vrs_rate_curr{nullptr};
  rhi::IGpuTexture* volumetric_fog_integrated{nullptr};
  rhi::IGpuTexture* overlay_lines_color{nullptr};
  rhi::IGpuBuffer* gpu_driven_indirect{nullptr};
  uint64_t gpu_driven_indirect_bytes{0};
  rhi::IGpuBuffer* gpu_driven_late_indirect{nullptr};
  uint64_t gpu_driven_late_indirect_bytes{0};
  rhi::IGpuBuffer* froxel_grid{nullptr};
  uint64_t froxel_grid_bytes{0};
  rhi::IGpuBuffer* froxel_counts{nullptr};
  uint64_t froxel_counts_bytes{0};
  rhi::IGpuBuffer* sdfgi_sync{nullptr};
  uint64_t sdfgi_sync_bytes{0};
  rhi::IGpuBuffer* readback_staging{nullptr};
  uint64_t readback_staging_bytes{0};
};

struct MainRenderGraphHandles {
  FrameGraphHandle viewport_color{};
  FrameGraphHandle viewport_depth{};
  FrameGraphHandle shadow_map{};
  FrameGraphHandle gbuffer_albedo_ao{};
  FrameGraphHandle gbuffer_normal_mr{};
  FrameGraphHandle gbuffer_receiver{};
  FrameGraphHandle hdr_scene{};
  FrameGraphHandle ssao_ao{};
  FrameGraphHandle overlay_aa_snapshot{};
  FrameGraphHandle fog_snapshot{};
  FrameGraphHandle ssao_snapshot{};
  FrameGraphHandle dof_snapshot{};
  FrameGraphHandle vrs_rate_prev{};
  FrameGraphHandle vrs_rate_curr{};
  FrameGraphHandle volumetric_fog_integrated{};
  FrameGraphHandle overlay_lines{};
  FrameGraphHandle gpu_driven_indirect{};
  FrameGraphHandle gpu_driven_late_indirect{};
  FrameGraphHandle froxel_grid{};
  FrameGraphHandle froxel_counts{};
  FrameGraphHandle sdfgi_sync{};
  FrameGraphHandle readback_staging{};

  FrameGraphPassHandle pass_cull{};
  FrameGraphPassHandle pass_shadow{};
  FrameGraphPassHandle pass_sdfgi_update{};
  FrameGraphPassHandle pass_gbuffer{};
  FrameGraphPassHandle pass_gbuffer_late_hiz{};
  FrameGraphPassHandle pass_gbuffer_late{};
  FrameGraphPassHandle pass_depth_post{};
  FrameGraphPassHandle pass_froxel_fill{};
  FrameGraphPassHandle pass_lighting{};
  FrameGraphPassHandle pass_vrs_sobel{};
  FrameGraphPassHandle pass_vrs_rate_mask{};
  FrameGraphPassHandle pass_hdr_ribbons{};
  FrameGraphPassHandle pass_fog_snapshot{};
  FrameGraphPassHandle pass_volumetric_fog_compute{};
  FrameGraphPassHandle pass_volumetric_fog{};
  FrameGraphPassHandle pass_post_lighting{};
  FrameGraphPassHandle pass_forward_scene{};
  FrameGraphPassHandle pass_forward_late_hiz{};
  FrameGraphPassHandle pass_forward_late{};
  FrameGraphPassHandle pass_outline{};
  FrameGraphPassHandle pass_overlay_lines{};
  FrameGraphPassHandle pass_overlay_aa_snapshot{};
  FrameGraphPassHandle pass_overlay_aa{};
  FrameGraphPassHandle pass_ssao_generate{};
  FrameGraphPassHandle pass_ssao_snapshot{};
  FrameGraphPassHandle pass_ssao_composite{};
  FrameGraphPassHandle pass_dof_snapshot{};
  FrameGraphPassHandle pass_dof{};
  FrameGraphPassHandle pass_sdfgi_slice_debug{};
  FrameGraphPassHandle pass_debug_draw{};
  FrameGraphPassHandle pass_screen{};
  FrameGraphPassHandle pass_copy{};
};

struct MainRenderGraphCallbacks {
  using PassFn =
      std::function<void(IFrameGraphRecorder&, const MainRenderGraphHandles&)>;

  PassFn on_cull;
  PassFn on_shadow;
  PassFn on_sdfgi_update;
  PassFn on_gbuffer;
  PassFn on_gbuffer_late_hiz;
  PassFn on_gbuffer_late;
  PassFn on_depth_post;
  PassFn on_froxel_fill;
  PassFn on_lighting;
  PassFn on_vrs_sobel;
  PassFn on_vrs_rate_mask;
  PassFn on_hdr_ribbons;
  PassFn on_fog_snapshot;
  PassFn on_volumetric_fog_compute;
  PassFn on_volumetric_fog;
  PassFn on_post_lighting;
  PassFn on_forward_scene;
  PassFn on_forward_late_hiz;
  PassFn on_forward_late;
  PassFn on_outline;
  PassFn on_overlay_lines;
  PassFn on_overlay_aa_snapshot;
  PassFn on_overlay_aa;
  PassFn on_ssao_generate;
  PassFn on_ssao_snapshot;
  PassFn on_ssao_composite;
  PassFn on_dof_snapshot;
  PassFn on_dof;
  PassFn on_sdfgi_slice_debug;
  PassFn on_debug_draw;
  PassFn on_screen;
  PassFn on_copy;
};

class BLUNDER_CORE_API MainRenderGraphBuilder final {
 public:
  static MainRenderGraphHandles build(
      FrameGraph& graph, const MainRenderGraphConfig& config,
      const MainRenderGraphExternalResources& externals,
      const MainRenderGraphCallbacks& callbacks);
};

}  // namespace Blunder
