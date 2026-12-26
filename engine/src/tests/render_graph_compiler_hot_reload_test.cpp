#include "runtime/function/render/frame_graph/frame_graph_node_registry.h"
#include "runtime/function/render/frame_graph/render_graph_compiler.h"
#include "runtime/function/render/frame_graph/render_graph_hot_reload.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "render_graph_compiler_hot_reload_test must remain device-free and must not include vulkan.h"
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace {

int g_failures = 0;

void expect(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

class MockTexture final : public Blunder::rhi::IGpuTexture {};
class MockBuffer final : public Blunder::rhi::IGpuBuffer {
 public:
  void upload(const void*, uint64_t) override {}
  uint64_t size() const override { return 1024; }
};

class MockRecorder final : public Blunder::IFrameGraphRecorder {
 public:
  void pipelineBarrier(const Blunder::FrameGraphBarrier&) override {}
};

class MockCustomPassRuntime final : public Blunder::ICustomPassRuntime {
 public:
  bool fail_prepare{false};
  int prepare_calls{0};
  int commit_calls{0};
  int discard_calls{0};
  int record_calls{0};
  uint64_t active_handle{0};
  uint64_t next_handle{100};
  std::vector<uint8_t> last_pc_bytes;

  std::unordered_map<uint64_t, uint64_t> staged;

  bool prepareCustomPass(
      const Blunder::CustomPassCompileDesc& desc, uint64_t& out_runtime_handle,
      std::vector<Blunder::RenderGraphDiagnostic>& out_diagnostics) override {
    ++prepare_calls;
    if (fail_prepare) {
      Blunder::RenderGraphDiagnostic d{};
      d.code = Blunder::RenderGraphDiagCode::ShaderCompileError;
      d.severity = Blunder::RenderGraphDiagSeverity::Error;
      d.node_id = desc.node_id;
      d.message = "mock shader compile error";
      out_diagnostics.push_back(d);
      return false;
    }
    out_runtime_handle = next_handle++;
    last_pc_bytes = desc.push_constant_bytes;
    staged[desc.staging_generation] = out_runtime_handle;
    return true;
  }

  bool lookupActivePass(std::string_view,
                        uint64_t& out_runtime_handle) const override {
    if (active_handle == 0) return false;
    out_runtime_handle = active_handle;
    return true;
  }

  void commitPreparedPasses(uint64_t staging_generation) override {
    ++commit_calls;
    auto it = staged.find(staging_generation);
    if (it != staged.end()) {
      active_handle = it->second;
      staged.erase(it);
    }
  }

  void discardPreparedPasses(uint64_t staging_generation) override {
    ++discard_calls;
    staged.erase(staging_generation);
  }

  void recordCustomPass(uint64_t, const Blunder::CustomPassRecordContext&,
                        Blunder::IFrameGraphRecorder&) override {
    ++record_calls;
  }
};

std::set<std::string> livePassNames(const Blunder::FrameGraph& g) {
  std::set<std::string> out;
  for (const auto& ph : g.livePasses()) {
    out.insert(g.passName(ph));
  }
  return out;
}

void writeFile(const std::filesystem::path& p, const std::string& content,
               bool bump_mtime = false) {
  std::filesystem::create_directories(p.parent_path());
  std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
  ofs << content;
  ofs.close();
  if (bump_mtime) {
    std::error_code ec;
    const auto wt = std::filesystem::last_write_time(p, ec);
    if (!ec) {
      std::filesystem::last_write_time(
          p, wt + std::chrono::seconds(2), ec);
    }
  }
}

bool waitForReload(Blunder::RenderGraphHotReloadManager& hr,
                   const Blunder::FrameGraphNodeRegistry& reg,
                   const Blunder::RenderGraphBuildInputs& inputs) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (std::chrono::steady_clock::now() < deadline) {
    if (hr.pollAndReloadIfChanged(reg, inputs)) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }
  return false;
}

std::string uniquePidSuffix() {
#ifdef _WIN32
  return std::to_string(_getpid());
#else
  return std::to_string(getpid());
#endif
}

void testMainRenderGraphParity() {
  using namespace Blunder;
  const FrameGraphNodeRegistry reg = FrameGraphNodeRegistry::createDefault();

  MockTexture color, depth, shadow, vrs_prev, vrs_curr, fog, lines;
  MockBuffer ind, late_ind, froxel_g, froxel_c, sdfgi, staging;

  MainRenderGraphExternalResources ext{};
  ext.viewport_color = &color;
  ext.viewport_depth = &depth;
  ext.shadow_map = &shadow;
  ext.vrs_rate_prev = &vrs_prev;
  ext.vrs_rate_curr = &vrs_curr;
  ext.volumetric_fog_integrated = &fog;
  ext.overlay_lines_color = &lines;
  ext.gpu_driven_indirect = &ind;
  ext.gpu_driven_indirect_bytes = 1024;
  ext.gpu_driven_late_indirect = &late_ind;
  ext.gpu_driven_late_indirect_bytes = 1024;
  ext.froxel_grid = &froxel_g;
  ext.froxel_grid_bytes = 1024;
  ext.froxel_counts = &froxel_c;
  ext.froxel_counts_bytes = 1024;
  ext.sdfgi_sync = &sdfgi;
  ext.sdfgi_sync_bytes = 1024;
  ext.readback_staging = &staging;
  ext.readback_staging_bytes = 1024;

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
  cfg.enable_ssao = true;
  cfg.enable_dof = true;
  cfg.enable_sdfgi_update = true;
  cfg.enable_sdfgi_slice_debug = true;
  cfg.enable_debug_draw = true;
  cfg.enable_screen_overlays = true;

  const RenderGraphAsset asset = buildDefaultMainRenderGraphAsset(cfg);
  RenderGraphBuildInputs inputs{};
  inputs.populateExternalsFromMain(cfg, ext);

  const FrameGraphCompileOptions modes[] = {
      {false, false},
      {true, false},
      {true, true},
  };
  for (const auto& opts : modes) {
    FrameGraph ref_fg;
    MainRenderGraphBuilder::build(ref_fg, cfg, ext, {});
    expect("ref compile ok", ref_fg.compile(opts).ok);
    expect("ref barriers ok", ref_fg.planBarriers().ok);

    FrameGraph asset_fg;
    const auto out = RenderGraphCompiler::buildAndCompile(
        asset_fg, asset, reg, inputs, opts);
    expect("asset compile ok", out.ok);
    expect("asset barriers ok", asset_fg.planBarriers().ok);
    expect("parity live pass sets",
           livePassNames(ref_fg) == livePassNames(asset_fg));
  }

  // Forward + late-occlusion callback handle parity (P0-5).
  {
    MainRenderGraphConfig fwd_cfg = cfg;
    fwd_cfg.use_deferred = false;
    fwd_cfg.enable_late_occlusion = true;
    fwd_cfg.enable_gpu_driven = true;
    RenderGraphAsset fwd_asset = buildDefaultMainRenderGraphAsset(fwd_cfg);

    // Also reorder asset.nodes (move cull after scene) to verify P0-10
    // resource-mediated topological sorting.
    std::reverse(fwd_asset.nodes.begin(), fwd_asset.nodes.end());

    bool saw_forward = false;
    bool late_valid_in_forward = false;
    RenderGraphBuildInputs fwd_inputs{};
    fwd_inputs.populateExternalsFromMain(fwd_cfg, ext);
    fwd_inputs.pass_callbacks["viewport.scene"] =
        [&](IFrameGraphRecorder&, const MainRenderGraphHandles& h) {
          saw_forward = true;
          late_valid_in_forward = h.pass_forward_late.valid();
        };

    FrameGraph fwd_fg;
    const auto fwd_out = RenderGraphCompiler::buildAndCompile(
        fwd_fg, fwd_asset, reg, fwd_inputs, {false, false});
    expect("reordered forward compile ok", fwd_out.ok);
    FrameGraphTransientPool mock_pool;
    FrameGraphTransientPool::BackendCallbacks pool_cbs{};
    pool_cbs.create_texture = [](const FrameGraphResourceDesc&, uint32_t)
        -> std::unique_ptr<rhi::IGpuTexture> {
      return std::make_unique<MockTexture>();
    };
    pool_cbs.create_buffer = [](const FrameGraphResourceDesc&, uint32_t)
        -> std::unique_ptr<rhi::IGpuBuffer> {
      return std::make_unique<MockBuffer>();
    };
    mock_pool.setCallbacks(std::move(pool_cbs));
    expect("reordered forward allocate ok", fwd_fg.allocate(mock_pool).ok);
    expect("reordered forward barriers ok", fwd_fg.planBarriers().ok);
    // Invoke viewport.scene execute callback directly via live pass list.
    MockRecorder rec;
    for (const auto& ph : fwd_fg.livePasses()) {
      if (fwd_fg.passName(ph) == "viewport.scene") {
        const auto er = fwd_fg.executePass(ph, rec);
        expect("forward executePass ok", er.ok);
      }
    }
    expect("forward callback invoked", saw_forward);
    expect("pass_forward_late valid inside on_forward_scene",
           late_valid_in_forward);
  }
}

void testPushConstantsAndHotReload() {
  using namespace Blunder;
  const FrameGraphNodeRegistry reg = FrameGraphNodeRegistry::createDefault();

  // Push constant packing check (std430 alignment: {Bool, UInt, Vec4} => 32B).
  {
    std::vector<RenderGraphPushConstantEntry> pcs = {
        {"flag", RenderGraphParamValue::makeBool(true)},
        {"count", RenderGraphParamValue::makeUInt(7)},
        {"tint", RenderGraphParamValue::makeVec4(1.0f, 0.5f, 0.25f, 1.0f)},
    };
    std::vector<uint8_t> bytes;
    std::vector<RenderGraphDiagnostic> diags;
    expect("packPushConstants ok",
           RenderGraphCompiler::packPushConstants(pcs, bytes, diags));
    expect("packPushConstants std430 size == 32", bytes.size() == 32u);
    uint32_t flag = 0, count = 0;
    float tint[4]{};
    std::memcpy(&flag, bytes.data(), 4);
    std::memcpy(&count, bytes.data() + 4, 4);
    std::memcpy(tint, bytes.data() + 16, 16);
    expect("pc flag == 1", flag == 1u);
    expect("pc count == 7", count == 7u);
    expect("pc tint.y == 0.5", tint[1] == 0.5f);
  }
  {
    std::vector<RenderGraphPushConstantEntry> pcs = {
        {"flag", RenderGraphParamValue::makeBool(true)},
        {"tint", RenderGraphParamValue::makeVec4(0.25f, 0.5f, 0.75f, 1.0f)},
    };
    std::vector<uint8_t> bytes;
    std::vector<RenderGraphDiagnostic> diags;
    expect("packPushConstants Bool+Vec4 ok",
           RenderGraphCompiler::packPushConstants(pcs, bytes, diags));
    expect("packPushConstants Bool+Vec4 size == 32", bytes.size() == 32u);
    float tint[4]{};
    std::memcpy(tint, bytes.data() + 16, 16);
    expect("Bool+Vec4 tint aligned at offset 16", tint[0] == 0.25f && tint[3] == 1.0f);
  }

  // Hot reload end-to-end with PID-unique temp dir and subdir shader.
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() /
      ("blunder_fg_slice5a_hr_test_" + uniquePidSuffix());
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const std::filesystem::path shader_path = dir / "shaders" / "test_pass.slang";
  const std::filesystem::path graph_path = dir / "test.rendergraph";

  writeFile(shader_path, "// v1 shader\n");

  auto make_yaml = [&](const std::string& r, const std::string& g) {
    return "schema_version: 1\n"
           "name: \"hr_test\"\n"
           "externals:\n"
           "  - id: \"ext.out\"\n"
           "    name: \"out\"\n"
           "    external_key: \"out\"\n"
           "    shape: Texture\n"
           "    format: R8G8B8A8_UNORM\n"
           "    size_mode: Fixed\n"
           "    width: 16\n"
           "    height: 16\n"
           "nodes:\n"
           "  - id: \"pass\"\n"
           "    type: \"CustomFullscreenPass\"\n"
           "    enabled: true\n"
           "    sink: true\n"
           "    ports:\n"
           "      - name: \"color\"\n"
           "        direction: Output\n"
           "        shape: Texture\n"
           "        usage: ColorAttachment\n"
           "        format: R8G8B8A8_UNORM\n"
           "        binding: 0\n"
           "    parameters:\n"
           "      shader_path: \"shaders/test_pass.slang\"\n"
           "    push_constants:\n"
           "      - name: \"tint\"\n"
           "        type: Vec4\n"
           "        value: [" + r + ", " + g + ", 0.0, 1.0]\n"
           "edges:\n"
           "  - from_node: \"pass\"\n"
           "    from_port: \"color\"\n"
           "    to_resource: \"ext.out\"\n";
  };

  MockCustomPassRuntime mock_rt;
  RenderGraphBuildInputs val_inputs{};
  val_inputs.width = 16;
  val_inputs.height = 16;
  val_inputs.custom_pass_runtime = &mock_rt;
  val_inputs.use_transient_for_missing_externals = true;

  RenderGraphHotReloadManager hr;
  writeFile(graph_path, make_yaml("1.0", "0.0"));
  expect("initial watchFile ok", hr.watchFile(graph_path, reg, val_inputs));
  expect("gen == 1", hr.activeGeneration() == 1u);
  expect("reloadSuccessCount == 1", hr.reloadSuccessCount() == 1u);
  expect("fallbackCount == 0", hr.fallbackCount() == 0u);
  const uint64_t v1_handle = mock_rt.active_handle;
  expect("v1 handle committed", v1_handle != 0u);

  // Test reuse_active_custom_passes misses active state -> must fail without
  // wiping existing active bundles (P0-6).
  {
    MockCustomPassRuntime empty_rt;
    RenderGraphBuildInputs reuse_inputs = val_inputs;
    reuse_inputs.custom_pass_runtime = &empty_rt;
    reuse_inputs.reuse_active_custom_passes = true;
    FrameGraph fg_miss;
    const auto miss_out = RenderGraphCompiler::buildAndCompile(
        fg_miss, *hr.activeAsset(), reg, reuse_inputs);
    expect("reuse missing active fails cleanly", !miss_out.ok);
    expect("reuse missing active does not commit", empty_rt.commit_calls == 0);
  }

  // Test asset_base_dir resolves relative shader_path (P1-7).
  {
    struct PathCaptureRT final : public ICustomPassRuntime {
      std::string captured;
      bool prepareCustomPass(const CustomPassCompileDesc& desc, uint64_t& h,
                             std::vector<RenderGraphDiagnostic>&) override {
        captured = desc.shader_path;
        h = 1;
        return true;
      }
      void commitPreparedPasses(uint64_t) override {}
      void discardPreparedPasses(uint64_t) override {}
      void recordCustomPass(uint64_t, const CustomPassRecordContext&,
                            IFrameGraphRecorder&) override {}
    } cap_rt;
    RenderGraphBuildInputs base_inputs = val_inputs;
    base_inputs.custom_pass_runtime = &cap_rt;
    base_inputs.asset_base_dir = dir;
    FrameGraph fg_base;
    expect("asset_base_dir compile ok",
           RenderGraphCompiler::buildAndCompile(fg_base, *hr.activeAsset(), reg,
                                                base_inputs)
               .ok);
    expect("relative shader_path resolved against asset_base_dir",
           cap_rt.captured.find("shaders/test_pass.slang") != std::string::npos &&
               std::filesystem::path(cap_rt.captured).is_absolute());
  }

  // Broken YAML syntax -> fallback keeps v1.
  writeFile(graph_path, "schema_version: [broken", true);
  expect("broken yaml reload fails", !hr.reloadNow(reg, val_inputs));
  expect("fallbackCount == 1", hr.fallbackCount() == 1u);
  expect("gen stays 1", hr.activeGeneration() == 1u);
  expect("v1 handle preserved", mock_rt.active_handle == v1_handle);

  // ShaderCompileError -> discardPreparedPasses, keeps v1.
  mock_rt.fail_prepare = true;
  writeFile(graph_path, make_yaml("0.0", "1.0"), true);
  expect("shader error reload fails", !hr.reloadNow(reg, val_inputs));
  expect("discard called", mock_rt.discard_calls >= 1);
  expect("fallbackCount == 2", hr.fallbackCount() == 2u);
  expect("v1 handle still preserved", mock_rt.active_handle == v1_handle);
  expect("ShaderCompileError diag",
         !hr.lastDiagnostics().empty() &&
             hr.lastDiagnostics()[0].code ==
                 RenderGraphDiagCode::ShaderCompileError);

  // Missing file -> FileReadError, keeps v1.
  std::filesystem::remove(graph_path);
  expect("missing file reload fails", !hr.reloadNow(reg, val_inputs));
  expect("FileReadError diag",
         !hr.lastDiagnostics().empty() &&
             hr.lastDiagnostics()[0].code == RenderGraphDiagCode::FileReadError);

  // Recover with valid v2 edit.
  mock_rt.fail_prepare = false;
  writeFile(graph_path, make_yaml("0.0", "1.0"), true);
  expect("v2 reload succeeds", waitForReload(hr, reg, val_inputs));
  expect("v2 gen advanced", hr.activeGeneration() > 1u);
  expect("v2 handle committed", mock_rt.active_handle != v1_handle);
  expect("lastDiagnostics empty", hr.lastDiagnostics().empty());

  // Touch referenced .slang file in subdirectory -> triggers reload (P1-8).
  const uint64_t gen_before_slang = hr.activeGeneration();
  writeFile(shader_path, "// v2 shader edited\n", true);
  expect("shader edit in subdir triggers reload",
         waitForReload(hr, reg, val_inputs));
  expect("gen advanced after shader edit",
         hr.activeGeneration() > gen_before_slang);

  hr.stopWatching();
  std::filesystem::remove_all(dir);
}

void testFirstCustomExternalAccessesAndValidation() {
  using namespace Blunder;
  FrameGraphNodeRegistry reg = FrameGraphNodeRegistry::createDefault();

  FrameGraphNodeDescriptor builtin_sink{};
  builtin_sink.type_id = "test.builtin_sink";
  builtin_sink.default_sink = true;
  builtin_sink.ports = {
      {"in", RenderGraphPortDirection::Input, FrameGraphResourceShape::Texture,
       FrameGraphUsage::Sampled, true},
  };
  reg.registerNode(builtin_sink);

  FrameGraphNodeDescriptor builtin_init{};
  builtin_init.type_id = "test.builtin_init";
  builtin_init.ports = {
      {"out", RenderGraphPortDirection::Output,
       FrameGraphResourceShape::Texture, FrameGraphUsage::ColorAttachment,
       true},
  };
  reg.registerNode(builtin_init);

  // 1) Multiple externals:
  //    - ext.a: first accessed by AsyncCompute custom pass, backing exclusive
  //      even though YAML sets concurrent_queues: true -> must be rejected.
  //    - ext.b: first accessed by Graphics custom pass (in_place write) -> tracked.
  //    - ext.c: first accessed by built-in pass -> NOT tracked.
  //    - ext.d: missing from inputs.externals, replaced by transient -> NOT tracked.
  //    - ext.e: first accessed by AsyncCompute custom pass, backing concurrent -> allowed.
  const std::string yaml =
      "schema_version: 1\n"
      "name: \"first_ext_test\"\n"
      "externals:\n"
      "  - { id: ext.a, name: a, external_key: a, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 8, height: 8, concurrent_queues: true }\n"
      "  - { id: ext.b, name: b, external_key: b, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 8, height: 8 }\n"
      "  - { id: ext.c, name: c, external_key: c, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 8, height: 8 }\n"
      "  - { id: ext.d, name: d, external_key: d, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 8, height: 8 }\n"
      "  - { id: ext.e, name: e, external_key: e, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 8, height: 8, concurrent_queues: true }\n"
      "nodes:\n"
      "  - id: cs_a\n"
      "    type: CustomComputePass\n"
      "    queue: AsyncCompute\n"
      "    ports:\n"
      "      - { name: out_a, direction: Output, shape: Texture, usage: Storage, format: R8G8B8A8_UNORM, binding: 0 }\n"
      "      - { name: out_e, direction: Output, shape: Texture, usage: Storage, format: R8G8B8A8_UNORM, binding: 1 }\n"
      "    parameters:\n"
      "      shader_path: \"dummy.slang\"\n"
      "  - id: cs_b\n"
      "    type: CustomComputePass\n"
      "    queue: Graphics\n"
      "    ports:\n"
      "      - { name: in_b, direction: Input, shape: Texture, usage: Storage, format: R8G8B8A8_UNORM, binding: 0 }\n"
      "      - { name: out_b, direction: Output, shape: Texture, usage: Storage, format: R8G8B8A8_UNORM, binding: 0, in_place_source_port: in_b }\n"
      "      - { name: out_d, direction: Output, shape: Texture, usage: Storage, format: R8G8B8A8_UNORM, binding: 1 }\n"
      "    parameters:\n"
      "      shader_path: \"dummy.slang\"\n"
      "  - id: bi_c\n"
      "    type: test.builtin_init\n"
      "  - id: cs_c\n"
      "    type: CustomComputePass\n"
      "    queue: Graphics\n"
      "    ports:\n"
      "      - { name: in_c, direction: Input, shape: Texture, usage: Storage, format: R8G8B8A8_UNORM, binding: 0 }\n"
      "      - { name: out_c, direction: Output, shape: Texture, usage: Storage, format: R8G8B8A8_UNORM, binding: 0, in_place_source_port: in_c }\n"
      "    parameters:\n"
      "      shader_path: \"dummy.slang\"\n"
      "  - { id: sink_a, type: test.builtin_sink }\n"
      "  - { id: sink_b, type: test.builtin_sink }\n"
      "  - { id: sink_c, type: test.builtin_sink }\n"
      "  - { id: sink_d, type: test.builtin_sink }\n"
      "  - { id: sink_e, type: test.builtin_sink }\n"
      "edges:\n"
      "  - { from_node: cs_a, from_port: out_a, to_node: sink_a, to_port: in, resource: ext.a }\n"
      "  - { from_node: cs_a, from_port: out_e, to_node: sink_e, to_port: in, resource: ext.e }\n"
      "  - { from_resource: ext.b, to_node: cs_b, to_port: in_b }\n"
      "  - { from_node: cs_b, from_port: out_b, to_node: sink_b, to_port: in, resource: ext.b }\n"
      "  - { from_node: cs_b, from_port: out_d, to_node: sink_d, to_port: in, resource: ext.d }\n"
      "  - { from_node: bi_c, from_port: out, to_node: cs_c, to_port: in_c, resource: ext.c }\n"
      "  - { from_node: cs_c, from_port: out_c, to_node: sink_c, to_port: in, resource: ext.c }\n";

  RenderGraphAsset asset;
  std::vector<RenderGraphDiagnostic> diags;
  expect("first_ext parse ok", parseRenderGraphAsset(yaml, asset, diags));

  MockTexture tex_a, tex_b, tex_c, tex_e;
  RenderGraphBuildInputs inputs{};
  inputs.width = 8;
  inputs.height = 8;
  inputs.use_transient_for_missing_externals = true;
  inputs.externals["a"] = {&tex_a, nullptr, 0, 8, 8, 1,
                           FrameGraphFormat::R8G8B8A8_UNORM, false};
  inputs.externals["b"] = {&tex_b, nullptr, 0, 8, 8, 1,
                           FrameGraphFormat::R8G8B8A8_UNORM, false};
  inputs.externals["c"] = {&tex_c, nullptr, 0, 8, 8, 1,
                           FrameGraphFormat::R8G8B8A8_UNORM, false};
  inputs.externals["e"] = {&tex_e, nullptr, 0, 8, 8, 1,
                           FrameGraphFormat::R8G8B8A8_UNORM, true};

  FrameGraph fg;
  const FrameGraphCompileOptions ac_opts{true, false};
  const RenderGraphCompileOutput out =
      RenderGraphCompiler::buildAndCompile(fg, asset, reg, inputs, ac_opts);
  if (!out.ok) {
    for (const auto& d : out.diagnostics) {
      std::fprintf(stderr, "  diag[%d] node='%s' port='%s' res='%s': %s\n",
                   static_cast<int>(d.code), d.node_id.c_str(),
                   d.port_name.c_str(), d.resource_id.c_str(),
                   d.message.c_str());
    }
  }
  expect("first_ext compile ok", out.ok);
  if (!out.ok) {
    return;
  }
  expect("ext.a tracked", out.first_custom_external_accesses.count("a") == 1u);
  expect("ext.b tracked", out.first_custom_external_accesses.count("b") == 1u);
  expect("ext.e tracked", out.first_custom_external_accesses.count("e") == 1u);
  expect("ext.c excluded (builtin first)",
         out.first_custom_external_accesses.count("c") == 0u);
  expect("ext.d excluded (transient stand-in)",
         out.first_custom_external_accesses.count("d") == 0u);

  if (auto it = out.first_custom_external_accesses.find("a");
      it != out.first_custom_external_accesses.end()) {
    expect("ext.a queue == AsyncCompute",
           it->second.queue == FrameGraphQueueKind::AsyncCompute);
    expect("ext.a shape == Texture",
           it->second.shape == FrameGraphResourceShape::Texture);
    expect("ext.a node_id == cs_a", it->second.node_id == "cs_a");
  }

  if (auto it = out.first_custom_external_accesses.find("b");
      it != out.first_custom_external_accesses.end()) {
    expect("ext.b queue == Graphics",
           it->second.queue == FrameGraphQueueKind::Graphics);
    expect("ext.b in_place reports Storage write",
           it->second.usage == FrameGraphUsage::Storage &&
               it->second.access == FrameGraphAccessKind::Write &&
               it->second.port_name == "out_b");
  }

  // Validation MUST reject ext.a because backing inputs.externals["a"].concurrent_queues is false
  // even though YAML lied with concurrent_queues: true!
  std::vector<RenderGraphDiagnostic> vdiags;
  expect("validate rejects exclusive AsyncCompute first access",
         !RenderGraphCompiler::validateFirstCustomExternalAccesses(
             out, inputs, /*dedicated_async_compute=*/true, vdiags));
  expect("structured diag emitted for ext.a",
         vdiags.size() == 1u &&
             vdiags[0].code == RenderGraphDiagCode::CompileFailed &&
             vdiags[0].node_id == "cs_a" && vdiags[0].port_name == "out_a" &&
             vdiags[0].resource_id == "ext.a");

  // On Graphics-only fallback (dedicated_async_compute == false), ext.a passes.
  std::vector<RenderGraphDiagnostic> gfx_vdiags;
  FrameGraph fg_gfx;
  const RenderGraphCompileOutput out_gfx =
      RenderGraphCompiler::buildAndCompile(fg_gfx, asset, reg, inputs,
                                           FrameGraphCompileOptions{false, false});
  expect("first_ext gfx compile ok", out_gfx.ok);
  if (auto it = out_gfx.first_custom_external_accesses.find("a");
      it != out_gfx.first_custom_external_accesses.end()) {
    expect("ext.a effective queue == Graphics on fallback",
           it->second.queue == FrameGraphQueueKind::Graphics);
  }
  expect("validate passes without dedicated async compute",
         RenderGraphCompiler::validateFirstCustomExternalAccesses(
             out_gfx, inputs, /*dedicated_async_compute=*/false, gfx_vdiags));
  expect("no diags on fallback", gfx_vdiags.empty());

  // When backing ext.a is concurrent, validation passes with dedicated async compute.
  inputs.externals["a"].concurrent_queues = true;
  std::vector<RenderGraphDiagnostic> ok_vdiags;
  expect("validate passes when backing ext.a is concurrent",
         RenderGraphCompiler::validateFirstCustomExternalAccesses(
             out, inputs, /*dedicated_async_compute=*/true, ok_vdiags));
  expect("no diags when concurrent", ok_vdiags.empty());
}

}  // namespace

int main() {
  testMainRenderGraphParity();
  testPushConstantsAndHotReload();
  testFirstCustomExternalAccessesAndValidation();
  if (g_failures > 0) {
    std::fprintf(stderr, "render_graph_compiler_hot_reload_test: %d failure(s)\n",
                 g_failures);
    return 1;
  }
  std::printf("render_graph_compiler_hot_reload_test PASSED\n");
  return 0;
}
