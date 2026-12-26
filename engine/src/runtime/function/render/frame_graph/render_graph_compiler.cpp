#include "runtime/function/render/frame_graph/render_graph_compiler.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph core must remain device-free and must not include vulkan.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <queue>
#include <unordered_set>

namespace Blunder {
namespace {

void addDiag(std::vector<RenderGraphDiagnostic>& diags,
             RenderGraphDiagCode code, std::string message,
             std::string node_id = {}, std::string port_name = {},
             std::string resource_id = {}) {
  RenderGraphDiagnostic d{};
  d.code = code;
  d.severity = RenderGraphDiagSeverity::Error;
  d.node_id = std::move(node_id);
  d.port_name = std::move(port_name);
  d.resource_id = std::move(resource_id);
  d.message = std::move(message);
  diags.push_back(std::move(d));
}

void resolveScaledExtent(const RenderGraphResourceEntry& entry,
                         const RenderGraphBuildInputs& inputs, uint32_t& out_w,
                         uint32_t& out_h, uint32_t& out_d) {
  uint32_t base_w = 1u;
  uint32_t base_h = 1u;
  uint32_t base_d = entry.depth > 0u ? entry.depth : 1u;
  switch (entry.size_mode) {
    case RenderGraphSizeMode::Fixed:
      base_w = entry.width > 0u ? entry.width : 1u;
      base_h = entry.height > 0u ? entry.height : 1u;
      break;
    case RenderGraphSizeMode::Viewport:
      base_w = inputs.width > 0u ? inputs.width : 1u;
      base_h = inputs.height > 0u ? inputs.height : 1u;
      break;
    case RenderGraphSizeMode::Shadow:
      base_w = inputs.shadow_width > 0u ? inputs.shadow_width : 1u;
      base_h = inputs.shadow_height > 0u ? inputs.shadow_height : 1u;
      break;
    case RenderGraphSizeMode::VrsRate:
      base_w = inputs.vrs_rate_width > 0u ? inputs.vrs_rate_width : 1u;
      base_h = inputs.vrs_rate_height > 0u ? inputs.vrs_rate_height : 1u;
      break;
    case RenderGraphSizeMode::FogGrid:
      base_w = inputs.fog_grid_x > 0u ? inputs.fog_grid_x : 1u;
      base_h = inputs.fog_grid_y > 0u ? inputs.fog_grid_y : 1u;
      base_d = inputs.fog_grid_z > 0u ? inputs.fog_grid_z : 1u;
      break;
  }
  const float sx = entry.size_scale[0] > 0.0f ? entry.size_scale[0] : 1.0f;
  const float sy = entry.size_scale[1] > 0.0f ? entry.size_scale[1] : 1.0f;
  out_w = std::max(1u, static_cast<uint32_t>(std::lround(base_w * sx)));
  out_h = std::max(1u, static_cast<uint32_t>(std::lround(base_h * sy)));
  out_d = std::max(1u, base_d);
}

FrameGraphResourceDesc buildResourceDesc(const RenderGraphResourceEntry& entry,
                                         const RenderGraphBuildInputs& inputs) {
  FrameGraphResourceDesc desc{};
  if (entry.shape == FrameGraphResourceShape::Buffer) {
    desc.size = entry.byte_size > 0u ? entry.byte_size : 16u;
    desc.buffer_stride = entry.buffer_stride;
    desc.usage_flags = entry.usage_flags;
    return desc;
  }
  uint32_t w = 1u, h = 1u, d = 1u;
  resolveScaledExtent(entry, inputs, w, h, d);
  desc.format = entry.format;
  desc.width = w;
  desc.height = h;
  desc.depth = d;
  desc.sample_count = entry.sample_count > 0u ? entry.sample_count : 1u;
  desc.mip_count = entry.mip_count > 0u ? entry.mip_count : 1u;
  desc.array_layers = entry.array_layers > 0u ? entry.array_layers : 1u;
  desc.usage_flags = entry.usage_flags;
  return desc;
}

std::string paramStringOr(const RenderGraphNodeEntry& node,
                          std::string_view key, const char* fallback) {
  if (const RenderGraphParamValue* v = node.findParam(key)) {
    if (v->type == RenderGraphParamType::String && !v->string_val.empty()) {
      return v->string_val;
    }
  }
  return fallback;
}

bool paramBoolOr(const RenderGraphNodeEntry& node, std::string_view key,
                 bool fallback) {
  if (const RenderGraphParamValue* v = node.findParam(key)) {
    if (v->type == RenderGraphParamType::Bool) return v->bool_val;
  }
  return fallback;
}

uint32_t paramUIntOr(const RenderGraphNodeEntry& node, std::string_view key,
                     uint32_t fallback) {
  if (const RenderGraphParamValue* v = node.findParam(key)) {
    if (v->type == RenderGraphParamType::UInt) {
      return static_cast<uint32_t>(v->uint_val);
    }
    if (v->type == RenderGraphParamType::Int && v->int_val >= 0) {
      return static_cast<uint32_t>(v->int_val);
    }
  }
  return fallback;
}

void paramVec4Or(const RenderGraphNodeEntry& node, std::string_view key,
                 float out[4], float d0, float d1, float d2, float d3) {
  if (const RenderGraphParamValue* v = node.findParam(key)) {
    if (v->type == RenderGraphParamType::Vec4) {
      for (int i = 0; i < 4; ++i) out[i] = v->vec_val[i];
      return;
    }
  }
  out[0] = d0;
  out[1] = d1;
  out[2] = d2;
  out[3] = d3;
}

void assignMainResourceHandle(MainRenderGraphHandles& h, std::string_view key,
                              FrameGraphHandle handle) {
  if (key == "viewport.color")
    h.viewport_color = handle;
  else if (key == "viewport.depth")
    h.viewport_depth = handle;
  else if (key == "shadow.map")
    h.shadow_map = handle;
  else if (key == "gbuffer.albedo_ao")
    h.gbuffer_albedo_ao = handle;
  else if (key == "gbuffer.normal_mr")
    h.gbuffer_normal_mr = handle;
  else if (key == "gbuffer.receiver")
    h.gbuffer_receiver = handle;
  else if (key == "hdr.scene")
    h.hdr_scene = handle;
  else if (key == "ssao.ao")
    h.ssao_ao = handle;
  else if (key == "overlay_aa.snapshot")
    h.overlay_aa_snapshot = handle;
  else if (key == "fog.snapshot")
    h.fog_snapshot = handle;
  else if (key == "ssao.snapshot")
    h.ssao_snapshot = handle;
  else if (key == "dof.snapshot")
    h.dof_snapshot = handle;
  else if (key == "vrs.rate_prev")
    h.vrs_rate_prev = handle;
  else if (key == "vrs.rate_curr")
    h.vrs_rate_curr = handle;
  else if (key == "volumetric_fog.integrated")
    h.volumetric_fog_integrated = handle;
  else if (key == "overlay.lines")
    h.overlay_lines = handle;
  else if (key == "gpu_driven.indirect")
    h.gpu_driven_indirect = handle;
  else if (key == "gpu_driven.late_indirect")
    h.gpu_driven_late_indirect = handle;
  else if (key == "froxel.grid")
    h.froxel_grid = handle;
  else if (key == "froxel.counts")
    h.froxel_counts = handle;
  else if (key == "sdfgi.sync")
    h.sdfgi_sync = handle;
  else if (key == "viewport.readback_staging")
    h.readback_staging = handle;
}

void assignMainPassHandle(MainRenderGraphHandles& h, std::string_view type_id,
                          FrameGraphPassHandle handle) {
  if (type_id == "viewport.cull")
    h.pass_cull = handle;
  else if (type_id == "viewport.shadow")
    h.pass_shadow = handle;
  else if (type_id == "viewport.sdfgi_update")
    h.pass_sdfgi_update = handle;
  else if (type_id == "viewport.gbuffer")
    h.pass_gbuffer = handle;
  else if (type_id == "viewport.gbuffer_late_hiz")
    h.pass_gbuffer_late_hiz = handle;
  else if (type_id == "viewport.gbuffer_late")
    h.pass_gbuffer_late = handle;
  else if (type_id == "viewport.depth_post")
    h.pass_depth_post = handle;
  else if (type_id == "viewport.froxel_fill")
    h.pass_froxel_fill = handle;
  else if (type_id == "viewport.lighting")
    h.pass_lighting = handle;
  else if (type_id == "viewport.vrs_sobel")
    h.pass_vrs_sobel = handle;
  else if (type_id == "viewport.vrs_rate_mask")
    h.pass_vrs_rate_mask = handle;
  else if (type_id == "viewport.hdr_ribbons")
    h.pass_hdr_ribbons = handle;
  else if (type_id == "viewport.fog_snapshot")
    h.pass_fog_snapshot = handle;
  else if (type_id == "viewport.volumetric_fog_compute")
    h.pass_volumetric_fog_compute = handle;
  else if (type_id == "viewport.volumetric_fog")
    h.pass_volumetric_fog = handle;
  else if (type_id == "viewport.post_lighting")
    h.pass_post_lighting = handle;
  else if (type_id == "viewport.scene")
    h.pass_forward_scene = handle;
  else if (type_id == "viewport.scene_late_hiz")
    h.pass_forward_late_hiz = handle;
  else if (type_id == "viewport.scene_late")
    h.pass_forward_late = handle;
  else if (type_id == "viewport.outline")
    h.pass_outline = handle;
  else if (type_id == "viewport.overlay_lines")
    h.pass_overlay_lines = handle;
  else if (type_id == "viewport.overlay_aa_snapshot")
    h.pass_overlay_aa_snapshot = handle;
  else if (type_id == "viewport.overlay_aa")
    h.pass_overlay_aa = handle;
  else if (type_id == "viewport.ssao_generate")
    h.pass_ssao_generate = handle;
  else if (type_id == "viewport.ssao_snapshot")
    h.pass_ssao_snapshot = handle;
  else if (type_id == "viewport.ssao_composite")
    h.pass_ssao_composite = handle;
  else if (type_id == "viewport.dof_snapshot")
    h.pass_dof_snapshot = handle;
  else if (type_id == "viewport.dof")
    h.pass_dof = handle;
  else if (type_id == "viewport.sdfgi_slice_debug")
    h.pass_sdfgi_slice_debug = handle;
  else if (type_id == "viewport.debug_draw")
    h.pass_debug_draw = handle;
  else if (type_id == "viewport.screen")
    h.pass_screen = handle;
  else if (type_id == "viewport.copy")
    h.pass_copy = handle;
}

std::string portKey(std::string_view node_id, std::string_view port_name) {
  std::string k;
  k.reserve(node_id.size() + 1 + port_name.size());
  k.append(node_id);
  k.push_back('\x1f');
  k.append(port_name);
  return k;
}

}  // namespace

void RenderGraphBuildInputs::populateExternalsFromMain(
    const MainRenderGraphConfig& config,
    const MainRenderGraphExternalResources& ext) {
  width = config.width > 0u ? config.width : 1u;
  height = config.height > 0u ? config.height : 1u;
  shadow_width = config.shadow_width > 0u ? config.shadow_width : 1u;
  shadow_height = config.shadow_height > 0u ? config.shadow_height : 1u;
  vrs_rate_width = config.vrs_rate_width > 0u ? config.vrs_rate_width : 1u;
  vrs_rate_height = config.vrs_rate_height > 0u ? config.vrs_rate_height : 1u;
  fog_grid_x = config.fog_grid_x > 0u ? config.fog_grid_x : 1u;
  fog_grid_y = config.fog_grid_y > 0u ? config.fog_grid_y : 1u;
  fog_grid_z = config.fog_grid_z > 0u ? config.fog_grid_z : 1u;

  auto put_tex = [&](const char* key, rhi::IGpuTexture* tex, uint32_t w,
                     uint32_t h, uint32_t d, FrameGraphFormat fmt,
                     bool concurrent = false) {
    if (!tex) return;
    RenderGraphExternalBinding b{};
    b.texture = tex;
    b.width = w;
    b.height = h;
    b.depth = d;
    b.format = fmt;
    b.concurrent_queues = concurrent;
    externals[key] = b;
  };
  auto put_buf = [&](const char* key, rhi::IGpuBuffer* buf, uint64_t bytes,
                     bool concurrent = false) {
    if (!buf || bytes == 0u) return;
    RenderGraphExternalBinding b{};
    b.buffer = buf;
    b.byte_size = bytes;
    b.concurrent_queues = concurrent;
    externals[key] = b;
  };

  put_tex("viewport.color", ext.viewport_color, width, height, 1u,
          config.color_format);
  put_tex("viewport.depth", ext.viewport_depth, width, height, 1u,
          config.depth_format);
  put_tex("shadow.map", ext.shadow_map, shadow_width, shadow_height, 1u,
          FrameGraphFormat::D32_SFLOAT);
  put_tex("vrs.rate_prev", ext.vrs_rate_prev, vrs_rate_width, vrs_rate_height,
          1u, FrameGraphFormat::R8_UINT, true);
  put_tex("vrs.rate_curr", ext.vrs_rate_curr, vrs_rate_width, vrs_rate_height,
          1u, FrameGraphFormat::R8_UINT, true);
  put_tex("volumetric_fog.integrated", ext.volumetric_fog_integrated,
          fog_grid_x, fog_grid_y, fog_grid_z,
          FrameGraphFormat::R16G16B16A16_SFLOAT, true);
  put_tex("overlay.lines", ext.overlay_lines_color, width, height, 1u,
          config.color_format);
  put_buf("gpu_driven.indirect", ext.gpu_driven_indirect,
          ext.gpu_driven_indirect_bytes);
  put_buf("gpu_driven.late_indirect", ext.gpu_driven_late_indirect,
          ext.gpu_driven_late_indirect_bytes);
  put_buf("froxel.grid", ext.froxel_grid, ext.froxel_grid_bytes, true);
  put_buf("froxel.counts", ext.froxel_counts, ext.froxel_counts_bytes, true);
  put_buf("sdfgi.sync", ext.sdfgi_sync, ext.sdfgi_sync_bytes, true);
  put_buf("viewport.readback_staging", ext.readback_staging,
          ext.readback_staging_bytes);
}

void RenderGraphBuildInputs::populateCallbacksFromMain(
    const MainRenderGraphCallbacks& cbs) {
  auto put = [&](const char* key, const MainRenderGraphCallbacks::PassFn& fn) {
    if (fn) pass_callbacks[key] = fn;
  };
  put("viewport.cull", cbs.on_cull);
  put("viewport.shadow", cbs.on_shadow);
  put("viewport.sdfgi_update", cbs.on_sdfgi_update);
  put("viewport.gbuffer", cbs.on_gbuffer);
  put("viewport.gbuffer_late_hiz", cbs.on_gbuffer_late_hiz);
  put("viewport.gbuffer_late", cbs.on_gbuffer_late);
  put("viewport.depth_post", cbs.on_depth_post);
  put("viewport.froxel_fill", cbs.on_froxel_fill);
  put("viewport.lighting", cbs.on_lighting);
  put("viewport.vrs_sobel", cbs.on_vrs_sobel);
  put("viewport.vrs_rate_mask", cbs.on_vrs_rate_mask);
  put("viewport.hdr_ribbons", cbs.on_hdr_ribbons);
  put("viewport.fog_snapshot", cbs.on_fog_snapshot);
  put("viewport.volumetric_fog_compute", cbs.on_volumetric_fog_compute);
  put("viewport.volumetric_fog", cbs.on_volumetric_fog);
  put("viewport.post_lighting", cbs.on_post_lighting);
  put("viewport.scene", cbs.on_forward_scene);
  put("viewport.scene_late_hiz", cbs.on_forward_late_hiz);
  put("viewport.scene_late", cbs.on_forward_late);
  put("viewport.outline", cbs.on_outline);
  put("viewport.overlay_lines", cbs.on_overlay_lines);
  put("viewport.overlay_aa_snapshot", cbs.on_overlay_aa_snapshot);
  put("viewport.overlay_aa", cbs.on_overlay_aa);
  put("viewport.ssao_generate", cbs.on_ssao_generate);
  put("viewport.ssao_snapshot", cbs.on_ssao_snapshot);
  put("viewport.ssao_composite", cbs.on_ssao_composite);
  put("viewport.dof_snapshot", cbs.on_dof_snapshot);
  put("viewport.dof", cbs.on_dof);
  put("viewport.sdfgi_slice_debug", cbs.on_sdfgi_slice_debug);
  put("viewport.debug_draw", cbs.on_debug_draw);
  put("viewport.screen", cbs.on_screen);
  put("viewport.copy", cbs.on_copy);
}

bool RenderGraphCompiler::packPushConstants(
    const std::vector<RenderGraphPushConstantEntry>& entries,
    std::vector<uint8_t>& out_bytes,
    std::vector<RenderGraphDiagnostic>& out_diagnostics,
    std::string_view node_id) {
  out_bytes.clear();
  for (const auto& entry : entries) {
    const RenderGraphParamValue& v = entry.value;
    auto append_aligned = [&](const void* ptr, size_t sz, size_t align) {
      const size_t aligned_off =
          (out_bytes.size() + align - 1u) & ~(align - 1u);
      if (aligned_off > out_bytes.size()) {
        out_bytes.resize(aligned_off, 0u);
      }
      out_bytes.resize(aligned_off + sz);
      std::memcpy(out_bytes.data() + aligned_off, ptr, sz);
    };
    switch (v.type) {
      case RenderGraphParamType::Bool: {
        const uint32_t b = v.bool_val ? 1u : 0u;
        append_aligned(&b, sizeof(b), 4u);
        break;
      }
      case RenderGraphParamType::Int: {
        const int32_t i = static_cast<int32_t>(v.int_val);
        append_aligned(&i, sizeof(i), 4u);
        break;
      }
      case RenderGraphParamType::UInt: {
        const uint32_t u = static_cast<uint32_t>(v.uint_val);
        append_aligned(&u, sizeof(u), 4u);
        break;
      }
      case RenderGraphParamType::Float: {
        append_aligned(&v.float_val, sizeof(float), 4u);
        break;
      }
      case RenderGraphParamType::Vec2: {
        append_aligned(v.vec_val, sizeof(float) * 2u, 8u);
        break;
      }
      case RenderGraphParamType::Vec3: {
        append_aligned(v.vec_val, sizeof(float) * 3u, 16u);
        break;
      }
      case RenderGraphParamType::Vec4: {
        append_aligned(v.vec_val, sizeof(float) * 4u, 16u);
        break;
      }
      case RenderGraphParamType::String:
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidParameterType,
                "Push constant '" + entry.name + "' cannot be a String",
                std::string(node_id), entry.name);
        return false;
    }
    if (out_bytes.size() > 128u) {
      addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
              "Packed push constants exceed 128 bytes", std::string(node_id),
              entry.name);
      return false;
    }
  }
  const size_t rounded = (out_bytes.size() + 3u) & ~size_t{3u};
  if (rounded > 128u) {
    addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
            "Packed push constants exceed 128 bytes", std::string(node_id));
    return false;
  }
  if (rounded > out_bytes.size()) {
    out_bytes.resize(rounded, 0u);
  }
  return true;
}

