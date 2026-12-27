#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "runtime/function/render/frame_graph/frame_graph.h"

namespace Blunder {

class FrameGraphNodeRegistry;

inline constexpr uint32_t k_render_graph_schema_version = 1u;

enum class RenderGraphDiagSeverity : uint8_t {
  Info = 0,
  Warning = 1,
  Error = 2,
};

enum class RenderGraphDiagCode : uint8_t {
  None = 0,
  ParseError,
  FileReadError,
  MissingRequiredField,
  UnsupportedSchemaVersion,
  InvalidEnumValue,
  DuplicateNodeId,
  DuplicateResourceId,
  DuplicatePortName,
  UnknownNodeType,
  UnknownNodeReference,
  UnknownPortReference,
  UnknownResourceReference,
  InvalidEdgeEndpoint,
  InvalidEdgeDirection,
  ConflictingResourceBinding,
  ResourceShapeMismatch,
  ResourceFormatMismatch,
  ResourceUsageMismatch,
  InvalidResourceDescriptor,
  MissingRequiredPort,
  InvalidParameterType,
  ParameterOutOfRange,
  InvalidCustomPassConfig,
  CycleDetected,
  NoSinkPass,
  CompileFailed,
  ShaderCompileError,
  PipelineBindError,
};

struct RenderGraphDiagnostic {
  RenderGraphDiagCode code{RenderGraphDiagCode::None};
  RenderGraphDiagSeverity severity{RenderGraphDiagSeverity::Error};
  std::string node_id;
  std::string port_name;
  std::string resource_id;
  int line{-1};
  int column{-1};
  std::string message;
};

enum class RenderGraphParamType : uint8_t {
  Bool = 0,
  Int,
  UInt,
  Float,
  Vec2,
  Vec3,
  Vec4,
  String,
};

struct BLUNDER_CORE_API RenderGraphParamValue {
  RenderGraphParamType type{RenderGraphParamType::Float};
  bool bool_val{false};
  int64_t int_val{0};
  uint64_t uint_val{0};
  float float_val{0.0f};
  float vec_val[4]{0.0f, 0.0f, 0.0f, 0.0f};
  std::string string_val;

  static RenderGraphParamValue makeBool(bool v) {
    RenderGraphParamValue p{};
    p.type = RenderGraphParamType::Bool;
    p.bool_val = v;
    return p;
  }
  static RenderGraphParamValue makeInt(int64_t v) {
    RenderGraphParamValue p{};
    p.type = RenderGraphParamType::Int;
    p.int_val = v;
    return p;
  }
  static RenderGraphParamValue makeUInt(uint64_t v) {
    RenderGraphParamValue p{};
    p.type = RenderGraphParamType::UInt;
    p.uint_val = v;
    return p;
  }
  static RenderGraphParamValue makeFloat(float v) {
    RenderGraphParamValue p{};
    p.type = RenderGraphParamType::Float;
    p.float_val = v;
    return p;
  }
  static RenderGraphParamValue makeVec2(float x, float y) {
    RenderGraphParamValue p{};
    p.type = RenderGraphParamType::Vec2;
    p.vec_val[0] = x;
    p.vec_val[1] = y;
    return p;
  }
  static RenderGraphParamValue makeVec3(float x, float y, float z) {
    RenderGraphParamValue p{};
    p.type = RenderGraphParamType::Vec3;
    p.vec_val[0] = x;
    p.vec_val[1] = y;
    p.vec_val[2] = z;
    return p;
  }
  static RenderGraphParamValue makeVec4(float x, float y, float z, float w) {
    RenderGraphParamValue p{};
    p.type = RenderGraphParamType::Vec4;
    p.vec_val[0] = x;
    p.vec_val[1] = y;
    p.vec_val[2] = z;
    p.vec_val[3] = w;
    return p;
  }
  static RenderGraphParamValue makeString(std::string v) {
    RenderGraphParamValue p{};
    p.type = RenderGraphParamType::String;
    p.string_val = std::move(v);
    return p;
  }

  bool operator==(const RenderGraphParamValue& rhs) const;
  bool operator!=(const RenderGraphParamValue& rhs) const {
    return !(*this == rhs);
  }
};

enum class RenderGraphSizeMode : uint8_t {
  Fixed = 0,
  Viewport,
  Shadow,
  VrsRate,
  FogGrid,
};

enum class RenderGraphPortDirection : uint8_t {
  Input = 0,
  Output = 1,
};

struct RenderGraphPortDecl {
  std::string name;
  RenderGraphPortDirection direction{RenderGraphPortDirection::Input};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphUsage usage{FrameGraphUsage::Sampled};
  FrameGraphFormat format{FrameGraphFormat::Undefined};
  uint32_t binding{0};
  uint32_t set{0};
  bool required{true};
  std::string in_place_source_port;

  bool operator==(const RenderGraphPortDecl& rhs) const = default;
};

struct RenderGraphPushConstantEntry {
  std::string name;
  RenderGraphParamValue value{};

