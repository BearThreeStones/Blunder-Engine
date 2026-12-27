#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "runtime/function/render/frame_graph/frame_graph_node_registry.h"

namespace Blunder {

enum class CustomPassKind : uint8_t {
  Compute = 0,
  Fullscreen = 1,
};

enum class CustomDispatchMode : uint8_t {
  Explicit = 0,
  ViewportScaled = 1,
  OutputScaled = 2,
};

enum class CustomLoadOp : uint8_t {
  Clear = 0,
  Load = 1,
};

enum class CustomSamplerFilter : uint8_t {
  Linear = 0,
  Nearest = 1,
};

struct CustomPassBindingSpec {
  std::string port_name;
  RenderGraphPortDirection direction{RenderGraphPortDirection::Input};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphUsage usage{FrameGraphUsage::Sampled};
  FrameGraphFormat format{FrameGraphFormat::Undefined};
  uint32_t set{0};
  uint32_t binding{0};
  FrameGraphHandle handle{};
};

struct CustomPassCompileDesc {
  std::string node_id;
  CustomPassKind pass_kind{CustomPassKind::Compute};
  std::string shader_path;
  std::string entry_point;     // Compute
  std::string vertex_entry;    // Fullscreen
  std::string fragment_entry;  // Fullscreen
  FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
  CustomDispatchMode dispatch_mode{CustomDispatchMode::Explicit};
  uint32_t dispatch_xyz[3]{1u, 1u, 1u};
  uint32_t group_size_xyz[3]{8u, 8u, 1u};
  CustomLoadOp load_op{CustomLoadOp::Clear};
  float clear_color[4]{0.0f, 0.0f, 0.0f, 1.0f};
  bool blend_enable{false};
  CustomSamplerFilter sampler_filter{CustomSamplerFilter::Linear};
  std::vector<CustomPassBindingSpec> bindings;
  std::vector<uint8_t> push_constant_bytes;
  uint64_t staging_generation{0};
};

struct CustomPassRecordContext {
  const FrameGraph* graph{nullptr};
  uint32_t viewport_width{0};
  uint32_t viewport_height{0};
  uint32_t frame_slot{0};
  std::vector<CustomPassBindingSpec> resolved_bindings;
  std::vector<uint8_t> push_constant_bytes;
  CustomDispatchMode dispatch_mode{CustomDispatchMode::Explicit};
  uint32_t dispatch_xyz[3]{1u, 1u, 1u};
  uint32_t group_size_xyz[3]{8u, 8u, 1u};
  float clear_color[4]{0.0f, 0.0f, 0.0f, 1.0f};
};

class BLUNDER_CORE_API ICustomPassRuntime {
 public:
  virtual ~ICustomPassRuntime() = default;

  virtual bool prepareCustomPass(
      const CustomPassCompileDesc& desc, uint64_t& out_runtime_handle,
      std::vector<RenderGraphDiagnostic>& out_diagnostics) = 0;

  virtual bool lookupActivePass(std::string_view /*node_id*/,
                                uint64_t& /*out_runtime_handle*/) const {
    return false;
  }

  virtual void commitPreparedPasses(uint64_t staging_generation) = 0;
  virtual void discardPreparedPasses(uint64_t staging_generation) = 0;

  virtual void recordCustomPass(uint64_t runtime_handle,
                                const CustomPassRecordContext& ctx,
                                IFrameGraphRecorder& recorder) = 0;
};

struct RenderGraphExternalBinding {
  rhi::IGpuTexture* texture{nullptr};
  rhi::IGpuBuffer* buffer{nullptr};
  uint64_t byte_size{0};
  uint32_t width{0};
  uint32_t height{0};
  uint32_t depth{1};
  FrameGraphFormat format{FrameGraphFormat::Undefined};
  bool concurrent_queues{false};
};

struct BLUNDER_CORE_API RenderGraphBuildInputs {
  uint32_t width{1};
  uint32_t height{1};
  uint32_t shadow_width{1024};
  uint32_t shadow_height{1024};
  uint32_t vrs_rate_width{1};
  uint32_t vrs_rate_height{1};
  uint32_t fog_grid_x{1};
  uint32_t fog_grid_y{1};
  uint32_t fog_grid_z{1};

  std::unordered_map<std::string, RenderGraphExternalBinding> externals;
  std::unordered_map<std::string, MainRenderGraphCallbacks::PassFn>
      pass_callbacks;

  ICustomPassRuntime* custom_pass_runtime{nullptr};
  std::filesystem::path asset_base_dir;
  uint32_t frame_slot{0};
  uint64_t staging_generation{1};
  bool reuse_active_custom_passes{false};
  bool defer_commit_custom_passes{false};
  bool use_transient_for_missing_externals{false};

  void populateExternalsFromMain(
      const MainRenderGraphConfig& config,
      const MainRenderGraphExternalResources& ext);
  void populateCallbacksFromMain(const MainRenderGraphCallbacks& callbacks);
};

struct FirstCustomExternalAccess {
  std::string external_key;
  std::string resource_id;
  std::string node_id;
  std::string port_name;
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphUsage usage{FrameGraphUsage::Sampled};
  FrameGraphAccessKind access{FrameGraphAccessKind::Read};
  FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
  bool concurrent_queues{false};
};

struct RenderGraphCompileOutput {
  bool ok{false};
  FrameGraphCompileResult compile_result{};
  MainRenderGraphHandles main_handles{};
  std::unordered_map<std::string, FrameGraphHandle> resource_handles;
  std::unordered_map<std::string, FrameGraphPassHandle> pass_handles;
  std::unordered_map<std::string, uint64_t> prepared_custom_handles;
  /// When non-empty, maps external_key -> initial access info required by the
  /// first live pass if that pass is a custom pass (FrameGraph does not emit
  /// initial Undefined->usage barriers for External resources).
  std::unordered_map<std::string, FirstCustomExternalAccess>
      first_custom_external_accesses;
  /// Legacy usage-only view kept in sync with first_custom_external_accesses.
  std::unordered_map<std::string, FrameGraphUsage>
      first_custom_external_usages;
  std::vector<RenderGraphDiagnostic> diagnostics;
};

struct RenderGraphNodeBuildContext {
  GraphBuilder* builder{nullptr};
  const RenderGraphNodeEntry* node{nullptr};
  const FrameGraphNodeDescriptor* descriptor{nullptr};
  const RenderGraphBuildInputs* inputs{nullptr};
  FrameGraphPassHandle pass_handle{};
};

class BLUNDER_CORE_API RenderGraphCompiler final {
 public:
  static bool packPushConstants(
      const std::vector<RenderGraphPushConstantEntry>& entries,
      std::vector<uint8_t>& out_bytes,
      std::vector<RenderGraphDiagnostic>& out_diagnostics,
      std::string_view node_id = {});

  static RenderGraphCompileOutput buildAndCompile(
      FrameGraph& graph, const RenderGraphAsset& asset,
      const FrameGraphNodeRegistry& registry,
      const RenderGraphBuildInputs& inputs,
      const FrameGraphCompileOptions& compile_options = {});

  /// Rejects unsupported first-use AsyncCompute custom pass accesses against
  /// exclusive external resources using the backing binding metadata in
  /// `inputs.externals` (never trusting asset-side concurrent_queues alone).
  static bool validateFirstCustomExternalAccesses(
      const RenderGraphCompileOutput& output,
      const RenderGraphBuildInputs& inputs, bool dedicated_async_compute,
      std::vector<RenderGraphDiagnostic>& out_diagnostics);
};

}  // namespace Blunder
