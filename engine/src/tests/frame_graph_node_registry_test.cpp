#include "runtime/function/render/frame_graph/frame_graph_node_registry.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph_node_registry_test must remain device-free and must not include vulkan.h"
#endif

#include <cstdio>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void expect(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

}  // namespace

int main() {
  using namespace Blunder;

  FrameGraphNodeRegistry reg = FrameGraphNodeRegistry::createDefault();

  // All 32 built-in MainRenderGraphBuilder passes + 2 custom passes = 34.
  const char* k_expected_nodes[] = {
      "viewport.cull",
      "viewport.shadow",
      "viewport.sdfgi_update",
      "viewport.gbuffer",
      "viewport.gbuffer_late_hiz",
      "viewport.gbuffer_late",
      "viewport.depth_post",
      "viewport.froxel_fill",
      "viewport.lighting",
      "viewport.vrs_sobel",
      "viewport.vrs_rate_mask",
      "viewport.hdr_ribbons",
      "viewport.fog_snapshot",
      "viewport.volumetric_fog_compute",
      "viewport.volumetric_fog",
      "viewport.post_lighting",
      "viewport.scene",
      "viewport.scene_late_hiz",
      "viewport.scene_late",
      "viewport.outline",
      "viewport.overlay_lines",
      "viewport.overlay_aa_snapshot",
      "viewport.overlay_aa",
      "viewport.ssao_generate",
      "viewport.ssao_snapshot",
      "viewport.ssao_composite",
      "viewport.dof_snapshot",
      "viewport.dof",
      "viewport.sdfgi_slice_debug",
      "viewport.debug_draw",
      "viewport.screen",
      "viewport.copy",
      "CustomComputePass",
      "CustomFullscreenPass",
  };
  expect("default registry size == 34", reg.size() == 34u);
  for (const char* name : k_expected_nodes) {
    expect(name, reg.contains(name));
  }

  // Sorted deterministic listDescriptors().
  const auto all = reg.listDescriptors();
  expect("listDescriptors size", all.size() == 34u);
  bool sorted = true;
  for (size_t i = 1; i < all.size(); ++i) {
    if (all[i - 1]->type_id >= all[i]->type_id) {
      sorted = false;
      break;
    }
  }
  expect("listDescriptors sorted", sorted);

  // Category filter.
  const auto custom_nodes = reg.listByCategory("Custom");
  expect("custom category count == 2", custom_nodes.size() == 2u);

  // Exact queue & parallel flags.
  expect("depth_post serialized",
         !reg.find("viewport.depth_post")->default_allow_parallel_record);
  expect("lighting serialized",
         !reg.find("viewport.lighting")->default_allow_parallel_record);
  expect("froxel_fill async compute",
         reg.find("viewport.froxel_fill")->default_queue ==
             FrameGraphQueueKind::AsyncCompute);
  expect("sdfgi_update async compute",
         reg.find("viewport.sdfgi_update")->default_queue ==
             FrameGraphQueueKind::AsyncCompute);
  expect("vrs_sobel async compute",
         reg.find("viewport.vrs_sobel")->default_queue ==
             FrameGraphQueueKind::AsyncCompute);
  expect("volumetric_fog_compute async compute",
         reg.find("viewport.volumetric_fog_compute")->default_queue ==
             FrameGraphQueueKind::AsyncCompute);
  expect("CustomComputePass allows async compute & custom ports",
         reg.find("CustomComputePass")->allow_async_compute &&
             reg.find("CustomComputePass")->allows_custom_ports &&
             !reg.find("CustomComputePass")->default_allow_parallel_record);
  expect("CustomFullscreenPass graphics only & custom ports",
         !reg.find("CustomFullscreenPass")->allow_async_compute &&
             reg.find("CustomFullscreenPass")->allows_custom_ports &&
             !reg.find("CustomFullscreenPass")->default_allow_parallel_record);

  // Custom register / duplicate reject / unregister.
  FrameGraphNodeDescriptor custom_desc{};
  custom_desc.type_id = "test.custom_node";
  custom_desc.category = "Test";
  expect("register custom node", reg.registerNode(custom_desc));
  expect("duplicate register rejected", !reg.registerNode(custom_desc));
  expect("find custom node", reg.find("test.custom_node") != nullptr);
  expect("unregister custom node", reg.unregisterNode("test.custom_node"));
  expect("unregister missing fails", !reg.unregisterNode("test.custom_node"));

  // Default MainRenderGraphAsset validation across 3 configs.
  auto check_cfg = [&](const char* label, const MainRenderGraphConfig& cfg) {
    const RenderGraphAsset asset = buildDefaultMainRenderGraphAsset(cfg);
    std::vector<RenderGraphDiagnostic> diags;
    const bool ok = validateRenderGraphAsset(asset, reg, diags);
    if (!ok) {
      for (const auto& d : diags) {
        std::fprintf(stderr, "  [%s] %s: %s (node=%s port=%s res=%s)\n", label,
                     renderGraphDiagCodeName(d.code), d.message.c_str(),
                     d.node_id.c_str(), d.port_name.c_str(),
                     d.resource_id.c_str());
      }
    }
    expect(label, ok);
    const std::string yaml = serializeRenderGraphYaml(asset);
    RenderGraphAsset rt;
    diags.clear();
    expect("roundtrip default asset",
           parseRenderGraphAsset(yaml, rt, diags) &&
               validateRenderGraphAsset(rt, reg, diags));
  };

  {
    MainRenderGraphConfig cfg{};
    cfg.width = 640;
    cfg.height = 360;
    cfg.use_deferred = true;
    cfg.enable_shadows = true;
    cfg.enable_gpu_driven = true;
    cfg.enable_late_occlusion = true;
    cfg.enable_vsm_page_mark = true;
    cfg.enable_vrs = true;
    cfg.enable_vrs_rate_mask = true;
    cfg.enable_post_lighting = true;
    cfg.enable_outline = true;
    cfg.enable_overlay_lines = true;
    cfg.enable_overlay_aa = true;
    cfg.enable_volumetric_fog = true;
    cfg.enable_ssao = true;
    cfg.enable_dof = true;
    cfg.enable_sdfgi_update = true;
    cfg.enable_sdfgi_slice_debug = true;
    cfg.enable_debug_draw = true;
    cfg.enable_screen_overlays = true;
    check_cfg("deferred full", cfg);
  }
  {
    MainRenderGraphConfig cfg{};
    cfg.width = 640;
    cfg.height = 360;
    cfg.use_deferred = true;
    cfg.use_hdr_for_fog = true;
    cfg.enable_hdr_ribbons = true;
    cfg.enable_volumetric_fog = true;
    cfg.enable_post_lighting = true;
    cfg.surface_output = MainRenderSurfaceOutput::CpuReadbackTransferSrc;
    check_cfg("deferred hdr fog readback", cfg);
  }
  {
    MainRenderGraphConfig cfg{};
    cfg.width = 640;
    cfg.height = 360;
    cfg.use_deferred = false;
    cfg.enable_shadows = true;
    cfg.enable_gpu_driven = true;
    cfg.enable_late_occlusion = true;
    cfg.enable_outline = true;
    cfg.enable_ssao = true;
    cfg.enable_debug_draw = true;
    cfg.enable_screen_overlays = true;
    check_cfg("forward full", cfg);
  }

  if (g_failures > 0) {
    std::fprintf(stderr, "frame_graph_node_registry_test: %d failure(s)\n",
                 g_failures);
    return 1;
  }
  std::printf("frame_graph_node_registry_test PASSED\n");
  return 0;
}