  bool operator==(const RenderGraphPushConstantEntry& rhs) const = default;
};

struct RenderGraphResourceEntry {
  std::string id;
  std::string name;
  std::string external_key;
  FrameGraphResourceKind kind{FrameGraphResourceKind::Transient};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphFormat format{FrameGraphFormat::Undefined};
  RenderGraphSizeMode size_mode{RenderGraphSizeMode::Viewport};
  float size_scale[2]{1.0f, 1.0f};
  uint32_t width{0};
  uint32_t height{0};
  uint32_t depth{1};
  uint32_t mip_count{1};
  uint32_t array_layers{1};
  uint32_t sample_count{1};
  uint64_t byte_size{0};
  uint32_t buffer_stride{0};
  uint32_t usage_flags{0};
  bool concurrent_queues{false};

  bool operator==(const RenderGraphResourceEntry& rhs) const = default;
};

struct BLUNDER_CORE_API RenderGraphNodeEntry {
  std::string id;
  std::string type;
  std::string label;
  bool enabled{true};
  FrameGraphQueueKind queue{FrameGraphQueueKind::Graphics};
  bool has_explicit_queue{false};
  bool sink{false};
  bool has_explicit_sink{false};
  bool has_allow_parallel_override{false};
  bool allow_parallel_record{true};
  float editor_pos[2]{0.0f, 0.0f};
  std::vector<RenderGraphPortDecl> ports;
  std::vector<std::pair<std::string, RenderGraphParamValue>> parameters;
  std::vector<RenderGraphPushConstantEntry> push_constants;

  const RenderGraphParamValue* findParam(std::string_view key) const;
  bool operator==(const RenderGraphNodeEntry& rhs) const = default;
};

struct RenderGraphEdgeEntry {
  std::string id;
  std::string from_node;
  std::string from_port;
  std::string from_resource;
  std::string to_node;
  std::string to_port;
  std::string to_resource;
  std::string resource;

  bool operator==(const RenderGraphEdgeEntry& rhs) const = default;
};

struct BLUNDER_CORE_API RenderGraphAsset {
  uint32_t schema_version{k_render_graph_schema_version};
  std::string name;
  std::vector<std::pair<std::string, std::string>> metadata;
  std::vector<RenderGraphResourceEntry> externals;
  std::vector<RenderGraphResourceEntry> transients;
  std::vector<RenderGraphNodeEntry> nodes;
  std::vector<RenderGraphEdgeEntry> edges;

  const RenderGraphResourceEntry* findResource(std::string_view id) const;
  const RenderGraphNodeEntry* findNode(std::string_view id) const;
  bool operator==(const RenderGraphAsset& rhs) const = default;
};

BLUNDER_CORE_API const char* renderGraphDiagCodeName(RenderGraphDiagCode code);
BLUNDER_CORE_API const char* renderGraphDiagSeverityName(RenderGraphDiagSeverity severity);
BLUNDER_CORE_API const char* renderGraphParamTypeName(RenderGraphParamType type);
BLUNDER_CORE_API const char* renderGraphSizeModeName(RenderGraphSizeMode mode);
BLUNDER_CORE_API const char* renderGraphPortDirectionName(RenderGraphPortDirection direction);

BLUNDER_CORE_API bool parseFrameGraphFormat(std::string_view text, FrameGraphFormat& out);
BLUNDER_CORE_API bool parseFrameGraphUsage(std::string_view text, FrameGraphUsage& out);
BLUNDER_CORE_API bool parseFrameGraphResourceShape(std::string_view text,
                                  FrameGraphResourceShape& out);
BLUNDER_CORE_API bool parseFrameGraphQueueKind(std::string_view text, FrameGraphQueueKind& out);
BLUNDER_CORE_API bool parseRenderGraphSizeMode(std::string_view text, RenderGraphSizeMode& out);
BLUNDER_CORE_API bool parseRenderGraphPortDirection(std::string_view text,
                                   RenderGraphPortDirection& out);
BLUNDER_CORE_API bool parseRenderGraphParamType(std::string_view text,
                               RenderGraphParamType& out);

BLUNDER_CORE_API bool parseRenderGraphAsset(std::string_view text, RenderGraphAsset& out_asset,
                           std::vector<RenderGraphDiagnostic>& out_diagnostics);
BLUNDER_CORE_API std::string serializeRenderGraphYaml(const RenderGraphAsset& asset);
BLUNDER_CORE_API std::string serializeRenderGraphJson(const RenderGraphAsset& asset);

BLUNDER_CORE_API bool validateRenderGraphAsset(
    const RenderGraphAsset& asset, const FrameGraphNodeRegistry& registry,
    std::vector<RenderGraphDiagnostic>& out_diagnostics);

BLUNDER_CORE_API bool hasRenderGraphErrors(
    const std::vector<RenderGraphDiagnostic>& diagnostics);

BLUNDER_CORE_API bool isRenderGraphUsageCompatibleWithShape(FrameGraphResourceShape shape,
                                           FrameGraphUsage usage);
BLUNDER_CORE_API bool isRenderGraphUsageComputeLegal(FrameGraphUsage usage);

}  // namespace Blunder