RenderGraphCompileOutput RenderGraphCompiler::buildAndCompile(
    FrameGraph& graph, const RenderGraphAsset& asset,
    const FrameGraphNodeRegistry& registry,
    const RenderGraphBuildInputs& inputs,
    const FrameGraphCompileOptions& compile_options) {
  RenderGraphCompileOutput out{};
  if (!validateRenderGraphAsset(asset, registry, out.diagnostics)) {
    return out;
  }

  graph.reset();
  GraphBuilder builder(graph);

  // 1. Import externals & create transients.
  for (const auto& r : asset.externals) {
    FrameGraphResourceDesc desc = buildResourceDesc(r, inputs);
    const std::string& key = !r.external_key.empty() ? r.external_key : r.id;
    auto it = inputs.externals.find(key);
    if (it == inputs.externals.end()) {
      it = inputs.externals.find(r.id);
    }
    if (it == inputs.externals.end()) {
      it = inputs.externals.find(r.name);
    }

    if (it != inputs.externals.end()) {
      const RenderGraphExternalBinding& b = it->second;
      if (r.shape == FrameGraphResourceShape::Buffer) {
        if (b.byte_size > 0u) desc.size = b.byte_size;
        if (b.buffer == nullptr) {
          if (inputs.use_transient_for_missing_externals) {
            const FrameGraphHandle h =
                builder.createTransient(r.shape, desc, r.name.c_str());
            out.resource_handles[r.id] = h;
            assignMainResourceHandle(out.main_handles, key, h);
            continue;
          }
          addDiag(out.diagnostics, RenderGraphDiagCode::CompileFailed,
                  "External buffer '" + key + "' bound to nullptr", {}, {},
                  r.id);
          return out;
        }
        const FrameGraphHandle h = builder.importExternal(
            desc, b.buffer, r.name.c_str(),
            r.concurrent_queues || b.concurrent_queues);
        out.resource_handles[r.id] = h;
        assignMainResourceHandle(out.main_handles, key, h);
      } else {
        if (b.width > 0u) desc.width = b.width;
        if (b.height > 0u) desc.height = b.height;
        if (b.depth > 0u) desc.depth = b.depth;
        if (b.format != FrameGraphFormat::Undefined) desc.format = b.format;
        if (b.texture == nullptr) {
          if (inputs.use_transient_for_missing_externals) {
            const FrameGraphHandle h =
                builder.createTransient(r.shape, desc, r.name.c_str());
            out.resource_handles[r.id] = h;
            assignMainResourceHandle(out.main_handles, key, h);
            continue;
          }
          addDiag(out.diagnostics, RenderGraphDiagCode::CompileFailed,
                  "External texture '" + key + "' bound to nullptr", {}, {},
                  r.id);
          return out;
        }
        const FrameGraphHandle h = builder.importExternal(
            desc, b.texture, r.name.c_str(),
            r.concurrent_queues || b.concurrent_queues);
        out.resource_handles[r.id] = h;
        assignMainResourceHandle(out.main_handles, key, h);
      }
    } else if (inputs.use_transient_for_missing_externals) {
      const FrameGraphHandle h =
          builder.createTransient(r.shape, desc, r.name.c_str());
      out.resource_handles[r.id] = h;
      assignMainResourceHandle(out.main_handles, key, h);
    } else {
      addDiag(out.diagnostics, RenderGraphDiagCode::CompileFailed,
              "Missing external resource binding for '" + key + "'", {}, {},
              r.id);
      return out;
    }
  }

  for (const auto& r : asset.transients) {
    const FrameGraphResourceDesc desc = buildResourceDesc(r, inputs);
    const FrameGraphHandle h =
        builder.createTransient(r.shape, desc, r.name.c_str());
    out.resource_handles[r.id] = h;
    assignMainResourceHandle(out.main_handles, r.name, h);
  }

  // 2. Build enabled-node map & topological order for handle propagation.
  std::unordered_map<std::string, const RenderGraphNodeEntry*> enabled_nodes;
  std::unordered_map<std::string, const FrameGraphNodeDescriptor*> node_descs;
  std::unordered_map<std::string, std::unordered_set<std::string>> adj;
  std::unordered_map<std::string, int> indegree;
  std::unordered_map<std::string, std::unordered_set<std::string>> res_writers;
  std::unordered_map<std::string, std::unordered_set<std::string>> res_readers;

  for (const auto& n : asset.nodes) {
    if (!n.enabled) continue;
    enabled_nodes[n.id] = &n;
    node_descs[n.id] = registry.find(n.type);
    indegree[n.id] = 0;
  }
  for (const auto& e : asset.edges) {
    if (!e.from_node.empty() && !e.to_node.empty() &&
        enabled_nodes.count(e.from_node) && enabled_nodes.count(e.to_node)) {
      if (adj[e.from_node].insert(e.to_node).second) {
        indegree[e.to_node]++;
      }
    } else if (!e.from_node.empty() && !e.to_resource.empty() &&
               enabled_nodes.count(e.from_node)) {
      res_writers[e.to_resource].insert(e.from_node);
    } else if (!e.from_resource.empty() && !e.to_node.empty() &&
               enabled_nodes.count(e.to_node)) {
      res_readers[e.from_resource].insert(e.to_node);
    }
  }
  for (const auto& [rid, writers] : res_writers) {
    auto rit = res_readers.find(rid);
    if (rit == res_readers.end()) continue;
    const auto& readers = rit->second;
    for (const std::string& w : writers) {
      const bool w_is_rmw = readers.count(w) > 0;
      for (const std::string& rd : readers) {
        if (w == rd) continue;
        const bool r_is_rmw = writers.count(rd) > 0;
        if (w_is_rmw && r_is_rmw) continue;
        if (adj[w].insert(rd).second) {
          indegree[rd]++;
        }
      }
    }
  }

  std::queue<std::string> q;
  for (const auto& n : asset.nodes) {
    if (n.enabled && indegree[n.id] == 0) {
      q.push(n.id);
    }
  }
  std::vector<const RenderGraphNodeEntry*> topo_nodes;
  topo_nodes.reserve(enabled_nodes.size());
  while (!q.empty()) {
    const std::string cur = q.front();
    q.pop();
    topo_nodes.push_back(enabled_nodes[cur]);
    auto it = adj.find(cur);
    if (it == adj.end()) continue;
    for (const auto& nxt : it->second) {
      if (--indegree[nxt] == 0) q.push(nxt);
    }
  }

  // 3. Resolve port -> FrameGraphHandle mappings (explicit + bidirectional).
  std::unordered_map<std::string, FrameGraphHandle> port_handles;
  std::unordered_set<std::string> bound_ports;

  // Pass 3a: explicit resource endpoints & edge explicit resource attributes.
  for (const auto& e : asset.edges) {
    if (!e.from_resource.empty() && !e.to_node.empty() &&
        enabled_nodes.count(e.to_node)) {
      const std::string pk = portKey(e.to_node, e.to_port);
      port_handles[pk] = out.resource_handles[e.from_resource];
      bound_ports.insert(pk);
    } else if (!e.from_node.empty() && !e.to_resource.empty() &&
               enabled_nodes.count(e.from_node)) {
      const std::string pk = portKey(e.from_node, e.from_port);
      port_handles[pk] = out.resource_handles[e.to_resource];
      bound_ports.insert(pk);
    } else if (!e.from_node.empty() && !e.to_node.empty() &&
               enabled_nodes.count(e.from_node) &&
               enabled_nodes.count(e.to_node)) {
      const std::string sk = portKey(e.from_node, e.from_port);
      const std::string dk = portKey(e.to_node, e.to_port);
      bound_ports.insert(sk);
      bound_ports.insert(dk);
      if (!e.resource.empty()) {
        const FrameGraphHandle h = out.resource_handles[e.resource];
        port_handles[sk] = h;
        port_handles[dk] = h;
      }
    }
  }

  // Pass 3b: bidirectional fixpoint propagation across in_place_source_port
  // and enabled node-to-node edges.
  bool changed = true;
  while (changed) {
    changed = false;
    for (const RenderGraphNodeEntry* n : topo_nodes) {
      const FrameGraphNodeDescriptor* desc = node_descs[n->id];
      if (!desc) continue;
      auto sync_pair = [&](const std::string& a, const std::string& b) {
        auto ait = port_handles.find(a);
        auto bit = port_handles.find(b);
        if (ait != port_handles.end() && ait->second.valid() &&
            bit == port_handles.end()) {
          port_handles[b] = ait->second;
          changed = true;
        } else if (bit != port_handles.end() && bit->second.valid() &&
                   ait == port_handles.end()) {
          port_handles[a] = bit->second;
          changed = true;
        }
      };
      if (!desc->allows_custom_ports) {
        for (const auto& p : desc->ports) {
          if (!p.in_place_source_port.empty()) {
            sync_pair(portKey(n->id, p.in_place_source_port),
                      portKey(n->id, p.name));
          }
        }
      } else {
        for (const auto& p : n->ports) {
          if (!p.in_place_source_port.empty()) {
            sync_pair(portKey(n->id, p.in_place_source_port),
                      portKey(n->id, p.name));
          }
        }
      }
    }
    for (const auto& e : asset.edges) {
      if (!e.from_node.empty() && !e.to_node.empty() &&
          enabled_nodes.count(e.from_node) && enabled_nodes.count(e.to_node)) {
        const std::string sk = portKey(e.from_node, e.from_port);
        const std::string dk = portKey(e.to_node, e.to_port);
        auto sit = port_handles.find(sk);
        auto dit = port_handles.find(dk);
        if (sit != port_handles.end() && sit->second.valid() &&
            dit == port_handles.end()) {
          port_handles[dk] = sit->second;
          changed = true;
        } else if (dit != port_handles.end() && dit->second.valid() &&
                   sit == port_handles.end()) {
          port_handles[sk] = dit->second;
          changed = true;
        }
      }
    }
  }

  for (const std::string& pk : bound_ports) {
    auto pit = port_handles.find(pk);
    if (pit == port_handles.end() || !pit->second.valid()) {
      const size_t sep = pk.find('\x1f');
      const std::string nid = sep == std::string::npos ? pk : pk.substr(0, sep);
      const std::string pname =
          sep == std::string::npos ? std::string{} : pk.substr(sep + 1);
      addDiag(out.diagnostics, RenderGraphDiagCode::CompileFailed,
              "Bound port '" + pname + "' on node '" + nid +
                  "' did not resolve to a FrameGraphHandle",
              nid, pname);
      return out;
    }
  }

  // 4. Add passes in topological order, bind reads/writes & execute callbacks.
  bool staged_any_custom = false;
  auto abort_staged = [&]() {
    if (staged_any_custom && inputs.custom_pass_runtime != nullptr) {
      inputs.custom_pass_runtime->discardPreparedPasses(
          inputs.staging_generation);
    }
  };
  struct PendingMainCallback {
    FrameGraphPassHandle pass_handle{};
    MainRenderGraphCallbacks::PassFn fn;
  };
  std::vector<PendingMainCallback> pending_main_callbacks;

  for (const RenderGraphNodeEntry* n : topo_nodes) {
    const FrameGraphNodeDescriptor* desc = node_descs[n->id];
    const FrameGraphQueueKind eff_queue =
        n->has_explicit_queue ? n->queue : desc->default_queue;
    const bool eff_sink = n->has_explicit_sink ? n->sink : desc->default_sink;
    const bool is_custom_compute = (n->type == "CustomComputePass");
    const bool is_custom_fullscreen = (n->type == "CustomFullscreenPass");
    const bool eff_parallel =
        (is_custom_compute || is_custom_fullscreen)
            ? false
            : (n->has_allow_parallel_override
                   ? n->allow_parallel_record
                   : desc->default_allow_parallel_record);

    const std::string pass_name =
        !n->label.empty() ? n->id : n->type;
    const char* fg_name = (n->type.rfind("viewport.", 0) == 0)
                              ? n->type.c_str()
                              : pass_name.c_str();

    const FrameGraphPassHandle ph = builder.addPass(fg_name, eff_queue);
    builder.setAllowParallelRecord(ph, eff_parallel);
    if (eff_sink) {
      builder.markSink(ph);
    }
    out.pass_handles[n->id] = ph;
    assignMainPassHandle(out.main_handles, n->type, ph);

    if (!desc->allows_custom_ports) {
      const bool copy_readback =
          (n->type == "viewport.copy") &&
          paramStringOr(*n, "surface_output", "ZeroCopyShaderRead") ==
              "CpuReadbackTransferSrc";

      for (const auto& p : desc->ports) {
        auto hit = port_handles.find(portKey(n->id, p.name));
        if (hit == port_handles.end() || !hit->second.valid()) {
          continue;
        }
        // In-place input port is recorded as a write by FrameGraph (matching
        // MainRenderGraphBuilder RMW passes).
        const bool is_in_place_input = [&]() {
          for (const auto& op : desc->ports) {
            if (op.in_place_source_port == p.name) return true;
          }
          return false;
        }();
        if (is_in_place_input) {
          continue;
        }
        FrameGraphUsage usage = p.usage;
        if (copy_readback && p.name == "color_in") {
          usage = FrameGraphUsage::TransferSrc;
        }
        if (p.direction == RenderGraphPortDirection::Input) {
          builder.read(ph, hit->second, usage);
        } else {
          builder.write(ph, hit->second, usage);
        }
      }

      if (desc->build_fn) {
        RenderGraphNodeBuildContext bctx{};
        bctx.builder = &builder;
        bctx.node = n;
        bctx.descriptor = desc;
        bctx.inputs = &inputs;
        bctx.pass_handle = ph;
        if (!desc->build_fn(bctx, out.diagnostics)) {
          abort_staged();
          return out;
        }
      }

      // Defer binding MainRenderGraphCallbacks until all out.main_handles
      // pass handles have been assigned (matching MainRenderGraphBuilder).
      auto cb_it = inputs.pass_callbacks.find(n->id);
      if (cb_it == inputs.pass_callbacks.end()) {
        cb_it = inputs.pass_callbacks.find(n->type);
      }
      if (cb_it != inputs.pass_callbacks.end() && cb_it->second) {
        pending_main_callbacks.push_back(
            PendingMainCallback{ph, cb_it->second});
      }
    } else if (is_custom_compute || is_custom_fullscreen) {
      std::vector<uint8_t> pc_bytes;
      if (!packPushConstants(n->push_constants, pc_bytes, out.diagnostics,
                             n->id)) {
        abort_staged();
        return out;
      }

      CustomPassCompileDesc cdesc{};
      cdesc.node_id = n->id;
      cdesc.pass_kind = is_custom_compute ? CustomPassKind::Compute
                                          : CustomPassKind::Fullscreen;
      cdesc.shader_path = paramStringOr(*n, "shader_path", "");
      if (!cdesc.shader_path.empty() && !inputs.asset_base_dir.empty()) {
        const std::filesystem::path sp(cdesc.shader_path);
        if (!sp.is_absolute()) {
          std::error_code ec;
          if (!std::filesystem::exists(sp, ec) || ec) {
            ec.clear();
            const std::filesystem::path rel = inputs.asset_base_dir / sp;
            if (std::filesystem::exists(rel, ec) && !ec) {
              const std::u8string u8 = rel.lexically_normal().generic_u8string();
              cdesc.shader_path.assign(
                  reinterpret_cast<const char*>(u8.data()), u8.size());
            }
          }
        }
      }
      cdesc.entry_point = paramStringOr(*n, "entry_point", "main");
      cdesc.vertex_entry = paramStringOr(*n, "vertex_entry", "vertexMain");
      cdesc.fragment_entry =
          paramStringOr(*n, "fragment_entry", "fragmentMain");
      cdesc.queue = eff_queue;
      const std::string dmode =
          paramStringOr(*n, "dispatch_mode", "Explicit");
      if (dmode == "ViewportScaled") {
        cdesc.dispatch_mode = CustomDispatchMode::ViewportScaled;
      } else if (dmode == "OutputScaled") {
        cdesc.dispatch_mode = CustomDispatchMode::OutputScaled;
      } else {
        cdesc.dispatch_mode = CustomDispatchMode::Explicit;
      }
      cdesc.dispatch_xyz[0] = std::max(1u, paramUIntOr(*n, "dispatch_x", 1u));
      cdesc.dispatch_xyz[1] = std::max(1u, paramUIntOr(*n, "dispatch_y", 1u));
      cdesc.dispatch_xyz[2] = std::max(1u, paramUIntOr(*n, "dispatch_z", 1u));
      cdesc.group_size_xyz[0] =
          std::max(1u, paramUIntOr(*n, "group_size_x", 8u));
      cdesc.group_size_xyz[1] =
          std::max(1u, paramUIntOr(*n, "group_size_y", 8u));
      cdesc.group_size_xyz[2] =
          std::max(1u, paramUIntOr(*n, "group_size_z", 1u));
      cdesc.load_op = paramStringOr(*n, "load_op", "Clear") == "Load"
                          ? CustomLoadOp::Load
                          : CustomLoadOp::Clear;
      paramVec4Or(*n, "clear_color", cdesc.clear_color, 0.0f, 0.0f, 0.0f, 1.0f);
      cdesc.blend_enable = paramBoolOr(*n, "blend_enable", false);
      cdesc.sampler_filter =
          paramStringOr(*n, "sampler_filter", "Linear") == "Nearest"
              ? CustomSamplerFilter::Nearest
              : CustomSamplerFilter::Linear;
      cdesc.push_constant_bytes = pc_bytes;
      cdesc.staging_generation = inputs.staging_generation;

      for (const auto& p : n->ports) {
        auto hit = port_handles.find(portKey(n->id, p.name));
        if (hit == port_handles.end() || !hit->second.valid()) {
          continue;
        }
        bool is_in_place_input = false;
        for (const auto& op : n->ports) {
          if (op.in_place_source_port == p.name) {
            is_in_place_input = true;
            break;
          }
        }
        if (is_in_place_input) {
          continue;
        }
        const FrameGraphHandle h = hit->second;
        if (p.direction == RenderGraphPortDirection::Input) {
          builder.read(ph, h, p.usage);
        } else {
          builder.write(ph, h, p.usage);
        }
        CustomPassBindingSpec bspec{};
        bspec.port_name = p.name;
        bspec.direction = p.direction;
        bspec.shape = p.shape;
        bspec.usage = p.usage;
        bspec.format = p.format != FrameGraphFormat::Undefined
                           ? p.format
                           : graph.resourceDesc(h).format;
        bspec.set = p.set;
        bspec.binding = p.binding;
        bspec.handle = h;
        cdesc.bindings.push_back(std::move(bspec));
      }

      if (inputs.custom_pass_runtime != nullptr) {
        uint64_t runtime_handle = 0;
        bool got_active = false;
        if (inputs.reuse_active_custom_passes) {
          got_active = inputs.custom_pass_runtime->lookupActivePass(
              n->id, runtime_handle);
          if (!got_active) {
            abort_staged();
            addDiag(out.diagnostics, RenderGraphDiagCode::CompileFailed,
                    "Active custom pass pipeline missing for node '" + n->id +
                        "'; full staging reload required",
                    n->id);
            return out;
          }
        }
        if (!got_active) {
          if (!inputs.custom_pass_runtime->prepareCustomPass(
                  cdesc, runtime_handle, out.diagnostics)) {
            abort_staged();
            return out;
          }
          staged_any_custom = true;
        }
        out.prepared_custom_handles[n->id] = runtime_handle;

        CustomPassRecordContext rctx{};
        rctx.graph = &graph;
        rctx.viewport_width = inputs.width;
        rctx.viewport_height = inputs.height;
        rctx.frame_slot = inputs.frame_slot;
        rctx.resolved_bindings = cdesc.bindings;
        rctx.push_constant_bytes = std::move(pc_bytes);
        rctx.dispatch_mode = cdesc.dispatch_mode;
        rctx.dispatch_xyz[0] = cdesc.dispatch_xyz[0];
        rctx.dispatch_xyz[1] = cdesc.dispatch_xyz[1];
        rctx.dispatch_xyz[2] = cdesc.dispatch_xyz[2];
        rctx.group_size_xyz[0] = cdesc.group_size_xyz[0];
        rctx.group_size_xyz[1] = cdesc.group_size_xyz[1];
        rctx.group_size_xyz[2] = cdesc.group_size_xyz[2];
        rctx.clear_color[0] = cdesc.clear_color[0];
        rctx.clear_color[1] = cdesc.clear_color[1];
        rctx.clear_color[2] = cdesc.clear_color[2];
        rctx.clear_color[3] = cdesc.clear_color[3];

        ICustomPassRuntime* rt = inputs.custom_pass_runtime;
        builder.setExecute(
            ph, [rt, runtime_handle, rctx = std::move(rctx)](
                    IFrameGraphRecorder& rec) {
              rt->recordCustomPass(runtime_handle, rctx, rec);
            });
      }
    }
  }

  // 4b. Bind all MainRenderGraphCallbacks now that out.main_handles is complete.
  for (const auto& pending : pending_main_callbacks) {
    const MainRenderGraphHandles captured_handles = out.main_handles;
    builder.setExecute(
        pending.pass_handle,
        [cb = pending.fn, captured_handles](IFrameGraphRecorder& rec) {
          cb(rec, captured_handles);
        });
  }

  // 5. Compile FrameGraph.
  out.compile_result = graph.compile(compile_options);
  if (!out.compile_result.ok) {
    abort_staged();
    addDiag(out.diagnostics, RenderGraphDiagCode::CompileFailed,
            "FrameGraph compile failed with reason " +
                std::to_string(static_cast<int>(out.compile_result.reason)));
    return out;
  }

  // Record external resources whose first live pass access is a custom pass so
  // callers (e.g. RenderSystem) can emit initial layout transitions on the
  // accessing queue and reject unsupported exclusive AsyncCompute accesses.
  {
    std::unordered_map<uint32_t, std::string> pass_idx_to_node_id;
    for (const auto& [nid, ph] : out.pass_handles) {
      pass_idx_to_node_id[ph.index] = nid;
    }
    struct ExtMeta {
      std::string key;
      std::string resource_id;
    };
    std::unordered_map<uint32_t, ExtMeta> res_idx_to_ext;
    for (const auto& r : asset.externals) {
      auto rit = out.resource_handles.find(r.id);
      if (rit != out.resource_handles.end() &&
          graph.resourceKind(rit->second) == FrameGraphResourceKind::External) {
        const std::string& key =
            !r.external_key.empty() ? r.external_key : r.id;
        res_idx_to_ext[rit->second.index] = ExtMeta{key, r.id};
      }
    }
    if (!res_idx_to_ext.empty()) {
      std::unordered_set<uint32_t> seen_ext_res;
      for (const FrameGraphPassHandle ph : graph.livePasses()) {
        auto nit_id = pass_idx_to_node_id.find(ph.index);
        if (nit_id == pass_idx_to_node_id.end()) continue;
        auto ne_it = enabled_nodes.find(nit_id->second);
        if (ne_it == enabled_nodes.end()) continue;
        const RenderGraphNodeEntry* ne = ne_it->second;
        const FrameGraphNodeDescriptor* desc = node_descs[ne->id];
        if (!desc) continue;
        const bool is_custom =
            (ne->type == "CustomComputePass" ||
             ne->type == "CustomFullscreenPass");
        if (!desc->allows_custom_ports) {
          for (const auto& p : desc->ports) {
            bool is_in_place_input = false;
            for (const auto& op : desc->ports) {
              if (op.in_place_source_port == p.name) {
                is_in_place_input = true;
                break;
              }
            }
            if (is_in_place_input) continue;
            auto pit = port_handles.find(portKey(ne->id, p.name));
            if (pit == port_handles.end() || !pit->second.valid()) continue;
            if (res_idx_to_ext.count(pit->second.index) > 0) {
              seen_ext_res.insert(pit->second.index);
            }
          }
        } else {
          for (const auto& p : ne->ports) {
            bool is_in_place_input = false;
            for (const auto& op : ne->ports) {
              if (op.in_place_source_port == p.name) {
                is_in_place_input = true;
                break;
              }
            }
            if (is_in_place_input) continue;
            auto pit = port_handles.find(portKey(ne->id, p.name));
            if (pit == port_handles.end() || !pit->second.valid()) continue;
            auto ek = res_idx_to_ext.find(pit->second.index);
            if (ek == res_idx_to_ext.end()) continue;
            if (!seen_ext_res.insert(pit->second.index).second) continue;
            if (is_custom) {
              FirstCustomExternalAccess info{};
              info.external_key = ek->second.key;
              info.resource_id = ek->second.resource_id;
              info.node_id = ne->id;
              info.port_name = p.name;
              info.shape = graph.resourceShape(pit->second);
              info.usage = p.usage;
              info.access = (p.direction == RenderGraphPortDirection::Output)
                                ? FrameGraphAccessKind::Write
                                : FrameGraphAccessKind::Read;
              info.queue = graph.effectivePassQueue(ph);
              info.concurrent_queues = graph.isResourceConcurrent(pit->second);
              out.first_custom_external_usages[ek->second.key] = p.usage;
              out.first_custom_external_accesses[ek->second.key] =
                  std::move(info);
            }
          }
        }
      }
    }
  }

  if (staged_any_custom && !inputs.defer_commit_custom_passes &&
      inputs.custom_pass_runtime != nullptr) {
    inputs.custom_pass_runtime->commitPreparedPasses(inputs.staging_generation);
  }

  out.ok = true;
  return out;
}

bool RenderGraphCompiler::validateFirstCustomExternalAccesses(
    const RenderGraphCompileOutput& output,
    const RenderGraphBuildInputs& inputs, bool dedicated_async_compute,
    std::vector<RenderGraphDiagnostic>& out_diagnostics) {
  if (!dedicated_async_compute) {
    return true;
  }
  bool ok = true;
  for (const auto& [key, access] : output.first_custom_external_accesses) {
    if (access.queue != FrameGraphQueueKind::AsyncCompute) {
      continue;
    }
    auto ext_it = inputs.externals.find(key);
    const bool backing_concurrent =
        (ext_it != inputs.externals.end()) && ext_it->second.concurrent_queues;
    if (!backing_concurrent) {
      addDiag(out_diagnostics, RenderGraphDiagCode::CompileFailed,
              "First live access to exclusive external resource '" + key +
                  "' cannot run on AsyncCompute custom pass '" +
                  access.node_id + "' (missing concurrent queue sharing or "
                  "initial Graphics queue ownership transfer)",
              access.node_id, access.port_name, access.resource_id);
      ok = false;
    }
  }
  return ok;
}

}  // namespace Blunder
