#include "runtime/function/render/frame_graph/frame_graph_node_registry.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph core must remain device-free and must not include vulkan.h"
#endif

#include <algorithm>
#include <utility>

namespace Blunder {
namespace {

FrameGraphPortDescriptor makePort(const char* name,
                                  RenderGraphPortDirection dir,
                                  FrameGraphResourceShape shape,
                                  FrameGraphUsage usage, bool required = true,
                                  const char* in_place_src = "") {
  FrameGraphPortDescriptor p{};
  p.name = name;
  p.direction = dir;
  p.shape = shape;
  p.usage = usage;
  p.required = required;
  p.in_place_source_port = in_place_src;
  return p;
}

FrameGraphNodeDescriptor makeBuiltin(const char* type_id,
                                     const char* display_name,
                                     const char* category,
                                     const char* description,
                                     FrameGraphQueueKind default_queue,
                                     bool allow_async_compute,
                                     bool allow_parallel, bool default_sink,
                                     std::vector<FrameGraphPortDescriptor> ports,
                                     std::vector<FrameGraphParamSchema> params = {}) {
  FrameGraphNodeDescriptor d{};
  d.type_id = type_id;
  d.display_name = display_name;
  d.category = category;
  d.description = description;
  d.default_queue = default_queue;
  d.allow_async_compute = allow_async_compute;
  d.default_allow_parallel_record = allow_parallel;
  d.default_sink = default_sink;
  d.allows_custom_ports = false;
  d.ports = std::move(ports);
  d.parameters = std::move(params);
  return d;
}

RenderGraphResourceEntry makeExternalRes(const char* id, const char* key,
                                         FrameGraphResourceShape shape,
                                         FrameGraphFormat format,
                                         RenderGraphSizeMode size_mode,
                                         bool concurrent_queues = false,
                                         uint64_t byte_size = 0) {
  RenderGraphResourceEntry r{};
  r.id = id;
  r.name = key;
  r.external_key = key;
  r.kind = FrameGraphResourceKind::External;
  r.shape = shape;
  r.format = format;
  r.size_mode = size_mode;
  r.concurrent_queues = concurrent_queues;
  r.byte_size = byte_size;
  return r;
}

RenderGraphResourceEntry makeTransientRes(const char* id, const char* name,
                                          FrameGraphFormat format) {
  RenderGraphResourceEntry r{};
  r.id = id;
  r.name = name;
  r.kind = FrameGraphResourceKind::Transient;
  r.shape = FrameGraphResourceShape::Texture;
  r.format = format;
  r.size_mode = RenderGraphSizeMode::Viewport;
  return r;
}

RenderGraphNodeEntry makeNode(const char* id, const char* type,
                              const char* label, float x, float y,
                              bool explicit_queue = false,
                              FrameGraphQueueKind queue =
                                  FrameGraphQueueKind::Graphics,
                              bool explicit_sink = false, bool sink = false) {
  RenderGraphNodeEntry n{};
  n.id = id;
  n.type = type;
  n.label = label;
  n.enabled = true;
  n.editor_pos[0] = x;
  n.editor_pos[1] = y;
  n.has_explicit_queue = explicit_queue;
  n.queue = queue;
  n.has_explicit_sink = explicit_sink;
  n.sink = sink;
  return n;
}

void addResToNode(RenderGraphAsset& asset, const char* res_id,
                  const char* to_node, const char* to_port) {
  RenderGraphEdgeEntry e{};
  e.from_resource = res_id;
  e.to_node = to_node;
  e.to_port = to_port;
  asset.edges.push_back(std::move(e));
}

void addNodeToRes(RenderGraphAsset& asset, const char* from_node,
                  const char* from_port, const char* to_res) {
  RenderGraphEdgeEntry e{};
  e.from_node = from_node;
  e.from_port = from_port;
  e.to_resource = to_res;
  asset.edges.push_back(std::move(e));
}

void addNodeToNode(RenderGraphAsset& asset, const char* from_node,
                   const char* from_port, const char* to_node,
                   const char* to_port, const char* resource = "") {
  RenderGraphEdgeEntry e{};
  e.from_node = from_node;
  e.from_port = from_port;
  e.to_node = to_node;
  e.to_port = to_port;
  e.resource = resource;
  asset.edges.push_back(std::move(e));
}

constexpr auto k_in = RenderGraphPortDirection::Input;
constexpr auto k_out = RenderGraphPortDirection::Output;
constexpr auto k_tex = FrameGraphResourceShape::Texture;
constexpr auto k_buf = FrameGraphResourceShape::Buffer;
constexpr auto k_gfx = FrameGraphQueueKind::Graphics;
constexpr auto k_ac = FrameGraphQueueKind::AsyncCompute;

}  // namespace

FrameGraphNodeRegistry FrameGraphNodeRegistry::createDefault() {
  FrameGraphNodeRegistry reg;

  // 1. viewport.cull
  reg.registerNode(makeBuiltin(
      "viewport.cull", "GPU-Driven Cull", "Geometry",
      "GPU-driven frustum/occlusion culling writing indirect draw buffers.",
      k_gfx, false, true, false,
      {makePort("indirect", k_out, k_buf, FrameGraphUsage::Storage, false)}));

  // 2. viewport.shadow
  reg.registerNode(makeBuiltin(
      "viewport.shadow", "Shadow Map", "Shadow",
      "Renders shadow depth map.", k_gfx, false, true, false,
      {makePort("indirect", k_in, k_buf, FrameGraphUsage::IndirectArgs, false),
       makePort("shadow_map", k_out, k_tex, FrameGraphUsage::DepthAttachment)}));

  // 3. viewport.sdfgi_update
  reg.registerNode(makeBuiltin(
      "viewport.sdfgi_update", "SDFGI Update", "GI",
      "Updates SDFGI cascades asynchronously.", k_ac, true, true, false,
      {makePort("sdfgi_sync", k_out, k_buf, FrameGraphUsage::TransferDst,
                false)}));

  // 4. viewport.gbuffer
  reg.registerNode(makeBuiltin(
      "viewport.gbuffer", "G-Buffer", "Geometry",
      "Deferred G-buffer geometry pass.", k_gfx, false, true, false,
      {makePort("indirect", k_in, k_buf, FrameGraphUsage::IndirectArgs, false),
       makePort("albedo_ao", k_out, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("normal_mr", k_out, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("receiver", k_out, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("depth", k_out, k_tex, FrameGraphUsage::DepthAttachment)}));

  // 5. viewport.gbuffer_late_hiz
  reg.registerNode(makeBuiltin(
      "viewport.gbuffer_late_hiz", "G-Buffer Late Hi-Z", "Geometry",
      "Builds Hi-Z pyramid and retests occluded draws for deferred path.",
      k_gfx, false, true, false,
      {makePort("depth", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("late_indirect", k_out, k_buf, FrameGraphUsage::Storage)}));

  // 6. viewport.gbuffer_late
  reg.registerNode(makeBuiltin(
      "viewport.gbuffer_late", "G-Buffer Late", "Geometry",
      "Late occlusion G-buffer geometry pass.", k_gfx, false, true, false,
      {makePort("late_indirect", k_in, k_buf, FrameGraphUsage::IndirectArgs),
       makePort("albedo_ao_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("normal_mr_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("receiver_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("depth_in", k_in, k_tex, FrameGraphUsage::DepthAttachment),
       makePort("albedo_ao", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "albedo_ao_in"),
       makePort("normal_mr", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "normal_mr_in"),
       makePort("receiver", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "receiver_in"),
       makePort("depth", k_out, k_tex, FrameGraphUsage::DepthAttachment, true,
                "depth_in")}));

  // 7. viewport.depth_post
  reg.registerNode(makeBuiltin(
      "viewport.depth_post", "Depth Post", "Geometry",
      "Post-depth Hi-Z / VSM page mark pass.", k_gfx, false, false, true,
      {makePort("depth", k_in, k_tex, FrameGraphUsage::Sampled)}));

  // 8. viewport.froxel_fill
  reg.registerNode(makeBuiltin(
      "viewport.froxel_fill", "Froxel Fill", "Lighting",
      "Populates clustered light froxel grid on async compute.", k_ac, true,
      true, false,
      {makePort("froxel_grid", k_out, k_buf, FrameGraphUsage::Storage, false),
       makePort("froxel_counts", k_out, k_buf, FrameGraphUsage::Storage,
                false)}));

  // 9. viewport.lighting
  reg.registerNode(makeBuiltin(
      "viewport.lighting", "Deferred Lighting", "Lighting",
      "Deferred PBR lighting pass.", k_gfx, false, false, false,
      {makePort("albedo_ao", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("normal_mr", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("receiver", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("depth", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("shadow_map", k_in, k_tex, FrameGraphUsage::Sampled, false),
       makePort("froxel_grid", k_in, k_buf, FrameGraphUsage::Storage, false),
       makePort("froxel_counts", k_in, k_buf, FrameGraphUsage::Storage, false),
       makePort("sdfgi_sync", k_in, k_buf, FrameGraphUsage::Storage, false),
       makePort("vrs_rate_prev", k_in, k_tex, FrameGraphUsage::ShadingRate,
                false),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment)}));

  // 10. viewport.vrs_sobel
  reg.registerNode(makeBuiltin(
      "viewport.vrs_sobel", "VRS Sobel", "Lighting",
      "Generates image-based VRS shading rate map on async compute.", k_ac,
      true, true, false,
      {makePort("color_in", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("vrs_rate_curr", k_out, k_tex, FrameGraphUsage::Storage,
                false)}));

  // 11. viewport.vrs_rate_mask
  reg.registerNode(makeBuiltin(
      "viewport.vrs_rate_mask", "VRS Rate Mask Debug", "Debug",
      "Visualizes VRS shading rate image over viewport color.", k_gfx, false,
      true, false,
      {makePort("vrs_rate_curr", k_in, k_tex, FrameGraphUsage::Sampled, false),
       makePort("color_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "color_in")}));

  // 12. viewport.hdr_ribbons
  reg.registerNode(makeBuiltin(
      "viewport.hdr_ribbons", "HDR Ribbons", "Overlay",
      "Draws HDR ribbons into scene HDR buffer before fog.", k_gfx, false, true,
      false,
      {makePort("depth", k_in, k_tex, FrameGraphUsage::DepthAttachment),
       makePort("hdr_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("hdr_out", k_out, k_tex, FrameGraphUsage::ColorAttachment, true,
                "hdr_in")}));

  // 13. viewport.fog_snapshot
  reg.registerNode(makeBuiltin(
      "viewport.fog_snapshot", "Fog Color Snapshot", "Atmosphere",
      "Copies viewport color for non-HDR volumetric fog composite.", k_gfx,
      false, true, false,
      {makePort("color_in", k_in, k_tex, FrameGraphUsage::TransferSrc),
       makePort("snapshot_out", k_out, k_tex, FrameGraphUsage::TransferDst)}));

  // 14. viewport.volumetric_fog_compute
  reg.registerNode(makeBuiltin(
      "viewport.volumetric_fog_compute", "Volumetric Fog Compute", "Atmosphere",
      "Integrates 3D volumetric fog froxels on async compute.", k_ac, true,
      true, false,
      {makePort("fog_integrated", k_out, k_tex, FrameGraphUsage::Storage,
                false)}));

  // 15. viewport.volumetric_fog
  reg.registerNode(makeBuiltin(
      "viewport.volumetric_fog", "Volumetric Fog Composite", "Atmosphere",
      "Composites volumetric fog onto viewport color.", k_gfx, false, true,
      false,
      {makePort("fog_integrated", k_in, k_tex, FrameGraphUsage::Sampled, false),
       makePort("depth", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("scene_in", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment)}));

  // 16. viewport.post_lighting
  reg.registerNode(makeBuiltin(
      "viewport.post_lighting", "Post-Lighting", "Lighting",
      "Forward transparent / post-lighting draws over deferred color.", k_gfx,
      false, true, false,
      {makePort("depth", k_in, k_tex, FrameGraphUsage::DepthAttachment),
       makePort("color_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "color_in")}));

  // 17. viewport.scene
  reg.registerNode(makeBuiltin(
      "viewport.scene", "Forward Scene", "Geometry",
      "Forward rendering main scene pass.", k_gfx, false, true, false,
      {makePort("shadow_map", k_in, k_tex, FrameGraphUsage::Sampled, false),
       makePort("indirect", k_in, k_buf, FrameGraphUsage::IndirectArgs, false),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("depth_out", k_out, k_tex, FrameGraphUsage::DepthAttachment)}));

  // 18. viewport.scene_late_hiz
  reg.registerNode(makeBuiltin(
      "viewport.scene_late_hiz", "Forward Late Hi-Z", "Geometry",
      "Builds Hi-Z pyramid and retests occluded draws for forward path.", k_gfx,
      false, true, false,
      {makePort("depth", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("late_indirect", k_out, k_buf, FrameGraphUsage::Storage)}));

  // 19. viewport.scene_late
  reg.registerNode(makeBuiltin(
      "viewport.scene_late", "Forward Late Scene", "Geometry",
      "Late occlusion forward scene pass.", k_gfx, false, true, false,
      {makePort("shadow_map", k_in, k_tex, FrameGraphUsage::Sampled, false),
       makePort("late_indirect", k_in, k_buf, FrameGraphUsage::IndirectArgs),
       makePort("color_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("depth_in", k_in, k_tex, FrameGraphUsage::DepthAttachment),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "color_in"),
       makePort("depth_out", k_out, k_tex, FrameGraphUsage::DepthAttachment,
                true, "depth_in")}));

  // 20. viewport.outline
  reg.registerNode(makeBuiltin(
      "viewport.outline", "Selection Outline", "Overlay",
      "Draws selection outlines over viewport color.", k_gfx, false, true,
      false,
      {makePort("depth", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("color_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "color_in")}));

  // 21. viewport.overlay_lines
  reg.registerNode(makeBuiltin(
      "viewport.overlay_lines", "Overlay Lines", "Overlay",
      "Renders editor overlay lines into a separate color buffer.", k_gfx,
      false, true, false,
      {makePort("depth", k_in, k_tex, FrameGraphUsage::DepthAttachment),
       makePort("overlay_lines", k_out, k_tex,
                FrameGraphUsage::ColorAttachment)}));

  // 22. viewport.overlay_aa_snapshot
  reg.registerNode(makeBuiltin(
      "viewport.overlay_aa_snapshot", "Overlay AA Snapshot", "Overlay",
      "Copies viewport color before overlay anti-aliasing composite.", k_gfx,
      false, true, false,
      {makePort("color_in", k_in, k_tex, FrameGraphUsage::TransferSrc),
       makePort("snapshot_out", k_out, k_tex, FrameGraphUsage::TransferDst)}));

  // 23. viewport.overlay_aa
  reg.registerNode(makeBuiltin(
      "viewport.overlay_aa", "Overlay AA", "Overlay",
      "Anti-aliases and composites overlay lines onto viewport color.", k_gfx,
      false, true, false,
      {makePort("overlay_lines", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("snapshot_in", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("depth", k_in, k_tex, FrameGraphUsage::DepthAttachment),
       makePort("color_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "color_in")}));

  // 24. viewport.ssao_generate
  reg.registerNode(makeBuiltin(
      "viewport.ssao_generate", "SSAO Generate", "PostProcess",
      "Generates screen-space ambient occlusion buffer.", k_gfx, false, true,
      false,
      {makePort("depth", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("ssao_ao", k_out, k_tex, FrameGraphUsage::ColorAttachment)}));

  // 25. viewport.ssao_snapshot
  reg.registerNode(makeBuiltin(
      "viewport.ssao_snapshot", "SSAO Snapshot", "PostProcess",
      "Copies viewport color before SSAO composite.", k_gfx, false, true, false,
      {makePort("color_in", k_in, k_tex, FrameGraphUsage::TransferSrc),
       makePort("snapshot_out", k_out, k_tex, FrameGraphUsage::TransferDst)}));

  // 26. viewport.ssao_composite
  reg.registerNode(makeBuiltin(
      "viewport.ssao_composite", "SSAO Composite", "PostProcess",
      "Applies SSAO onto viewport color.", k_gfx, false, true, false,
      {makePort("snapshot_in", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("ssao_ao", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("color_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "color_in")}));

  // 27. viewport.dof_snapshot
  reg.registerNode(makeBuiltin(
      "viewport.dof_snapshot", "DoF Snapshot", "PostProcess",
      "Copies viewport color before depth-of-field pass.", k_gfx, false, true,
      false,
      {makePort("color_in", k_in, k_tex, FrameGraphUsage::TransferSrc),
       makePort("snapshot_out", k_out, k_tex, FrameGraphUsage::TransferDst)}));

  // 28. viewport.dof
  reg.registerNode(makeBuiltin(
      "viewport.dof", "Depth of Field", "PostProcess",
      "Applies depth-of-field filter onto viewport color.", k_gfx, false, true,
      false,
      {makePort("snapshot_in", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("depth", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("color_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "color_in")}));

  // 29. viewport.sdfgi_slice_debug
  reg.registerNode(makeBuiltin(
      "viewport.sdfgi_slice_debug", "SDFGI Slice Debug", "Debug",
      "Overlays SDFGI cascade slice debug visualization.", k_gfx, false, true,
      false,
      {makePort("sdfgi_sync", k_in, k_buf, FrameGraphUsage::Storage, false),
       makePort("color_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "color_in")}));

  // 30. viewport.debug_draw
  reg.registerNode(makeBuiltin(
      "viewport.debug_draw", "Debug Draw", "Overlay",
      "Renders world-space debug draw primitives.", k_gfx, false, true, false,
      {makePort("depth", k_in, k_tex, FrameGraphUsage::DepthAttachment),
       makePort("color_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "color_in")}));

  // 31. viewport.screen
  reg.registerNode(makeBuiltin(
      "viewport.screen", "Screen Overlays", "Overlay",
      "Renders screen-space gizmo/UI overlays.", k_gfx, false, true, false,
      {makePort("depth", k_in, k_tex, FrameGraphUsage::DepthAttachment),
       makePort("color_in", k_in, k_tex, FrameGraphUsage::ColorAttachment),
       makePort("color_out", k_out, k_tex, FrameGraphUsage::ColorAttachment,
                true, "color_in")}));

  // 32. viewport.copy
  FrameGraphParamSchema surface_output_param{};
  surface_output_param.name = "surface_output";
  surface_output_param.type = RenderGraphParamType::String;
  surface_output_param.default_value =
      RenderGraphParamValue::makeString("ZeroCopyShaderRead");
  surface_output_param.enum_values = {"ZeroCopyShaderRead",
                                      "CpuReadbackTransferSrc"};
  surface_output_param.description = "Output sink surface consumption mode.";

  reg.registerNode(makeBuiltin(
      "viewport.copy", "Viewport Copy Sink", "Output",
      "Final sink preparing viewport color for presentation or readback.",
      k_gfx, false, true, true,
      {makePort("color_in", k_in, k_tex, FrameGraphUsage::Sampled),
       makePort("vrs_rate_curr", k_in, k_tex, FrameGraphUsage::ShadingRate,
                false),
       makePort("readback_staging", k_out, k_buf, FrameGraphUsage::TransferDst,
                false)},
      {surface_output_param}));

  // 33. CustomComputePass
  {
    FrameGraphNodeDescriptor cc{};
    cc.type_id = "CustomComputePass";
    cc.display_name = "Custom Compute Pass";
    cc.category = "Custom";
    cc.description =
        "Generic Slang compute pass with user-declared descriptor ports and "
        "push constants.";
    cc.default_queue = k_gfx;
    cc.allow_async_compute = true;
    cc.default_allow_parallel_record = false;
    cc.default_sink = false;
    cc.allows_custom_ports = true;

    auto add_param = [&](const char* name, RenderGraphParamType type,
                         RenderGraphParamValue def, bool required = false,
                         bool has_min = false, double min_v = 0.0,
                         bool has_max = false, double max_v = 0.0,
                         std::vector<std::string> enums = {}) {
      FrameGraphParamSchema s{};
      s.name = name;
      s.type = type;
      s.default_value = std::move(def);
      s.required = required;
      s.has_min = has_min;
      s.min_value = min_v;
      s.has_max = has_max;
      s.max_value = max_v;
      s.enum_values = std::move(enums);
      cc.parameters.push_back(std::move(s));
    };

    add_param("shader_path", RenderGraphParamType::String,
              RenderGraphParamValue::makeString(""), true);
    add_param("entry_point", RenderGraphParamType::String,
              RenderGraphParamValue::makeString("main"));
    add_param("dispatch_mode", RenderGraphParamType::String,
              RenderGraphParamValue::makeString("Explicit"), false, false, 0.0,
              false, 0.0, {"Explicit", "ViewportScaled", "OutputScaled"});
    add_param("dispatch_x", RenderGraphParamType::UInt,
              RenderGraphParamValue::makeUInt(1), false, true, 1.0);
    add_param("dispatch_y", RenderGraphParamType::UInt,
              RenderGraphParamValue::makeUInt(1), false, true, 1.0);
    add_param("dispatch_z", RenderGraphParamType::UInt,
              RenderGraphParamValue::makeUInt(1), false, true, 1.0);
    add_param("group_size_x", RenderGraphParamType::UInt,
              RenderGraphParamValue::makeUInt(8), false, true, 1.0);
    add_param("group_size_y", RenderGraphParamType::UInt,
              RenderGraphParamValue::makeUInt(8), false, true, 1.0);
    add_param("group_size_z", RenderGraphParamType::UInt,
              RenderGraphParamValue::makeUInt(1), false, true, 1.0);

    reg.registerNode(std::move(cc));
  }

  // 34. CustomFullscreenPass
  {
    FrameGraphNodeDescriptor cf{};
    cf.type_id = "CustomFullscreenPass";
    cf.display_name = "Custom Fullscreen Pass";
    cf.category = "Custom";
    cf.description =
        "Generic covering-triangle Slang fullscreen pass with user-declared "
        "ports and push constants.";
    cf.default_queue = k_gfx;
    cf.allow_async_compute = false;
    cf.default_allow_parallel_record = false;
    cf.default_sink = false;
    cf.allows_custom_ports = true;

    auto add_param = [&](const char* name, RenderGraphParamType type,
                         RenderGraphParamValue def, bool required = false,
                         std::vector<std::string> enums = {}) {
      FrameGraphParamSchema s{};
      s.name = name;
      s.type = type;
      s.default_value = std::move(def);
      s.required = required;
      s.enum_values = std::move(enums);
      cf.parameters.push_back(std::move(s));
    };

    add_param("shader_path", RenderGraphParamType::String,
              RenderGraphParamValue::makeString(""), true);
    add_param("vertex_entry", RenderGraphParamType::String,
              RenderGraphParamValue::makeString("vertexMain"));
    add_param("fragment_entry", RenderGraphParamType::String,
              RenderGraphParamValue::makeString("fragmentMain"));
    add_param("load_op", RenderGraphParamType::String,
              RenderGraphParamValue::makeString("Clear"), false,
              {"Clear", "Load"});
    add_param("clear_color", RenderGraphParamType::Vec4,
              RenderGraphParamValue::makeVec4(0.0f, 0.0f, 0.0f, 1.0f));
    add_param("blend_enable", RenderGraphParamType::Bool,
              RenderGraphParamValue::makeBool(false));
    add_param("sampler_filter", RenderGraphParamType::String,
              RenderGraphParamValue::makeString("Linear"), false,
              {"Linear", "Nearest"});

    reg.registerNode(std::move(cf));
  }

  return reg;
}

bool FrameGraphNodeRegistry::registerNode(FrameGraphNodeDescriptor descriptor) {
  if (descriptor.type_id.empty()) {
    return false;
  }
  auto it = std::lower_bound(
      m_descriptors.begin(), m_descriptors.end(), descriptor.type_id,
      [](const FrameGraphNodeDescriptor& a, std::string_view key) {
        return a.type_id < key;
      });
  if (it != m_descriptors.end() && it->type_id == descriptor.type_id) {
    return false;
  }
  m_descriptors.insert(it, std::move(descriptor));
  return true;
}

bool FrameGraphNodeRegistry::unregisterNode(std::string_view type_id) {
  auto it = std::lower_bound(
      m_descriptors.begin(), m_descriptors.end(), type_id,
      [](const FrameGraphNodeDescriptor& a, std::string_view key) {
        return a.type_id < key;
      });
  if (it == m_descriptors.end() || it->type_id != type_id) {
    return false;
  }
  m_descriptors.erase(it);
  return true;
}

const FrameGraphNodeDescriptor* FrameGraphNodeRegistry::find(
    std::string_view type_id) const {
  auto it = std::lower_bound(
      m_descriptors.begin(), m_descriptors.end(), type_id,
      [](const FrameGraphNodeDescriptor& a, std::string_view key) {
        return a.type_id < key;
      });
  if (it == m_descriptors.end() || it->type_id != type_id) {
    return nullptr;
  }
  return &(*it);
}

bool FrameGraphNodeRegistry::contains(std::string_view type_id) const {
  return find(type_id) != nullptr;
}

std::vector<const FrameGraphNodeDescriptor*>
FrameGraphNodeRegistry::listDescriptors() const {
  std::vector<const FrameGraphNodeDescriptor*> out;
  out.reserve(m_descriptors.size());
  for (const auto& d : m_descriptors) {
    out.push_back(&d);
  }
  return out;
}

std::vector<const FrameGraphNodeDescriptor*>
FrameGraphNodeRegistry::listByCategory(std::string_view category) const {
  std::vector<const FrameGraphNodeDescriptor*> out;
  for (const auto& d : m_descriptors) {
    if (d.category == category) {
      out.push_back(&d);
    }
  }
  return out;
}

RenderGraphAsset buildDefaultMainRenderGraphAsset(
    const MainRenderGraphConfig& config) {
  RenderGraphAsset asset{};
  asset.schema_version = k_render_graph_schema_version;
  asset.name =
      config.use_deferred ? "default_deferred_viewport"
                          : "default_forward_viewport";
  asset.metadata.emplace_back("generator", "buildDefaultMainRenderGraphAsset");

  const bool use_deferred = config.use_deferred;
  const bool use_hdr_for_fog =
      use_deferred && config.use_hdr_for_fog && config.enable_volumetric_fog;
  const bool use_vrs = use_deferred && !use_hdr_for_fog && config.enable_vrs &&
                       !config.enable_froxel_heatmap;
  const bool use_late_occlusion =
      config.enable_gpu_driven && config.enable_late_occlusion;

  // Externals.
  asset.externals.push_back(makeExternalRes(
      "ext.viewport_color", "viewport.color", k_tex, config.color_format,
      RenderGraphSizeMode::Viewport));
  asset.externals.push_back(makeExternalRes(
      "ext.viewport_depth", "viewport.depth", k_tex, config.depth_format,
      RenderGraphSizeMode::Viewport));

  if (config.enable_shadows) {
    asset.externals.push_back(makeExternalRes(
        "ext.shadow_map", "shadow.map", k_tex, FrameGraphFormat::D32_SFLOAT,
        RenderGraphSizeMode::Shadow));
  }
  if (config.enable_gpu_driven) {
    asset.externals.push_back(makeExternalRes(
        "ext.gpu_driven_indirect", "gpu_driven.indirect", k_buf,
        FrameGraphFormat::Undefined, RenderGraphSizeMode::Viewport));
  }
  if (use_late_occlusion) {
    asset.externals.push_back(makeExternalRes(
        "ext.gpu_driven_late_indirect", "gpu_driven.late_indirect", k_buf,
        FrameGraphFormat::Undefined, RenderGraphSizeMode::Viewport));
  }
  if (use_deferred) {
    asset.externals.push_back(makeExternalRes(
        "ext.froxel_grid", "froxel.grid", k_buf, FrameGraphFormat::Undefined,
        RenderGraphSizeMode::Viewport, true));
    asset.externals.push_back(makeExternalRes(
        "ext.froxel_counts", "froxel.counts", k_buf,
        FrameGraphFormat::Undefined, RenderGraphSizeMode::Viewport, true));
  }
  if (config.enable_sdfgi_update || config.enable_sdfgi_slice_debug) {
    asset.externals.push_back(makeExternalRes(
        "ext.sdfgi_sync", "sdfgi.sync", k_buf, FrameGraphFormat::Undefined,
        RenderGraphSizeMode::Viewport, true));
  }
  if (use_vrs) {
    asset.externals.push_back(makeExternalRes(
        "ext.vrs_rate_prev", "vrs.rate_prev", k_tex, FrameGraphFormat::R8_UINT,
        RenderGraphSizeMode::VrsRate, true));
    asset.externals.push_back(makeExternalRes(
        "ext.vrs_rate_curr", "vrs.rate_curr", k_tex, FrameGraphFormat::R8_UINT,
        RenderGraphSizeMode::VrsRate, true));
  }
  if (config.enable_volumetric_fog) {
    auto fog_res = makeExternalRes(
        "ext.volumetric_fog_integrated", "volumetric_fog.integrated", k_tex,
        FrameGraphFormat::R16G16B16A16_SFLOAT, RenderGraphSizeMode::FogGrid,
        true);
    fog_res.depth = config.fog_grid_z > 0u ? config.fog_grid_z : 1u;
    asset.externals.push_back(std::move(fog_res));
  }
  if (config.enable_overlay_lines) {
    asset.externals.push_back(makeExternalRes(
        "ext.overlay_lines", "overlay.lines", k_tex, config.color_format,
        RenderGraphSizeMode::Viewport));
  }
  if (config.surface_output ==
      MainRenderSurfaceOutput::CpuReadbackTransferSrc) {
    asset.externals.push_back(makeExternalRes(
        "ext.readback_staging", "viewport.readback_staging", k_buf,
        FrameGraphFormat::Undefined, RenderGraphSizeMode::Viewport));
  }

  // Transients.
  if (use_deferred) {
    asset.transients.push_back(makeTransientRes(
        "res.gbuffer_albedo_ao", "gbuffer.albedo_ao",
        FrameGraphFormat::R8G8B8A8_UNORM));
    asset.transients.push_back(makeTransientRes(
        "res.gbuffer_normal_mr", "gbuffer.normal_mr",
        FrameGraphFormat::R8G8B8A8_UNORM));
    asset.transients.push_back(makeTransientRes(
        "res.gbuffer_receiver", "gbuffer.receiver",
        config.gbuffer_receiver_format));
    if (use_hdr_for_fog) {
      asset.transients.push_back(makeTransientRes(
          "res.hdr_scene", "hdr.scene", FrameGraphFormat::R16G16B16A16_SFLOAT));
    }
  }
  if (config.enable_ssao) {
    asset.transients.push_back(
        makeTransientRes("res.ssao_ao", "ssao.ao", FrameGraphFormat::R8_UNORM));
    asset.transients.push_back(
        makeTransientRes("res.ssao_snapshot", "ssao.snapshot",
                         config.color_format));
  }
  if (config.enable_dof) {
    asset.transients.push_back(
        makeTransientRes("res.dof_snapshot", "dof.snapshot",
                         config.color_format));
  }
  if (config.enable_volumetric_fog && !use_hdr_for_fog) {
    asset.transients.push_back(
        makeTransientRes("res.fog_snapshot", "fog.snapshot",
                         config.color_format));
  }
  const bool run_overlay_aa =
      config.enable_overlay_lines && config.enable_overlay_aa;
  if (run_overlay_aa) {
    asset.transients.push_back(
        makeTransientRes("res.overlay_aa_snapshot", "overlay_aa.snapshot",
                         config.color_format));
  }

  // Track current producer (node, port) for color / depth / gbuffer / hdr chains.
  struct PortRef {
    std::string node;
    std::string port;
    std::string resource;
  };
  PortRef cur_color{};
  PortRef cur_depth{};
  PortRef cur_albedo{};
  PortRef cur_normal{};
  PortRef cur_receiver{};
  PortRef cur_hdr{};

  auto connect_in = [&](const PortRef& src, const char* dst_node,
                        const char* dst_port) {
    addNodeToNode(asset, src.node.c_str(), src.port.c_str(), dst_node, dst_port,
                  src.resource.c_str());
  };

  float x = 0.0f;
  const float step_x = 240.0f;

  if (config.enable_gpu_driven) {
    asset.nodes.push_back(makeNode("cull", "viewport.cull", "Cull", x, 0.0f));
    addNodeToRes(asset, "cull", "indirect", "ext.gpu_driven_indirect");
    x += step_x;
  }

  if (config.enable_shadows) {
    asset.nodes.push_back(
        makeNode("shadow", "viewport.shadow", "Shadow", x, 160.0f));
    if (config.enable_gpu_driven) {
      addResToNode(asset, "ext.gpu_driven_indirect", "shadow", "indirect");
    }
    addNodeToRes(asset, "shadow", "shadow_map", "ext.shadow_map");
  }

  if (config.enable_sdfgi_update) {
    const bool sink = !use_deferred && !config.enable_sdfgi_slice_debug;
    asset.nodes.push_back(makeNode("sdfgi_update", "viewport.sdfgi_update",
                                   "SDFGI Update", x, -160.0f, true, k_ac,
                                   sink, sink));
    addNodeToRes(asset, "sdfgi_update", "sdfgi_sync", "ext.sdfgi_sync");
  }

  if (use_deferred) {
    asset.nodes.push_back(
        makeNode("gbuffer", "viewport.gbuffer", "G-Buffer", x, 0.0f));
    if (config.enable_gpu_driven) {
      addResToNode(asset, "ext.gpu_driven_indirect", "gbuffer", "indirect");
    }
    addNodeToRes(asset, "gbuffer", "albedo_ao", "res.gbuffer_albedo_ao");
    addNodeToRes(asset, "gbuffer", "normal_mr", "res.gbuffer_normal_mr");
    addNodeToRes(asset, "gbuffer", "receiver", "res.gbuffer_receiver");
    addNodeToRes(asset, "gbuffer", "depth", "ext.viewport_depth");
    cur_albedo = {"gbuffer", "albedo_ao", "res.gbuffer_albedo_ao"};
    cur_normal = {"gbuffer", "normal_mr", "res.gbuffer_normal_mr"};
    cur_receiver = {"gbuffer", "receiver", "res.gbuffer_receiver"};
    cur_depth = {"gbuffer", "depth", "ext.viewport_depth"};
    x += step_x;

    if (use_late_occlusion) {
      asset.nodes.push_back(makeNode("gbuffer_late_hiz",
                                     "viewport.gbuffer_late_hiz",
                                     "G-Buffer Late Hi-Z", x, 0.0f));
      connect_in(cur_depth, "gbuffer_late_hiz", "depth");
      addNodeToRes(asset, "gbuffer_late_hiz", "late_indirect",
                   "ext.gpu_driven_late_indirect");
      x += step_x;

      asset.nodes.push_back(makeNode("gbuffer_late", "viewport.gbuffer_late",
                                     "G-Buffer Late", x, 0.0f));
      addNodeToNode(asset, "gbuffer_late_hiz", "late_indirect", "gbuffer_late",
                    "late_indirect", "ext.gpu_driven_late_indirect");
      connect_in(cur_albedo, "gbuffer_late", "albedo_ao_in");
      connect_in(cur_normal, "gbuffer_late", "normal_mr_in");
      connect_in(cur_receiver, "gbuffer_late", "receiver_in");
      connect_in(cur_depth, "gbuffer_late", "depth_in");
      cur_albedo = {"gbuffer_late", "albedo_ao", "res.gbuffer_albedo_ao"};
      cur_normal = {"gbuffer_late", "normal_mr", "res.gbuffer_normal_mr"};
      cur_receiver = {"gbuffer_late", "receiver", "res.gbuffer_receiver"};
      cur_depth = {"gbuffer_late", "depth", "ext.viewport_depth"};
      x += step_x;
    }

    if (config.enable_vsm_page_mark || config.enable_gpu_driven) {
      asset.nodes.push_back(makeNode("depth_post", "viewport.depth_post",
                                     "Depth Post", x, 180.0f));
      connect_in(cur_depth, "depth_post", "depth");
    }

    asset.nodes.push_back(makeNode("froxel_fill", "viewport.froxel_fill",
                                   "Froxel Fill", x, -160.0f, true, k_ac));
    addNodeToRes(asset, "froxel_fill", "froxel_grid", "ext.froxel_grid");
    addNodeToRes(asset, "froxel_fill", "froxel_counts", "ext.froxel_counts");

    asset.nodes.push_back(
        makeNode("lighting", "viewport.lighting", "Lighting", x, 0.0f));
    connect_in(cur_albedo, "lighting", "albedo_ao");
    connect_in(cur_normal, "lighting", "normal_mr");
    connect_in(cur_receiver, "lighting", "receiver");
    connect_in(cur_depth, "lighting", "depth");
    if (config.enable_shadows) {
      addNodeToNode(asset, "shadow", "shadow_map", "lighting", "shadow_map",
                    "ext.shadow_map");
    }
    addNodeToNode(asset, "froxel_fill", "froxel_grid", "lighting",
                  "froxel_grid", "ext.froxel_grid");
    addNodeToNode(asset, "froxel_fill", "froxel_counts", "lighting",
                  "froxel_counts", "ext.froxel_counts");
    if (config.enable_sdfgi_update) {
      addNodeToNode(asset, "sdfgi_update", "sdfgi_sync", "lighting",
                    "sdfgi_sync", "ext.sdfgi_sync");
    }
    if (use_vrs) {
      addResToNode(asset, "ext.vrs_rate_prev", "lighting", "vrs_rate_prev");
    }
    if (use_hdr_for_fog) {
      addNodeToRes(asset, "lighting", "color_out", "res.hdr_scene");
      cur_hdr = {"lighting", "color_out", "res.hdr_scene"};
    } else {
      addNodeToRes(asset, "lighting", "color_out", "ext.viewport_color");
      cur_color = {"lighting", "color_out", "ext.viewport_color"};
    }
    x += step_x;

    if (use_vrs) {
      asset.nodes.push_back(makeNode("vrs_sobel", "viewport.vrs_sobel",
                                     "VRS Sobel", x, -160.0f, true, k_ac));
      connect_in(cur_color, "vrs_sobel", "color_in");
      addNodeToRes(asset, "vrs_sobel", "vrs_rate_curr", "ext.vrs_rate_curr");

      if (config.enable_vrs_rate_mask) {
        asset.nodes.push_back(makeNode("vrs_rate_mask",
                                       "viewport.vrs_rate_mask",
                                       "VRS Rate Mask", x, 0.0f));
        addNodeToNode(asset, "vrs_sobel", "vrs_rate_curr", "vrs_rate_mask",
                      "vrs_rate_curr", "ext.vrs_rate_curr");
        connect_in(cur_color, "vrs_rate_mask", "color_in");
        cur_color = {"vrs_rate_mask", "color_out", "ext.viewport_color"};
        x += step_x;
      }
    }

    if (use_hdr_for_fog) {
      if (config.enable_hdr_ribbons) {
        asset.nodes.push_back(makeNode("hdr_ribbons", "viewport.hdr_ribbons",
                                       "HDR Ribbons", x, 0.0f));
        connect_in(cur_depth, "hdr_ribbons", "depth");
        connect_in(cur_hdr, "hdr_ribbons", "hdr_in");
        cur_hdr = {"hdr_ribbons", "hdr_out", "res.hdr_scene"};
        x += step_x;
      }
      asset.nodes.push_back(makeNode("volumetric_fog_compute",
                                     "viewport.volumetric_fog_compute",
                                     "Fog Compute", x, -160.0f, true, k_ac));
      addNodeToRes(asset, "volumetric_fog_compute", "fog_integrated",
                   "ext.volumetric_fog_integrated");

      asset.nodes.push_back(makeNode("volumetric_fog",
                                     "viewport.volumetric_fog",
                                     "Volumetric Fog", x, 0.0f));
      addNodeToNode(asset, "volumetric_fog_compute", "fog_integrated",
                    "volumetric_fog", "fog_integrated",
                    "ext.volumetric_fog_integrated");
      connect_in(cur_depth, "volumetric_fog", "depth");
      connect_in(cur_hdr, "volumetric_fog", "scene_in");
      addNodeToRes(asset, "volumetric_fog", "color_out", "ext.viewport_color");
      cur_color = {"volumetric_fog", "color_out", "ext.viewport_color"};
      x += step_x;
    }

    if (config.enable_post_lighting) {
      asset.nodes.push_back(makeNode("post_lighting", "viewport.post_lighting",
                                     "Post-Lighting", x, 0.0f));
      connect_in(cur_depth, "post_lighting", "depth");
      connect_in(cur_color, "post_lighting", "color_in");
      cur_color = {"post_lighting", "color_out", "ext.viewport_color"};
      x += step_x;
    }
  } else {
    asset.nodes.push_back(
        makeNode("scene", "viewport.scene", "Forward Scene", x, 0.0f));
    if (config.enable_shadows) {
      addNodeToNode(asset, "shadow", "shadow_map", "scene", "shadow_map",
                    "ext.shadow_map");
    }
    if (config.enable_gpu_driven) {
      addResToNode(asset, "ext.gpu_driven_indirect", "scene", "indirect");
    }
    addNodeToRes(asset, "scene", "color_out", "ext.viewport_color");
    addNodeToRes(asset, "scene", "depth_out", "ext.viewport_depth");
    cur_color = {"scene", "color_out", "ext.viewport_color"};
    cur_depth = {"scene", "depth_out", "ext.viewport_depth"};
    x += step_x;

    if (use_late_occlusion) {
      asset.nodes.push_back(makeNode("scene_late_hiz",
                                     "viewport.scene_late_hiz",
                                     "Forward Late Hi-Z", x, 0.0f));
      connect_in(cur_depth, "scene_late_hiz", "depth");
      addNodeToRes(asset, "scene_late_hiz", "late_indirect",
                   "ext.gpu_driven_late_indirect");
      x += step_x;

      asset.nodes.push_back(makeNode("scene_late", "viewport.scene_late",
                                     "Forward Late", x, 0.0f));
      if (config.enable_shadows) {
        addNodeToNode(asset, "shadow", "shadow_map", "scene_late", "shadow_map",
                      "ext.shadow_map");
      }
      addNodeToNode(asset, "scene_late_hiz", "late_indirect", "scene_late",
                    "late_indirect", "ext.gpu_driven_late_indirect");
      connect_in(cur_color, "scene_late", "color_in");
      connect_in(cur_depth, "scene_late", "depth_in");
      cur_color = {"scene_late", "color_out", "ext.viewport_color"};
      cur_depth = {"scene_late", "depth_out", "ext.viewport_depth"};
      x += step_x;
    }

    if (config.enable_gpu_driven) {
      asset.nodes.push_back(makeNode("depth_post", "viewport.depth_post",
                                     "Depth Post", x, 180.0f));
      connect_in(cur_depth, "depth_post", "depth");
    }
  }

  if (config.enable_outline) {
    asset.nodes.push_back(
        makeNode("outline", "viewport.outline", "Outline", x, 0.0f));
    connect_in(cur_depth, "outline", "depth");
    connect_in(cur_color, "outline", "color_in");
    cur_color = {"outline", "color_out", "ext.viewport_color"};
    x += step_x;
  }

  if (config.enable_overlay_lines) {
    const bool sink = !run_overlay_aa;
    asset.nodes.push_back(makeNode("overlay_lines", "viewport.overlay_lines",
                                   "Overlay Lines", x, 160.0f, false, k_gfx,
                                   sink, sink));
    connect_in(cur_depth, "overlay_lines", "depth");
    addNodeToRes(asset, "overlay_lines", "overlay_lines", "ext.overlay_lines");
    if (run_overlay_aa) {
      asset.nodes.push_back(makeNode("overlay_aa_snapshot",
                                     "viewport.overlay_aa_snapshot",
                                     "Overlay AA Snapshot", x, 0.0f));
      connect_in(cur_color, "overlay_aa_snapshot", "color_in");
      addNodeToRes(asset, "overlay_aa_snapshot", "snapshot_out",
                   "res.overlay_aa_snapshot");
      x += step_x;

      asset.nodes.push_back(
          makeNode("overlay_aa", "viewport.overlay_aa", "Overlay AA", x, 0.0f));
      addNodeToNode(asset, "overlay_lines", "overlay_lines", "overlay_aa",
                    "overlay_lines", "ext.overlay_lines");
      addNodeToNode(asset, "overlay_aa_snapshot", "snapshot_out", "overlay_aa",
                    "snapshot_in", "res.overlay_aa_snapshot");
      connect_in(cur_depth, "overlay_aa", "depth");
      connect_in(cur_color, "overlay_aa", "color_in");
      cur_color = {"overlay_aa", "color_out", "ext.viewport_color"};
      x += step_x;
    }
  }

  if (config.enable_volumetric_fog && !use_hdr_for_fog) {
    asset.nodes.push_back(makeNode("fog_snapshot", "viewport.fog_snapshot",
                                   "Fog Snapshot", x, 0.0f));
    connect_in(cur_color, "fog_snapshot", "color_in");
    addNodeToRes(asset, "fog_snapshot", "snapshot_out", "res.fog_snapshot");

    asset.nodes.push_back(makeNode("volumetric_fog_compute",
                                   "viewport.volumetric_fog_compute",
                                   "Fog Compute", x, -160.0f, true, k_ac));
    addNodeToRes(asset, "volumetric_fog_compute", "fog_integrated",
                 "ext.volumetric_fog_integrated");
    x += step_x;

    asset.nodes.push_back(makeNode("volumetric_fog", "viewport.volumetric_fog",
                                   "Volumetric Fog", x, 0.0f));
    addNodeToNode(asset, "volumetric_fog_compute", "fog_integrated",
                  "volumetric_fog", "fog_integrated",
                  "ext.volumetric_fog_integrated");
    connect_in(cur_depth, "volumetric_fog", "depth");
    addNodeToNode(asset, "fog_snapshot", "snapshot_out", "volumetric_fog",
                  "scene_in", "res.fog_snapshot");
    addNodeToRes(asset, "volumetric_fog", "color_out", "ext.viewport_color");
    cur_color = {"volumetric_fog", "color_out", "ext.viewport_color"};
    x += step_x;
  }

  if (config.enable_ssao) {
    asset.nodes.push_back(makeNode("ssao_generate", "viewport.ssao_generate",
                                   "SSAO Generate", x, 160.0f));
    connect_in(cur_depth, "ssao_generate", "depth");
    addNodeToRes(asset, "ssao_generate", "ssao_ao", "res.ssao_ao");

    asset.nodes.push_back(makeNode("ssao_snapshot", "viewport.ssao_snapshot",
                                   "SSAO Snapshot", x, 0.0f));
    connect_in(cur_color, "ssao_snapshot", "color_in");
    addNodeToRes(asset, "ssao_snapshot", "snapshot_out", "res.ssao_snapshot");
    x += step_x;

    asset.nodes.push_back(makeNode("ssao_composite", "viewport.ssao_composite",
                                   "SSAO Composite", x, 0.0f));
    addNodeToNode(asset, "ssao_snapshot", "snapshot_out", "ssao_composite",
                  "snapshot_in", "res.ssao_snapshot");
    addNodeToNode(asset, "ssao_generate", "ssao_ao", "ssao_composite",
                  "ssao_ao", "res.ssao_ao");
    connect_in(cur_color, "ssao_composite", "color_in");
    cur_color = {"ssao_composite", "color_out", "ext.viewport_color"};
    x += step_x;
  }

  if (config.enable_dof) {
    asset.nodes.push_back(makeNode("dof_snapshot", "viewport.dof_snapshot",
                                   "DoF Snapshot", x, 0.0f));
    connect_in(cur_color, "dof_snapshot", "color_in");
    addNodeToRes(asset, "dof_snapshot", "snapshot_out", "res.dof_snapshot");
    x += step_x;

    asset.nodes.push_back(makeNode("dof", "viewport.dof", "DoF", x, 0.0f));
    addNodeToNode(asset, "dof_snapshot", "snapshot_out", "dof", "snapshot_in",
                  "res.dof_snapshot");
    connect_in(cur_depth, "dof", "depth");
    connect_in(cur_color, "dof", "color_in");
    cur_color = {"dof", "color_out", "ext.viewport_color"};
    x += step_x;
  }

  if (config.enable_sdfgi_slice_debug) {
    asset.nodes.push_back(makeNode("sdfgi_slice_debug",
                                   "viewport.sdfgi_slice_debug",
                                   "SDFGI Slice Debug", x, 0.0f));
    if (config.enable_sdfgi_update) {
      addNodeToNode(asset, "sdfgi_update", "sdfgi_sync", "sdfgi_slice_debug",
                    "sdfgi_sync", "ext.sdfgi_sync");
    } else {
      addResToNode(asset, "ext.sdfgi_sync", "sdfgi_slice_debug", "sdfgi_sync");
    }
    connect_in(cur_color, "sdfgi_slice_debug", "color_in");
    cur_color = {"sdfgi_slice_debug", "color_out", "ext.viewport_color"};
    x += step_x;
  }

  if (config.enable_debug_draw) {
    asset.nodes.push_back(
        makeNode("debug_draw", "viewport.debug_draw", "Debug Draw", x, 0.0f));
    connect_in(cur_depth, "debug_draw", "depth");
    connect_in(cur_color, "debug_draw", "color_in");
    cur_color = {"debug_draw", "color_out", "ext.viewport_color"};
    x += step_x;
  }

  if (config.enable_screen_overlays) {
    asset.nodes.push_back(
        makeNode("screen", "viewport.screen", "Screen Overlays", x, 0.0f));
    connect_in(cur_depth, "screen", "depth");
    connect_in(cur_color, "screen", "color_in");
    cur_color = {"screen", "color_out", "ext.viewport_color"};
    x += step_x;
  }

  RenderGraphNodeEntry copy_node =
      makeNode("copy", "viewport.copy", "Viewport Copy", x, 0.0f, false, k_gfx,
               true, true);
  copy_node.parameters.emplace_back(
      "surface_output",
      RenderGraphParamValue::makeString(
          config.surface_output ==
                  MainRenderSurfaceOutput::CpuReadbackTransferSrc
              ? "CpuReadbackTransferSrc"
              : "ZeroCopyShaderRead"));
  asset.nodes.push_back(std::move(copy_node));
  connect_in(cur_color, "copy", "color_in");
  if (use_vrs) {
    addNodeToNode(asset, "vrs_sobel", "vrs_rate_curr", "copy", "vrs_rate_curr",
                  "ext.vrs_rate_curr");
  }
  if (config.surface_output ==
      MainRenderSurfaceOutput::CpuReadbackTransferSrc) {
    addNodeToRes(asset, "copy", "readback_staging", "ext.readback_staging");
  }

  return asset;
}

}  // namespace Blunder
