#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/function/render/frame_graph/main_render_graph_builder.h"
#include "runtime/function/render/frame_graph/render_graph_asset.h"

namespace Blunder {

struct RenderGraphNodeBuildContext;

struct FrameGraphPortDescriptor {
  std::string name;
  RenderGraphPortDirection direction{RenderGraphPortDirection::Input};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphUsage usage{FrameGraphUsage::Sampled};
  bool required{true};
  std::vector<FrameGraphFormat> allowed_formats;
  std::string in_place_source_port;
  uint32_t default_binding{0};
  uint32_t default_set{0};
};

struct FrameGraphParamSchema {
  std::string name;
  RenderGraphParamType type{RenderGraphParamType::Float};
  RenderGraphParamValue default_value{};
  bool required{false};
  bool has_min{false};
  double min_value{0.0};
  bool has_max{false};
  double max_value{0.0};
  std::vector<std::string> enum_values;
  std::string description;
};

using FrameGraphNodeBuildFn = std::function<bool(
    RenderGraphNodeBuildContext&, std::vector<RenderGraphDiagnostic>&)>;

struct FrameGraphNodeDescriptor {
  std::string type_id;
  std::string display_name;
  std::string category;
  std::string description;
  FrameGraphQueueKind default_queue{FrameGraphQueueKind::Graphics};
  bool allow_async_compute{false};
  bool default_allow_parallel_record{true};
  bool default_sink{false};
  bool allows_custom_ports{false};
  std::vector<FrameGraphPortDescriptor> ports;
  std::vector<FrameGraphParamSchema> parameters;
  FrameGraphNodeBuildFn build_fn;
};

class BLUNDER_CORE_API FrameGraphNodeRegistry final {
 public:
  static FrameGraphNodeRegistry createDefault();

  bool registerNode(FrameGraphNodeDescriptor descriptor);
  bool unregisterNode(std::string_view type_id);
  const FrameGraphNodeDescriptor* find(std::string_view type_id) const;
  bool contains(std::string_view type_id) const;
  std::vector<const FrameGraphNodeDescriptor*> listDescriptors() const;
  std::vector<const FrameGraphNodeDescriptor*> listByCategory(
      std::string_view category) const;
  size_t size() const { return m_descriptors.size(); }

 private:
  std::vector<FrameGraphNodeDescriptor> m_descriptors;
};

/// Generates a canonical .rendergraph asset matching MainRenderGraphBuilder
/// for the given config. Assumes all referenced external resources are wired.
BLUNDER_CORE_API RenderGraphAsset buildDefaultMainRenderGraphAsset(
    const MainRenderGraphConfig& config);

}  // namespace Blunder
