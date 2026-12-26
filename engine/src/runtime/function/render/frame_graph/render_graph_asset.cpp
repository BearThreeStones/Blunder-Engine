#include "runtime/function/render/frame_graph/render_graph_asset.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph core must remain device-free and must not include vulkan.h"
#endif

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <queue>
#include <unordered_map>
#include <unordered_set>

#include "runtime/function/render/frame_graph/frame_graph_node_registry.h"

namespace Blunder {
namespace {

void addDiag(std::vector<RenderGraphDiagnostic>& diags,
             RenderGraphDiagCode code, RenderGraphDiagSeverity severity,
             std::string message, std::string node_id = {},
             std::string port_name = {}, std::string resource_id = {},
             int line = -1, int column = -1) {
  RenderGraphDiagnostic d{};
  d.code = code;
  d.severity = severity;
  d.node_id = std::move(node_id);
  d.port_name = std::move(port_name);
  d.resource_id = std::move(resource_id);
  d.line = line;
  d.column = column;
  d.message = std::move(message);
  diags.push_back(std::move(d));
}

void addMarkDiag(std::vector<RenderGraphDiagnostic>& diags,
                 RenderGraphDiagCode code, const YAML::Node& node,
                 std::string message, std::string node_id = {},
                 std::string port_name = {}, std::string resource_id = {}) {
  const YAML::Mark mark = node.Mark();
  const int line = mark.is_null() ? -1 : (mark.line + 1);
  const int col = mark.is_null() ? -1 : (mark.column + 1);
  addDiag(diags, code, RenderGraphDiagSeverity::Error, std::move(message),
          std::move(node_id), std::move(port_name), std::move(resource_id),
          line, col);
}

bool tryParseInt64Strict(std::string_view s, int64_t& out) {
  if (s.empty()) return false;
  if (s[0] == '+' || s[0] == ' ' || s[0] == '\t' || s[0] == '\r' ||
      s[0] == '\n') {
    return false;
  }
  int64_t v = 0;
  const char* begin = s.data();
  const char* end = s.data() + s.size();
  const auto res = std::from_chars(begin, end, v, 10);
  if (res.ec != std::errc{} || res.ptr != end) {
    return false;
  }
  out = v;
  return true;
}

bool tryParseUInt64Strict(std::string_view s, uint64_t& out) {
  if (s.empty()) return false;
  if (s[0] == '-' || s[0] == '+' || s[0] == ' ' || s[0] == '\t' ||
      s[0] == '\r' || s[0] == '\n') {
    return false;
  }
  uint64_t v = 0;
  const char* begin = s.data();
  const char* end = s.data() + s.size();
  const auto res = std::from_chars(begin, end, v, 10);
  if (res.ec != std::errc{} || res.ptr != end) {
    return false;
  }
  out = v;
  return true;
}

bool tryParseDoubleStrict(std::string_view s, double& out) {
  if (s.empty()) return false;
  if (s[0] == '+' || s[0] == ' ' || s[0] == '\t' || s[0] == '\r' ||
      s[0] == '\n') {
    return false;
  }
  // Reject hex floats (0x...) and inf/nan spellings.
  const std::string_view body =
      (!s.empty() && s[0] == '-') ? s.substr(1) : s;
  if (body.empty()) return false;
  if (body.size() >= 2 && body[0] == '0' &&
      (body[1] == 'x' || body[1] == 'X')) {
    return false;
  }
  if (!((body[0] >= '0' && body[0] <= '9') || body[0] == '.')) {
    return false;
  }
  double v = 0.0;
  std::string tmp(s);
  char* end = nullptr;
  errno = 0;
  v = std::strtod(tmp.c_str(), &end);
  if (errno == ERANGE || end != tmp.c_str() + tmp.size() || !std::isfinite(v)) {
    return false;
  }
  out = v;
  return true;
}

bool tryParseFloatStrict(std::string_view s, float& out) {
  double d = 0.0;
  if (!tryParseDoubleStrict(s, d)) return false;
  if (std::abs(d) > static_cast<double>(std::numeric_limits<float>::max())) {
    return false;
  }
  const float f = static_cast<float>(d);
  if (!std::isfinite(f)) return false;
  out = f;
  return true;
}

std::string formatFloatCanonical(float v) {
  if (!std::isfinite(v)) {
    return "0.0";
  }
  if (v == 0.0f) {
    return "0.0";
  }
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.9g", static_cast<double>(v));
  std::string s(buf);
  if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
      s.find('E') == std::string::npos) {
    s += ".0";
  }
  return s;
}

std::string escapeJsonString(std::string_view input) {
  std::string out;
  out.reserve(input.size() + 2);
  for (unsigned char ch : input) {
    switch (ch) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (ch < 0x20) {
          char buf[16];
          std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(ch));
          out += buf;
        } else {
          out.push_back(static_cast<char>(ch));
        }
        break;
    }
  }
  return out;
}

void appendJsonString(std::string& out, std::string_view s) {
  out.push_back('"');
  out += escapeJsonString(s);
  out.push_back('"');
}

void appendIndent(std::string& out, int level) {
  for (int i = 0; i < level; ++i) {
    out += "  ";
  }
}

bool readOptionalString(const YAML::Node& map, const char* key,
                        std::string& out,
                        std::vector<RenderGraphDiagnostic>& diags,
                        const std::string& node_id = {},
                        const std::string& res_id = {}) {
  const YAML::Node v = map[key];
  if (!v) return false;
  if (!v.IsScalar()) {
    addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
                std::string("Field '") + key + "' must be a string", node_id,
                {}, res_id);
    return false;
  }
  out = v.Scalar();
  return true;
}

bool readOptionalBool(const YAML::Node& map, const char* key, bool& out,
                      std::vector<RenderGraphDiagnostic>& diags,
                      const std::string& node_id = {},
                      const std::string& res_id = {}) {
  const YAML::Node v = map[key];
  if (!v) return false;
  if (!v.IsScalar()) {
    addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
                std::string("Field '") + key + "' must be a boolean", node_id,
                {}, res_id);
    return false;
  }
  const std::string& s = v.Scalar();
  if (s == "true" || s == "True" || s == "TRUE") {
    out = true;
    return true;
  }
  if (s == "false" || s == "False" || s == "FALSE") {
    out = false;
    return true;
  }
  addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
              std::string("Field '") + key + "' must be true or false", node_id,
              {}, res_id);
  return false;
}

bool readOptionalUInt32(const YAML::Node& map, const char* key, uint32_t& out,
                        std::vector<RenderGraphDiagnostic>& diags,
                        const std::string& node_id = {},
                        const std::string& res_id = {}) {
  const YAML::Node v = map[key];
  if (!v) return false;
  if (!v.IsScalar()) {
    addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
                std::string("Field '") + key + "' must be an unsigned integer",
                node_id, {}, res_id);
    return false;
  }
  uint64_t parsed = 0;
  if (!tryParseUInt64Strict(v.Scalar(), parsed) ||
      parsed > std::numeric_limits<uint32_t>::max()) {
    addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
                std::string("Field '") + key + "' must be a uint32", node_id,
                {}, res_id);
    return false;
  }
  out = static_cast<uint32_t>(parsed);
  return true;
}

bool readOptionalUInt64(const YAML::Node& map, const char* key, uint64_t& out,
                        std::vector<RenderGraphDiagnostic>& diags,
                        const std::string& node_id = {},
                        const std::string& res_id = {}) {
  const YAML::Node v = map[key];
  if (!v) return false;
  if (!v.IsScalar()) {
    addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
                std::string("Field '") + key + "' must be an unsigned integer",
                node_id, {}, res_id);
    return false;
  }
  uint64_t parsed = 0;
  if (!tryParseUInt64Strict(v.Scalar(), parsed)) {
    addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
                std::string("Field '") + key + "' must be a uint64", node_id,
                {}, res_id);
    return false;
  }
  out = parsed;
  return true;
}

bool readOptionalFloatArray(const YAML::Node& map, const char* key, float* out,
                            size_t count,
                            std::vector<RenderGraphDiagnostic>& diags,
                            const std::string& node_id = {},
                            const std::string& res_id = {}) {
  const YAML::Node v = map[key];
  if (!v) return false;
  if (!v.IsSequence() || v.size() != count) {
    addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
                std::string("Field '") + key + "' must be a sequence of " +
                    std::to_string(count) + " numbers",
                node_id, {}, res_id);
    return false;
  }
  for (size_t i = 0; i < count; ++i) {
    if (!v[i].IsScalar()) {
      addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v[i],
                  std::string("Element of '") + key + "' must be a number",
                  node_id, {}, res_id);
      return false;
    }
    float f = 0.0f;
    if (!tryParseFloatStrict(v[i].Scalar(), f)) {
      addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v[i],
                  std::string("Element of '") + key + "' is not a valid float",
                  node_id, {}, res_id);
      return false;
    }
    out[i] = f;
  }
  return true;
}

bool parseDynamicParamValue(const YAML::Node& v, RenderGraphParamValue& out,
                            std::vector<RenderGraphDiagnostic>& diags,
                            const std::string& node_id,
                            const std::string& param_name) {
  if (v.IsSequence()) {
    const size_t n = v.size();
    if (n < 2 || n > 4) {
      addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
                  "Parameter '" + param_name +
                      "' sequence must have 2, 3, or 4 numeric elements",
                  node_id, param_name);
      return false;
    }
    float vals[4]{0.0f, 0.0f, 0.0f, 0.0f};
    for (size_t i = 0; i < n; ++i) {
      float f = 0.0f;
      if (!v[i].IsScalar() || !tryParseFloatStrict(v[i].Scalar(), f)) {
        addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v[i],
                    "Parameter '" + param_name +
                        "' vector element must be a number",
                    node_id, param_name);
        return false;
      }
      vals[i] = f;
    }
    if (n == 2) out = RenderGraphParamValue::makeVec2(vals[0], vals[1]);
    if (n == 3)
      out = RenderGraphParamValue::makeVec3(vals[0], vals[1], vals[2]);
    if (n == 4)
      out = RenderGraphParamValue::makeVec4(vals[0], vals[1], vals[2], vals[3]);
    return true;
  }

  if (!v.IsScalar()) {
    addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
                "Parameter '" + param_name +
                    "' must be a scalar or numeric vector",
                node_id, param_name);
    return false;
  }

  const std::string& s = v.Scalar();
  const std::string& tag = v.Tag();
  // Explicitly quoted strings arrive from yaml-cpp with tag "!".
  if (tag == "!") {
    out = RenderGraphParamValue::makeString(s);
    return true;
  }
  if (s == "true" || s == "True" || s == "TRUE") {
    out = RenderGraphParamValue::makeBool(true);
    return true;
  }
  if (s == "false" || s == "False" || s == "FALSE") {
    out = RenderGraphParamValue::makeBool(false);
    return true;
  }
  int64_t iv = 0;
  if (tryParseInt64Strict(s, iv)) {
    out = RenderGraphParamValue::makeInt(iv);
    return true;
  }
  uint64_t uv = 0;
  if (tryParseUInt64Strict(s, uv)) {
    out = RenderGraphParamValue::makeUInt(uv);
    return true;
  }
  float fv = 0.0f;
  if (tryParseFloatStrict(s, fv)) {
    out = RenderGraphParamValue::makeFloat(fv);
    return true;
  }
  out = RenderGraphParamValue::makeString(s);
  return true;
}

bool parseTypedParamValue(const YAML::Node& v, RenderGraphParamType type,
                          RenderGraphParamValue& out,
                          std::vector<RenderGraphDiagnostic>& diags,
                          const std::string& node_id,
                          const std::string& param_name) {
  switch (type) {
    case RenderGraphParamType::Bool: {
      if (!v.IsScalar()) break;
      const std::string& s = v.Scalar();
      if (s == "true" || s == "True" || s == "TRUE") {
        out = RenderGraphParamValue::makeBool(true);
        return true;
      }
      if (s == "false" || s == "False" || s == "FALSE") {
        out = RenderGraphParamValue::makeBool(false);
        return true;
      }
      break;
    }
    case RenderGraphParamType::Int: {
      int64_t iv = 0;
      if (v.IsScalar() && tryParseInt64Strict(v.Scalar(), iv)) {
        out = RenderGraphParamValue::makeInt(iv);
        return true;
      }
      break;
    }
    case RenderGraphParamType::UInt: {
      uint64_t uv = 0;
      if (v.IsScalar() && tryParseUInt64Strict(v.Scalar(), uv)) {
        out = RenderGraphParamValue::makeUInt(uv);
        return true;
      }
      break;
    }
    case RenderGraphParamType::Float: {
      float fv = 0.0f;
      if (v.IsScalar() && tryParseFloatStrict(v.Scalar(), fv)) {
        out = RenderGraphParamValue::makeFloat(fv);
        return true;
      }
      break;
    }
    case RenderGraphParamType::Vec2:
    case RenderGraphParamType::Vec3:
    case RenderGraphParamType::Vec4: {
      const size_t n = (type == RenderGraphParamType::Vec2)
                           ? 2u
                           : ((type == RenderGraphParamType::Vec3) ? 3u : 4u);
      if (!v.IsSequence() || v.size() != n) break;
      float vals[4]{0.0f, 0.0f, 0.0f, 0.0f};
      bool ok = true;
      for (size_t i = 0; i < n; ++i) {
        float fv = 0.0f;
        if (!v[i].IsScalar() || !tryParseFloatStrict(v[i].Scalar(), fv)) {
          ok = false;
          break;
        }
        vals[i] = fv;
      }
      if (!ok) break;
      if (n == 2) out = RenderGraphParamValue::makeVec2(vals[0], vals[1]);
      if (n == 3)
        out = RenderGraphParamValue::makeVec3(vals[0], vals[1], vals[2]);
      if (n == 4)
        out = RenderGraphParamValue::makeVec4(vals[0], vals[1], vals[2],
                                              vals[3]);
      return true;
    }
    case RenderGraphParamType::String: {
      if (v.IsScalar()) {
        out = RenderGraphParamValue::makeString(v.Scalar());
        return true;
      }
      break;
    }
  }
  addMarkDiag(diags, RenderGraphDiagCode::InvalidParameterType, v,
              "Invalid value for '" + param_name + "' of type " +
                  renderGraphParamTypeName(type),
              node_id, param_name);
  return false;
}

void parseResourceEntry(const YAML::Node& item, FrameGraphResourceKind kind,
                        RenderGraphResourceEntry& res,
                        std::vector<RenderGraphDiagnostic>& diags) {
  if (!item.IsMap()) {
    addMarkDiag(diags, RenderGraphDiagCode::InvalidResourceDescriptor, item,
                "Resource entry must be a mapping");
    return;
  }
  res.kind = kind;
  readOptionalString(item, "id", res.id, diags);
  readOptionalString(item, "name", res.name, diags, {}, res.id);
  readOptionalString(item, "external_key", res.external_key, diags, {}, res.id);
  if (kind == FrameGraphResourceKind::External && res.external_key.empty() &&
      !res.name.empty()) {
    res.external_key = res.name;
  }

  std::string s;
  if (readOptionalString(item, "shape", s, diags, {}, res.id)) {
    if (!parseFrameGraphResourceShape(s, res.shape)) {
      addMarkDiag(diags, RenderGraphDiagCode::InvalidEnumValue, item["shape"],
                  "Invalid resource shape '" + s + "'", {}, {}, res.id);
    }
  }
  if (readOptionalString(item, "format", s, diags, {}, res.id)) {
    if (!parseFrameGraphFormat(s, res.format)) {
      addMarkDiag(diags, RenderGraphDiagCode::InvalidEnumValue, item["format"],
                  "Invalid resource format '" + s + "'", {}, {}, res.id);
    }
  }
  if (readOptionalString(item, "size_mode", s, diags, {}, res.id)) {
    if (!parseRenderGraphSizeMode(s, res.size_mode)) {
      addMarkDiag(diags, RenderGraphDiagCode::InvalidEnumValue,
                  item["size_mode"], "Invalid size_mode '" + s + "'", {}, {},
                  res.id);
    }
  }
  readOptionalFloatArray(item, "size_scale", res.size_scale, 2, diags, {},
                         res.id);
  readOptionalUInt32(item, "width", res.width, diags, {}, res.id);
  readOptionalUInt32(item, "height", res.height, diags, {}, res.id);
  readOptionalUInt32(item, "depth", res.depth, diags, {}, res.id);
  readOptionalUInt32(item, "mip_count", res.mip_count, diags, {}, res.id);
  readOptionalUInt32(item, "array_layers", res.array_layers, diags, {}, res.id);
  readOptionalUInt32(item, "sample_count", res.sample_count, diags, {}, res.id);
  readOptionalUInt64(item, "byte_size", res.byte_size, diags, {}, res.id);
  readOptionalUInt32(item, "buffer_stride", res.buffer_stride, diags, {},
                     res.id);
  readOptionalUInt32(item, "usage_flags", res.usage_flags, diags, {}, res.id);
  readOptionalBool(item, "concurrent_queues", res.concurrent_queues, diags, {},
                   res.id);
}

void parsePortDecl(const YAML::Node& item, const std::string& node_id,
                   RenderGraphPortDecl& port,
                   std::vector<RenderGraphDiagnostic>& diags) {
  if (!item.IsMap()) {
    addMarkDiag(diags, RenderGraphDiagCode::InvalidCustomPassConfig, item,
                "Port declaration must be a mapping", node_id);
    return;
  }
  readOptionalString(item, "name", port.name, diags, node_id);
  std::string s;
  if (readOptionalString(item, "direction", s, diags, node_id)) {
    if (!parseRenderGraphPortDirection(s, port.direction)) {
      addMarkDiag(diags, RenderGraphDiagCode::InvalidEnumValue,
                  item["direction"], "Invalid port direction '" + s + "'",
                  node_id, port.name);
    }
  }
  if (readOptionalString(item, "shape", s, diags, node_id)) {
    if (!parseFrameGraphResourceShape(s, port.shape)) {
      addMarkDiag(diags, RenderGraphDiagCode::InvalidEnumValue, item["shape"],
                  "Invalid port shape '" + s + "'", node_id, port.name);
    }
  }
  if (readOptionalString(item, "usage", s, diags, node_id)) {
    if (!parseFrameGraphUsage(s, port.usage)) {
      addMarkDiag(diags, RenderGraphDiagCode::InvalidEnumValue, item["usage"],
                  "Invalid port usage '" + s + "'", node_id, port.name);
    }
  }
  if (readOptionalString(item, "format", s, diags, node_id)) {
    if (!parseFrameGraphFormat(s, port.format)) {
      addMarkDiag(diags, RenderGraphDiagCode::InvalidEnumValue, item["format"],
                  "Invalid port format '" + s + "'", node_id, port.name);
    }
  }
  readOptionalUInt32(item, "binding", port.binding, diags, node_id);
  readOptionalUInt32(item, "set", port.set, diags, node_id);
  readOptionalBool(item, "required", port.required, diags, node_id);
  readOptionalString(item, "in_place_source_port", port.in_place_source_port,
                     diags, node_id);
}

void emitParamValueYaml(YAML::Emitter& out, const RenderGraphParamValue& v) {
  switch (v.type) {
    case RenderGraphParamType::Bool:
      out << v.bool_val;
      break;
    case RenderGraphParamType::Int:
      out << v.int_val;
      break;
    case RenderGraphParamType::UInt:
      out << v.uint_val;
      break;
    case RenderGraphParamType::Float:
      out << formatFloatCanonical(v.float_val);
      break;
    case RenderGraphParamType::Vec2:
      out << YAML::Flow << YAML::BeginSeq << formatFloatCanonical(v.vec_val[0])
          << formatFloatCanonical(v.vec_val[1]) << YAML::EndSeq;
      break;
    case RenderGraphParamType::Vec3:
      out << YAML::Flow << YAML::BeginSeq << formatFloatCanonical(v.vec_val[0])
          << formatFloatCanonical(v.vec_val[1])
          << formatFloatCanonical(v.vec_val[2]) << YAML::EndSeq;
      break;
    case RenderGraphParamType::Vec4:
      out << YAML::Flow << YAML::BeginSeq << formatFloatCanonical(v.vec_val[0])
          << formatFloatCanonical(v.vec_val[1])
          << formatFloatCanonical(v.vec_val[2])
          << formatFloatCanonical(v.vec_val[3]) << YAML::EndSeq;
      break;
    case RenderGraphParamType::String:
      out << YAML::DoubleQuoted << v.string_val;
      break;
  }
}

void emitParamValueJson(std::string& out, const RenderGraphParamValue& v) {
  switch (v.type) {
    case RenderGraphParamType::Bool:
      out += v.bool_val ? "true" : "false";
      break;
    case RenderGraphParamType::Int:
      out += std::to_string(v.int_val);
      break;
    case RenderGraphParamType::UInt:
      out += std::to_string(v.uint_val);
      break;
    case RenderGraphParamType::Float:
      out += formatFloatCanonical(v.float_val);
      break;
    case RenderGraphParamType::Vec2:
      out += "[" + formatFloatCanonical(v.vec_val[0]) + ", " +
             formatFloatCanonical(v.vec_val[1]) + "]";
      break;
    case RenderGraphParamType::Vec3:
      out += "[" + formatFloatCanonical(v.vec_val[0]) + ", " +
             formatFloatCanonical(v.vec_val[1]) + ", " +
             formatFloatCanonical(v.vec_val[2]) + "]";
      break;
    case RenderGraphParamType::Vec4:
      out += "[" + formatFloatCanonical(v.vec_val[0]) + ", " +
             formatFloatCanonical(v.vec_val[1]) + ", " +
             formatFloatCanonical(v.vec_val[2]) + ", " +
             formatFloatCanonical(v.vec_val[3]) + "]";
      break;
    case RenderGraphParamType::String:
      appendJsonString(out, v.string_val);
      break;
  }
}

void emitResourceYaml(YAML::Emitter& out, const RenderGraphResourceEntry& r) {
  out << YAML::BeginMap;
  out << YAML::Key << "id" << YAML::Value << YAML::DoubleQuoted << r.id;
  out << YAML::Key << "name" << YAML::Value << YAML::DoubleQuoted << r.name;
  if (r.kind == FrameGraphResourceKind::External) {
    out << YAML::Key << "external_key" << YAML::Value << YAML::DoubleQuoted
        << r.external_key;
  }
  out << YAML::Key << "shape" << YAML::Value
      << frameGraphResourceShapeName(r.shape);
  out << YAML::Key << "format" << YAML::Value
      << frameGraphFormatName(r.format);
  out << YAML::Key << "size_mode" << YAML::Value
      << renderGraphSizeModeName(r.size_mode);
  out << YAML::Key << "size_scale" << YAML::Value << YAML::Flow
      << YAML::BeginSeq << formatFloatCanonical(r.size_scale[0])
      << formatFloatCanonical(r.size_scale[1]) << YAML::EndSeq;
  out << YAML::Key << "width" << YAML::Value << r.width;
  out << YAML::Key << "height" << YAML::Value << r.height;
  out << YAML::Key << "depth" << YAML::Value << r.depth;
  out << YAML::Key << "mip_count" << YAML::Value << r.mip_count;
  out << YAML::Key << "array_layers" << YAML::Value << r.array_layers;
  out << YAML::Key << "sample_count" << YAML::Value << r.sample_count;
  out << YAML::Key << "byte_size" << YAML::Value << r.byte_size;
  out << YAML::Key << "buffer_stride" << YAML::Value << r.buffer_stride;
  out << YAML::Key << "usage_flags" << YAML::Value << r.usage_flags;
  out << YAML::Key << "concurrent_queues" << YAML::Value << r.concurrent_queues;
  out << YAML::EndMap;
}

void emitResourceJson(std::string& out, const RenderGraphResourceEntry& r,
                      int indent) {
  appendIndent(out, indent);
  out += "{\n";
  appendIndent(out, indent + 1);
  out += "\"id\": ";
  appendJsonString(out, r.id);
  out += ",\n";
  appendIndent(out, indent + 1);
  out += "\"name\": ";
  appendJsonString(out, r.name);
  out += ",\n";
  if (r.kind == FrameGraphResourceKind::External) {
    appendIndent(out, indent + 1);
    out += "\"external_key\": ";
    appendJsonString(out, r.external_key);
    out += ",\n";
  }
  appendIndent(out, indent + 1);
  out += "\"shape\": ";
  appendJsonString(out, frameGraphResourceShapeName(r.shape));
  out += ",\n";
  appendIndent(out, indent + 1);
  out += "\"format\": ";
  appendJsonString(out, frameGraphFormatName(r.format));
  out += ",\n";
  appendIndent(out, indent + 1);
  out += "\"size_mode\": ";
  appendJsonString(out, renderGraphSizeModeName(r.size_mode));
  out += ",\n";
  appendIndent(out, indent + 1);
  out += "\"size_scale\": [" + formatFloatCanonical(r.size_scale[0]) + ", " +
         formatFloatCanonical(r.size_scale[1]) + "],\n";
  appendIndent(out, indent + 1);
  out += "\"width\": " + std::to_string(r.width) + ",\n";
  appendIndent(out, indent + 1);
  out += "\"height\": " + std::to_string(r.height) + ",\n";
  appendIndent(out, indent + 1);
  out += "\"depth\": " + std::to_string(r.depth) + ",\n";
  appendIndent(out, indent + 1);
  out += "\"mip_count\": " + std::to_string(r.mip_count) + ",\n";
  appendIndent(out, indent + 1);
  out += "\"array_layers\": " + std::to_string(r.array_layers) + ",\n";
  appendIndent(out, indent + 1);
  out += "\"sample_count\": " + std::to_string(r.sample_count) + ",\n";
  appendIndent(out, indent + 1);
  out += "\"byte_size\": " + std::to_string(r.byte_size) + ",\n";
  appendIndent(out, indent + 1);
  out += "\"buffer_stride\": " + std::to_string(r.buffer_stride) + ",\n";
  appendIndent(out, indent + 1);
  out += "\"usage_flags\": " + std::to_string(r.usage_flags) + ",\n";
  appendIndent(out, indent + 1);
  out += std::string("\"concurrent_queues\": ") +
         (r.concurrent_queues ? "true" : "false") + "\n";
  appendIndent(out, indent);
  out += "}";
}

size_t pushConstantAlign(RenderGraphParamType type) {
  switch (type) {
    case RenderGraphParamType::Bool:
    case RenderGraphParamType::Int:
    case RenderGraphParamType::UInt:
    case RenderGraphParamType::Float:
      return 4u;
    case RenderGraphParamType::Vec2:
      return 8u;
    case RenderGraphParamType::Vec3:
    case RenderGraphParamType::Vec4:
      return 16u;
    case RenderGraphParamType::String:
      return 1u;
  }
  return 1u;
}

size_t pushConstantByteSize(RenderGraphParamType type) {
  switch (type) {
    case RenderGraphParamType::Bool:
    case RenderGraphParamType::Int:
    case RenderGraphParamType::UInt:
    case RenderGraphParamType::Float:
      return 4u;
    case RenderGraphParamType::Vec2:
      return 8u;
    case RenderGraphParamType::Vec3:
      return 12u;
    case RenderGraphParamType::Vec4:
      return 16u;
    case RenderGraphParamType::String:
      return 0u;
  }
  return 0u;
}

bool isIntegerColorFormat(FrameGraphFormat fmt) {
  return fmt == FrameGraphFormat::R8_UINT ||
         fmt == FrameGraphFormat::R16_UINT ||
         fmt == FrameGraphFormat::R32_UINT;
}

bool tryExtractDouble(const RenderGraphParamValue& v, double& out) {
  switch (v.type) {
    case RenderGraphParamType::Int:
      out = static_cast<double>(v.int_val);
      return true;
    case RenderGraphParamType::UInt:
      out = static_cast<double>(v.uint_val);
      return true;
    case RenderGraphParamType::Float:
      out = static_cast<double>(v.float_val);
      return true;
    default:
      return false;
  }
}

bool isParamTypeCompatible(RenderGraphParamType expected,
                           const RenderGraphParamValue& actual) {
  if (actual.type == expected) return true;
  if (expected == RenderGraphParamType::UInt &&
      actual.type == RenderGraphParamType::Int) {
    return actual.int_val >= 0;
  }
  if (expected == RenderGraphParamType::Int &&
      actual.type == RenderGraphParamType::UInt) {
    return actual.uint_val <=
           static_cast<uint64_t>(std::numeric_limits<int64_t>::max());
  }
  if (expected == RenderGraphParamType::Float &&
      (actual.type == RenderGraphParamType::Int ||
       actual.type == RenderGraphParamType::UInt)) {
    return true;
  }
  return false;
}

struct EffectivePort {
  std::string name;
  RenderGraphPortDirection direction{RenderGraphPortDirection::Input};
  FrameGraphResourceShape shape{FrameGraphResourceShape::Texture};
  FrameGraphUsage usage{FrameGraphUsage::Sampled};
  FrameGraphFormat format{FrameGraphFormat::Undefined};
  uint32_t binding{0};
  uint32_t set{0};
  bool required{true};
  std::string in_place_source_port;
};

}  // namespace

bool RenderGraphParamValue::operator==(const RenderGraphParamValue& rhs) const {
  if (type != rhs.type) {
    // YAML 1.2 / JSON have no distinct unsigned integer scalar tag, so a
    // non-negative Int and a UInt with the same value represent the same
    // canonical asset parameter.
    if (type == RenderGraphParamType::Int &&
        rhs.type == RenderGraphParamType::UInt) {
      return int_val >= 0 && static_cast<uint64_t>(int_val) == rhs.uint_val;
    }
    if (type == RenderGraphParamType::UInt &&
        rhs.type == RenderGraphParamType::Int) {
      return rhs.int_val >= 0 &&
             uint_val == static_cast<uint64_t>(rhs.int_val);
    }
    return false;
  }
  switch (type) {
    case RenderGraphParamType::Bool:
      return bool_val == rhs.bool_val;
    case RenderGraphParamType::Int:
      return int_val == rhs.int_val;
    case RenderGraphParamType::UInt:
      return uint_val == rhs.uint_val;
    case RenderGraphParamType::Float:
      return float_val == rhs.float_val;
    case RenderGraphParamType::Vec2:
      return vec_val[0] == rhs.vec_val[0] && vec_val[1] == rhs.vec_val[1];
    case RenderGraphParamType::Vec3:
      return vec_val[0] == rhs.vec_val[0] && vec_val[1] == rhs.vec_val[1] &&
             vec_val[2] == rhs.vec_val[2];
    case RenderGraphParamType::Vec4:
      return vec_val[0] == rhs.vec_val[0] && vec_val[1] == rhs.vec_val[1] &&
             vec_val[2] == rhs.vec_val[2] && vec_val[3] == rhs.vec_val[3];
    case RenderGraphParamType::String:
      return string_val == rhs.string_val;
  }
  return false;
}

const RenderGraphParamValue* RenderGraphNodeEntry::findParam(
    std::string_view key) const {
  for (const auto& kv : parameters) {
    if (kv.first == key) {
      return &kv.second;
    }
  }
  return nullptr;
}

const RenderGraphResourceEntry* RenderGraphAsset::findResource(
    std::string_view id) const {
  for (const auto& r : externals) {
    if (r.id == id) return &r;
  }
  for (const auto& r : transients) {
    if (r.id == id) return &r;
  }
  return nullptr;
}

const RenderGraphNodeEntry* RenderGraphAsset::findNode(
    std::string_view id) const {
  for (const auto& n : nodes) {
    if (n.id == id) return &n;
  }
  return nullptr;
}

const char* renderGraphDiagCodeName(RenderGraphDiagCode code) {
  switch (code) {
    case RenderGraphDiagCode::None:
      return "None";
    case RenderGraphDiagCode::ParseError:
      return "ParseError";
    case RenderGraphDiagCode::FileReadError:
      return "FileReadError";
    case RenderGraphDiagCode::MissingRequiredField:
      return "MissingRequiredField";
    case RenderGraphDiagCode::UnsupportedSchemaVersion:
      return "UnsupportedSchemaVersion";
    case RenderGraphDiagCode::InvalidEnumValue:
      return "InvalidEnumValue";
    case RenderGraphDiagCode::DuplicateNodeId:
      return "DuplicateNodeId";
    case RenderGraphDiagCode::DuplicateResourceId:
      return "DuplicateResourceId";
    case RenderGraphDiagCode::DuplicatePortName:
      return "DuplicatePortName";
    case RenderGraphDiagCode::UnknownNodeType:
      return "UnknownNodeType";
    case RenderGraphDiagCode::UnknownNodeReference:
      return "UnknownNodeReference";
    case RenderGraphDiagCode::UnknownPortReference:
      return "UnknownPortReference";
    case RenderGraphDiagCode::UnknownResourceReference:
      return "UnknownResourceReference";
    case RenderGraphDiagCode::InvalidEdgeEndpoint:
      return "InvalidEdgeEndpoint";
    case RenderGraphDiagCode::InvalidEdgeDirection:
      return "InvalidEdgeDirection";
    case RenderGraphDiagCode::ConflictingResourceBinding:
      return "ConflictingResourceBinding";
    case RenderGraphDiagCode::ResourceShapeMismatch:
      return "ResourceShapeMismatch";
    case RenderGraphDiagCode::ResourceFormatMismatch:
      return "ResourceFormatMismatch";
    case RenderGraphDiagCode::ResourceUsageMismatch:
      return "ResourceUsageMismatch";
    case RenderGraphDiagCode::InvalidResourceDescriptor:
      return "InvalidResourceDescriptor";
    case RenderGraphDiagCode::MissingRequiredPort:
      return "MissingRequiredPort";
    case RenderGraphDiagCode::InvalidParameterType:
      return "InvalidParameterType";
    case RenderGraphDiagCode::ParameterOutOfRange:
      return "ParameterOutOfRange";
    case RenderGraphDiagCode::InvalidCustomPassConfig:
      return "InvalidCustomPassConfig";
    case RenderGraphDiagCode::CycleDetected:
      return "CycleDetected";
    case RenderGraphDiagCode::NoSinkPass:
      return "NoSinkPass";
    case RenderGraphDiagCode::CompileFailed:
      return "CompileFailed";
    case RenderGraphDiagCode::ShaderCompileError:
      return "ShaderCompileError";
    case RenderGraphDiagCode::PipelineBindError:
      return "PipelineBindError";
  }
  return "Unknown";
}

const char* renderGraphDiagSeverityName(RenderGraphDiagSeverity severity) {
  switch (severity) {
    case RenderGraphDiagSeverity::Info:
      return "Info";
    case RenderGraphDiagSeverity::Warning:
      return "Warning";
    case RenderGraphDiagSeverity::Error:
      return "Error";
  }
  return "Unknown";
}

const char* renderGraphParamTypeName(RenderGraphParamType type) {
  switch (type) {
    case RenderGraphParamType::Bool:
      return "Bool";
    case RenderGraphParamType::Int:
      return "Int";
    case RenderGraphParamType::UInt:
      return "UInt";
    case RenderGraphParamType::Float:
      return "Float";
    case RenderGraphParamType::Vec2:
      return "Vec2";
    case RenderGraphParamType::Vec3:
      return "Vec3";
    case RenderGraphParamType::Vec4:
      return "Vec4";
    case RenderGraphParamType::String:
      return "String";
  }
  return "Unknown";
}

const char* renderGraphSizeModeName(RenderGraphSizeMode mode) {
  switch (mode) {
    case RenderGraphSizeMode::Fixed:
      return "Fixed";
    case RenderGraphSizeMode::Viewport:
      return "Viewport";
    case RenderGraphSizeMode::Shadow:
      return "Shadow";
    case RenderGraphSizeMode::VrsRate:
      return "VrsRate";
    case RenderGraphSizeMode::FogGrid:
      return "FogGrid";
  }
  return "Unknown";
}

const char* renderGraphPortDirectionName(RenderGraphPortDirection direction) {
  switch (direction) {
    case RenderGraphPortDirection::Input:
      return "Input";
    case RenderGraphPortDirection::Output:
      return "Output";
  }
  return "Unknown";
}

bool parseFrameGraphFormat(std::string_view text, FrameGraphFormat& out) {
  if (text == "Undefined") {
    out = FrameGraphFormat::Undefined;
    return true;
  }
  if (text == "R8G8B8A8_UNORM") {
    out = FrameGraphFormat::R8G8B8A8_UNORM;
    return true;
  }
  if (text == "D32_SFLOAT") {
    out = FrameGraphFormat::D32_SFLOAT;
    return true;
  }
  if (text == "R8_UNORM") {
    out = FrameGraphFormat::R8_UNORM;
    return true;
  }
  if (text == "R8_UINT") {
    out = FrameGraphFormat::R8_UINT;
    return true;
  }
  if (text == "R16_SFLOAT") {
    out = FrameGraphFormat::R16_SFLOAT;
    return true;
  }
  if (text == "R32_SFLOAT") {
    out = FrameGraphFormat::R32_SFLOAT;
    return true;
  }
  if (text == "R32_UINT") {
    out = FrameGraphFormat::R32_UINT;
    return true;
  }
  if (text == "R8G8B8A8_SRGB") {
    out = FrameGraphFormat::R8G8B8A8_SRGB;
    return true;
  }
  if (text == "R16G16B16A16_SFLOAT") {
    out = FrameGraphFormat::R16G16B16A16_SFLOAT;
    return true;
  }
  if (text == "D24_UNORM_S8_UINT") {
    out = FrameGraphFormat::D24_UNORM_S8_UINT;
    return true;
  }
  if (text == "R16_UINT") {
    out = FrameGraphFormat::R16_UINT;
    return true;
  }
  return false;
}

bool parseFrameGraphUsage(std::string_view text, FrameGraphUsage& out) {
  if (text == "Sampled") {
    out = FrameGraphUsage::Sampled;
    return true;
  }
  if (text == "ColorAttachment") {
    out = FrameGraphUsage::ColorAttachment;
    return true;
  }
  if (text == "DepthAttachment") {
    out = FrameGraphUsage::DepthAttachment;
    return true;
  }
  if (text == "Storage") {
    out = FrameGraphUsage::Storage;
    return true;
  }
  if (text == "TransferSrc") {
    out = FrameGraphUsage::TransferSrc;
    return true;
  }
  if (text == "TransferDst") {
    out = FrameGraphUsage::TransferDst;
    return true;
  }
  if (text == "IndirectArgs") {
    out = FrameGraphUsage::IndirectArgs;
    return true;
  }
  if (text == "ShadingRate") {
    out = FrameGraphUsage::ShadingRate;
    return true;
  }
  return false;
}

bool parseFrameGraphResourceShape(std::string_view text,
                                  FrameGraphResourceShape& out) {
  if (text == "Texture") {
    out = FrameGraphResourceShape::Texture;
    return true;
  }
  if (text == "Buffer") {
    out = FrameGraphResourceShape::Buffer;
    return true;
  }
  return false;
}

bool parseFrameGraphQueueKind(std::string_view text, FrameGraphQueueKind& out) {
  if (text == "Graphics") {
    out = FrameGraphQueueKind::Graphics;
    return true;
  }
  if (text == "AsyncCompute") {
    out = FrameGraphQueueKind::AsyncCompute;
    return true;
  }
  return false;
}

bool parseRenderGraphSizeMode(std::string_view text, RenderGraphSizeMode& out) {
  if (text == "Fixed") {
    out = RenderGraphSizeMode::Fixed;
    return true;
  }
  if (text == "Viewport") {
    out = RenderGraphSizeMode::Viewport;
    return true;
  }
  if (text == "Shadow") {
    out = RenderGraphSizeMode::Shadow;
    return true;
  }
  if (text == "VrsRate") {
    out = RenderGraphSizeMode::VrsRate;
    return true;
  }
  if (text == "FogGrid") {
    out = RenderGraphSizeMode::FogGrid;
    return true;
  }
  return false;
}

bool parseRenderGraphPortDirection(std::string_view text,
                                   RenderGraphPortDirection& out) {
  if (text == "Input") {
    out = RenderGraphPortDirection::Input;
    return true;
  }
  if (text == "Output") {
    out = RenderGraphPortDirection::Output;
    return true;
  }
  return false;
}

bool parseRenderGraphParamType(std::string_view text,
                               RenderGraphParamType& out) {
  if (text == "Bool") {
    out = RenderGraphParamType::Bool;
    return true;
  }
  if (text == "Int") {
    out = RenderGraphParamType::Int;
    return true;
  }
  if (text == "UInt") {
    out = RenderGraphParamType::UInt;
    return true;
  }
  if (text == "Float") {
    out = RenderGraphParamType::Float;
    return true;
  }
  if (text == "Vec2") {
    out = RenderGraphParamType::Vec2;
    return true;
  }
  if (text == "Vec3") {
    out = RenderGraphParamType::Vec3;
    return true;
  }
  if (text == "Vec4") {
    out = RenderGraphParamType::Vec4;
    return true;
  }
  if (text == "String") {
    out = RenderGraphParamType::String;
    return true;
  }
  return false;
}

bool isRenderGraphUsageCompatibleWithShape(FrameGraphResourceShape shape,
                                           FrameGraphUsage usage) {
  switch (usage) {
    case FrameGraphUsage::IndirectArgs:
      return shape == FrameGraphResourceShape::Buffer;
    case FrameGraphUsage::ColorAttachment:
    case FrameGraphUsage::DepthAttachment:
    case FrameGraphUsage::ShadingRate:
    case FrameGraphUsage::Sampled:
      return shape == FrameGraphResourceShape::Texture;
    case FrameGraphUsage::Storage:
    case FrameGraphUsage::TransferSrc:
    case FrameGraphUsage::TransferDst:
      return true;
  }
  return false;
}

bool isRenderGraphUsageComputeLegal(FrameGraphUsage usage) {
  switch (usage) {
    case FrameGraphUsage::Sampled:
    case FrameGraphUsage::Storage:
    case FrameGraphUsage::TransferSrc:
    case FrameGraphUsage::TransferDst:
    case FrameGraphUsage::IndirectArgs:
      return true;
    case FrameGraphUsage::ColorAttachment:
    case FrameGraphUsage::DepthAttachment:
    case FrameGraphUsage::ShadingRate:
      return false;
  }
  return false;
}

bool hasRenderGraphErrors(
    const std::vector<RenderGraphDiagnostic>& diagnostics) {
  for (const auto& d : diagnostics) {
    if (d.severity == RenderGraphDiagSeverity::Error) {
      return true;
    }
  }
  return false;
}

bool parseRenderGraphAsset(
    std::string_view text, RenderGraphAsset& out_asset,
    std::vector<RenderGraphDiagnostic>& out_diagnostics) {
  out_asset = {};
  out_asset.schema_version = 0;

  if (text.empty()) {
    addDiag(out_diagnostics, RenderGraphDiagCode::ParseError,
            RenderGraphDiagSeverity::Error, "RenderGraph asset text is empty");
    return false;
  }

  YAML::Node root;
  try {
    root = YAML::Load(std::string(text));
  } catch (const YAML::Exception& ex) {
    const int line = ex.mark.is_null() ? -1 : (ex.mark.line + 1);
    const int col = ex.mark.is_null() ? -1 : (ex.mark.column + 1);
    addDiag(out_diagnostics, RenderGraphDiagCode::ParseError,
            RenderGraphDiagSeverity::Error, ex.msg, {}, {}, {}, line, col);
    return false;
  }

  if (!root || !root.IsMap()) {
    addMarkDiag(out_diagnostics, RenderGraphDiagCode::ParseError, root,
                "RenderGraph root must be a YAML/JSON mapping");
    return false;
  }

  try {
    if (const YAML::Node sv = root["schema_version"]) {
      readOptionalUInt32(root, "schema_version", out_asset.schema_version,
                         out_diagnostics);
    } else {
      addMarkDiag(out_diagnostics, RenderGraphDiagCode::MissingRequiredField,
                  root, "Missing required field 'schema_version'");
    }

    readOptionalString(root, "name", out_asset.name, out_diagnostics);

    if (const YAML::Node meta = root["metadata"]) {
      if (meta.IsNull()) {
        // Treat empty YAML section as empty mapping.
      } else if (!meta.IsMap()) {
        addMarkDiag(out_diagnostics, RenderGraphDiagCode::InvalidParameterType,
                    meta, "'metadata' must be a mapping");
      } else {
        for (const auto& kv : meta) {
          if (!kv.first.IsScalar() || !kv.second.IsScalar()) {
            addMarkDiag(out_diagnostics,
                        RenderGraphDiagCode::InvalidParameterType, kv.second,
                        "'metadata' entries must be string key/value pairs");
            continue;
          }
          out_asset.metadata.emplace_back(kv.first.Scalar(),
                                          kv.second.Scalar());
        }
        std::sort(out_asset.metadata.begin(), out_asset.metadata.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });
      }
    }

    if (const YAML::Node exts = root["externals"]) {
      if (exts.IsNull()) {
        // Treat empty YAML section as empty sequence.
      } else if (!exts.IsSequence()) {
        addMarkDiag(out_diagnostics, RenderGraphDiagCode::InvalidParameterType,
                    exts, "'externals' must be a sequence");
      } else {
        out_asset.externals.reserve(exts.size());
        for (const auto& item : exts) {
          RenderGraphResourceEntry res{};
          parseResourceEntry(item, FrameGraphResourceKind::External, res,
                             out_diagnostics);
          out_asset.externals.push_back(std::move(res));
        }
      }
    }

    if (const YAML::Node trans = root["transients"]) {
      if (trans.IsNull()) {
        // Treat empty YAML section as empty sequence.
      } else if (!trans.IsSequence()) {
        addMarkDiag(out_diagnostics, RenderGraphDiagCode::InvalidParameterType,
                    trans, "'transients' must be a sequence");
      } else {
        out_asset.transients.reserve(trans.size());
        for (const auto& item : trans) {
          RenderGraphResourceEntry res{};
          parseResourceEntry(item, FrameGraphResourceKind::Transient, res,
                             out_diagnostics);
          out_asset.transients.push_back(std::move(res));
        }
      }
    }

    if (const YAML::Node nodes = root["nodes"]) {
      if (nodes.IsNull()) {
        // Treat empty YAML section as empty sequence.
      } else if (!nodes.IsSequence()) {
        addMarkDiag(out_diagnostics, RenderGraphDiagCode::InvalidParameterType,
                    nodes, "'nodes' must be a sequence");
      } else {
        out_asset.nodes.reserve(nodes.size());
        for (const auto& item : nodes) {
          if (!item.IsMap()) {
            addMarkDiag(out_diagnostics,
                        RenderGraphDiagCode::InvalidParameterType, item,
                        "Node entry must be a mapping");
            continue;
          }
          RenderGraphNodeEntry n{};
          readOptionalString(item, "id", n.id, out_diagnostics);
          readOptionalString(item, "type", n.type, out_diagnostics, n.id);
          readOptionalString(item, "label", n.label, out_diagnostics, n.id);
          readOptionalBool(item, "enabled", n.enabled, out_diagnostics, n.id);

          std::string s;
          if (readOptionalString(item, "queue", s, out_diagnostics, n.id)) {
            n.has_explicit_queue = true;
            if (!parseFrameGraphQueueKind(s, n.queue)) {
              addMarkDiag(out_diagnostics,
                          RenderGraphDiagCode::InvalidEnumValue, item["queue"],
                          "Invalid queue kind '" + s + "'", n.id);
            }
          }
          if (item["sink"]) {
            n.has_explicit_sink = true;
            readOptionalBool(item, "sink", n.sink, out_diagnostics, n.id);
          }
          if (item["allow_parallel_record"]) {
            n.has_allow_parallel_override = true;
            readOptionalBool(item, "allow_parallel_record",
                             n.allow_parallel_record, out_diagnostics, n.id);
          }
          readOptionalFloatArray(item, "editor_pos", n.editor_pos, 2,
                                 out_diagnostics, n.id);

          if (const YAML::Node ports = item["ports"]) {
            if (ports.IsNull()) {
              // Empty sequence.
            } else if (!ports.IsSequence()) {
              addMarkDiag(out_diagnostics,
                          RenderGraphDiagCode::InvalidParameterType, ports,
                          "'ports' must be a sequence", n.id);
            } else {
              n.ports.reserve(ports.size());
              for (const auto& p_item : ports) {
                RenderGraphPortDecl p{};
                parsePortDecl(p_item, n.id, p, out_diagnostics);
                n.ports.push_back(std::move(p));
              }
            }
          }

          if (const YAML::Node params = item["parameters"]) {
            if (params.IsNull()) {
              // Empty map.
            } else if (!params.IsMap()) {
              addMarkDiag(out_diagnostics,
                          RenderGraphDiagCode::InvalidParameterType, params,
                          "'parameters' must be a mapping", n.id);
            } else {
              for (const auto& kv : params) {
                if (!kv.first.IsScalar()) {
                  addMarkDiag(out_diagnostics,
                              RenderGraphDiagCode::InvalidParameterType,
                              kv.first, "Parameter name must be a string",
                              n.id);
                  continue;
                }
                const std::string key = kv.first.Scalar();
                RenderGraphParamValue val{};
                if (parseDynamicParamValue(kv.second, val, out_diagnostics,
                                           n.id, key)) {
                  n.parameters.emplace_back(key, std::move(val));
                }
              }
              std::sort(n.parameters.begin(), n.parameters.end(),
                        [](const auto& a, const auto& b) {
                          return a.first < b.first;
                        });
            }
          }

          if (const YAML::Node pcs = item["push_constants"]) {
            if (pcs.IsNull()) {
              // Empty sequence.
            } else if (!pcs.IsSequence()) {
              addMarkDiag(out_diagnostics,
                          RenderGraphDiagCode::InvalidParameterType, pcs,
                          "'push_constants' must be a sequence", n.id);
            } else {
              n.push_constants.reserve(pcs.size());
              for (const auto& pc_item : pcs) {
                if (!pc_item.IsMap()) {
                  addMarkDiag(out_diagnostics,
                              RenderGraphDiagCode::InvalidCustomPassConfig,
                              pc_item, "Push constant entry must be a mapping",
                              n.id);
                  continue;
                }
                RenderGraphPushConstantEntry entry{};
                readOptionalString(pc_item, "name", entry.name, out_diagnostics,
                                   n.id);
                std::string type_str;
                if (!readOptionalString(pc_item, "type", type_str,
                                        out_diagnostics, n.id)) {
                  addMarkDiag(out_diagnostics,
                              RenderGraphDiagCode::MissingRequiredField,
                              pc_item, "Push constant missing 'type'", n.id,
                              entry.name);
                  continue;
                }
                RenderGraphParamType ptype = RenderGraphParamType::Float;
                if (!parseRenderGraphParamType(type_str, ptype)) {
                  addMarkDiag(out_diagnostics,
                              RenderGraphDiagCode::InvalidEnumValue,
                              pc_item["type"],
                              "Invalid push constant type '" + type_str + "'",
                              n.id, entry.name);
                  continue;
                }
                const YAML::Node val_node = pc_item["value"];
                if (!val_node) {
                  addMarkDiag(out_diagnostics,
                              RenderGraphDiagCode::MissingRequiredField,
                              pc_item, "Push constant missing 'value'", n.id,
                              entry.name);
                  continue;
                }
                if (parseTypedParamValue(val_node, ptype, entry.value,
                                         out_diagnostics, n.id, entry.name)) {
                  n.push_constants.push_back(std::move(entry));
                }
              }
            }
          }

          out_asset.nodes.push_back(std::move(n));
        }
      }
    }

    if (const YAML::Node edges = root["edges"]) {
      if (edges.IsNull()) {
        // Empty sequence.
      } else if (!edges.IsSequence()) {
        addMarkDiag(out_diagnostics, RenderGraphDiagCode::InvalidParameterType,
                    edges, "'edges' must be a sequence");
      } else {
        out_asset.edges.reserve(edges.size());
        for (const auto& item : edges) {
          if (!item.IsMap()) {
            addMarkDiag(out_diagnostics,
                        RenderGraphDiagCode::InvalidEdgeEndpoint, item,
                        "Edge entry must be a mapping");
            continue;
          }
          RenderGraphEdgeEntry e{};
          readOptionalString(item, "id", e.id, out_diagnostics);
          readOptionalString(item, "from_node", e.from_node, out_diagnostics);
          readOptionalString(item, "from_port", e.from_port, out_diagnostics);
          readOptionalString(item, "from_resource", e.from_resource,
                             out_diagnostics);
          readOptionalString(item, "to_node", e.to_node, out_diagnostics);
          readOptionalString(item, "to_port", e.to_port, out_diagnostics);
          readOptionalString(item, "to_resource", e.to_resource,
                             out_diagnostics);
          readOptionalString(item, "resource", e.resource, out_diagnostics);
          out_asset.edges.push_back(std::move(e));
        }
      }
    }
  } catch (const YAML::Exception& ex) {
    const int line = ex.mark.is_null() ? -1 : (ex.mark.line + 1);
    const int col = ex.mark.is_null() ? -1 : (ex.mark.column + 1);
    addDiag(out_diagnostics, RenderGraphDiagCode::ParseError,
            RenderGraphDiagSeverity::Error, ex.msg, {}, {}, {}, line, col);
    return false;
  }

  return !hasRenderGraphErrors(out_diagnostics);
}

std::string serializeRenderGraphYaml(const RenderGraphAsset& asset) {
  YAML::Emitter out;
  out << YAML::BeginMap;
  out << YAML::Key << "schema_version" << YAML::Value << asset.schema_version;
  out << YAML::Key << "name" << YAML::Value << YAML::DoubleQuoted << asset.name;

  out << YAML::Key << "metadata" << YAML::Value << YAML::BeginMap;
  auto sorted_meta = asset.metadata;
  std::sort(sorted_meta.begin(), sorted_meta.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
  for (const auto& kv : sorted_meta) {
    out << YAML::Key << YAML::DoubleQuoted << kv.first << YAML::Value
        << YAML::DoubleQuoted << kv.second;
  }
  out << YAML::EndMap;

  out << YAML::Key << "externals" << YAML::Value << YAML::BeginSeq;
  for (const auto& r : asset.externals) {
    emitResourceYaml(out, r);
  }
  out << YAML::EndSeq;

  out << YAML::Key << "transients" << YAML::Value << YAML::BeginSeq;
  for (const auto& r : asset.transients) {
    emitResourceYaml(out, r);
  }
  out << YAML::EndSeq;

  out << YAML::Key << "nodes" << YAML::Value << YAML::BeginSeq;
  for (const auto& n : asset.nodes) {
    out << YAML::BeginMap;
    out << YAML::Key << "id" << YAML::Value << YAML::DoubleQuoted << n.id;
    out << YAML::Key << "type" << YAML::Value << YAML::DoubleQuoted << n.type;
    out << YAML::Key << "label" << YAML::Value << YAML::DoubleQuoted << n.label;
    out << YAML::Key << "enabled" << YAML::Value << n.enabled;
    if (n.has_explicit_queue) {
      out << YAML::Key << "queue" << YAML::Value
          << frameGraphQueueKindName(n.queue);
    }
    if (n.has_explicit_sink) {
      out << YAML::Key << "sink" << YAML::Value << n.sink;
    }
    if (n.has_allow_parallel_override) {
      out << YAML::Key << "allow_parallel_record" << YAML::Value
          << n.allow_parallel_record;
    }
    out << YAML::Key << "editor_pos" << YAML::Value << YAML::Flow
        << YAML::BeginSeq << formatFloatCanonical(n.editor_pos[0])
        << formatFloatCanonical(n.editor_pos[1]) << YAML::EndSeq;

    if (!n.ports.empty()) {
      out << YAML::Key << "ports" << YAML::Value << YAML::BeginSeq;
      for (const auto& p : n.ports) {
        out << YAML::BeginMap;
        out << YAML::Key << "name" << YAML::Value << YAML::DoubleQuoted
            << p.name;
        out << YAML::Key << "direction" << YAML::Value
            << renderGraphPortDirectionName(p.direction);
        out << YAML::Key << "shape" << YAML::Value
            << frameGraphResourceShapeName(p.shape);
        out << YAML::Key << "usage" << YAML::Value
            << frameGraphUsageName(p.usage);
        out << YAML::Key << "format" << YAML::Value
            << frameGraphFormatName(p.format);
        out << YAML::Key << "binding" << YAML::Value << p.binding;
        out << YAML::Key << "set" << YAML::Value << p.set;
        out << YAML::Key << "required" << YAML::Value << p.required;
        if (!p.in_place_source_port.empty()) {
          out << YAML::Key << "in_place_source_port" << YAML::Value
              << YAML::DoubleQuoted << p.in_place_source_port;
        }
        out << YAML::EndMap;
      }
      out << YAML::EndSeq;
    }

    out << YAML::Key << "parameters" << YAML::Value << YAML::BeginMap;
    auto sorted_params = n.parameters;
    std::sort(sorted_params.begin(), sorted_params.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& kv : sorted_params) {
      out << YAML::Key << kv.first << YAML::Value;
      emitParamValueYaml(out, kv.second);
    }
    out << YAML::EndMap;

    if (!n.push_constants.empty()) {
      out << YAML::Key << "push_constants" << YAML::Value << YAML::BeginSeq;
      for (const auto& pc : n.push_constants) {
        out << YAML::BeginMap;
        out << YAML::Key << "name" << YAML::Value << YAML::DoubleQuoted
            << pc.name;
        out << YAML::Key << "type" << YAML::Value
            << renderGraphParamTypeName(pc.value.type);
        out << YAML::Key << "value" << YAML::Value;
        emitParamValueYaml(out, pc.value);
        out << YAML::EndMap;
      }
      out << YAML::EndSeq;
    }

    out << YAML::EndMap;
  }
  out << YAML::EndSeq;

  out << YAML::Key << "edges" << YAML::Value << YAML::BeginSeq;
  for (const auto& e : asset.edges) {
    out << YAML::BeginMap;
    if (!e.id.empty()) {
      out << YAML::Key << "id" << YAML::Value << YAML::DoubleQuoted << e.id;
    }
    if (!e.from_resource.empty()) {
      out << YAML::Key << "from_resource" << YAML::Value << YAML::DoubleQuoted
          << e.from_resource;
    } else {
      out << YAML::Key << "from_node" << YAML::Value << YAML::DoubleQuoted
          << e.from_node;
      out << YAML::Key << "from_port" << YAML::Value << YAML::DoubleQuoted
          << e.from_port;
    }
    if (!e.to_resource.empty()) {
      out << YAML::Key << "to_resource" << YAML::Value << YAML::DoubleQuoted
          << e.to_resource;
    } else {
      out << YAML::Key << "to_node" << YAML::Value << YAML::DoubleQuoted
          << e.to_node;
      out << YAML::Key << "to_port" << YAML::Value << YAML::DoubleQuoted
          << e.to_port;
    }
    if (!e.resource.empty()) {
      out << YAML::Key << "resource" << YAML::Value << YAML::DoubleQuoted
          << e.resource;
    }
    out << YAML::EndMap;
  }
  out << YAML::EndSeq;

  out << YAML::EndMap;
  std::string result(out.c_str(), out.size());
  result.push_back('\n');
  return result;
}

std::string serializeRenderGraphJson(const RenderGraphAsset& asset) {
  std::string out;
  out.reserve(4096);
  out += "{\n";
  out += "  \"schema_version\": " + std::to_string(asset.schema_version) + ",\n";
  out += "  \"name\": ";
  appendJsonString(out, asset.name);
  out += ",\n";

  out += "  \"metadata\": {";
  auto sorted_meta = asset.metadata;
  std::sort(sorted_meta.begin(), sorted_meta.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
  if (!sorted_meta.empty()) {
    out += "\n";
    for (size_t i = 0; i < sorted_meta.size(); ++i) {
      appendIndent(out, 2);
      appendJsonString(out, sorted_meta[i].first);
      out += ": ";
      appendJsonString(out, sorted_meta[i].second);
      out += (i + 1 < sorted_meta.size()) ? ",\n" : "\n";
    }
    out += "  ";
  }
  out += "},\n";

  out += "  \"externals\": [";
  if (!asset.externals.empty()) {
    out += "\n";
    for (size_t i = 0; i < asset.externals.size(); ++i) {
      emitResourceJson(out, asset.externals[i], 2);
      out += (i + 1 < asset.externals.size()) ? ",\n" : "\n";
    }
    out += "  ";
  }
  out += "],\n";

  out += "  \"transients\": [";
  if (!asset.transients.empty()) {
    out += "\n";
    for (size_t i = 0; i < asset.transients.size(); ++i) {
      emitResourceJson(out, asset.transients[i], 2);
      out += (i + 1 < asset.transients.size()) ? ",\n" : "\n";
    }
    out += "  ";
  }
  out += "],\n";

  out += "  \"nodes\": [";
  if (!asset.nodes.empty()) {
    out += "\n";
    for (size_t ni = 0; ni < asset.nodes.size(); ++ni) {
      const auto& n = asset.nodes[ni];
      out += "    {\n";
      out += "      \"id\": ";
      appendJsonString(out, n.id);
      out += ",\n";
      out += "      \"type\": ";
      appendJsonString(out, n.type);
      out += ",\n";
      out += "      \"label\": ";
      appendJsonString(out, n.label);
      out += ",\n";
      out += std::string("      \"enabled\": ") +
             (n.enabled ? "true" : "false") + ",\n";
      if (n.has_explicit_queue) {
        out += "      \"queue\": ";
        appendJsonString(out, frameGraphQueueKindName(n.queue));
        out += ",\n";
      }
      if (n.has_explicit_sink) {
        out += std::string("      \"sink\": ") + (n.sink ? "true" : "false") +
               ",\n";
      }
      if (n.has_allow_parallel_override) {
        out += std::string("      \"allow_parallel_record\": ") +
               (n.allow_parallel_record ? "true" : "false") + ",\n";
      }
      out += "      \"editor_pos\": [" + formatFloatCanonical(n.editor_pos[0]) +
             ", " + formatFloatCanonical(n.editor_pos[1]) + "],\n";

      if (!n.ports.empty()) {
        out += "      \"ports\": [\n";
        for (size_t pi = 0; pi < n.ports.size(); ++pi) {
          const auto& p = n.ports[pi];
          out += "        {\n";
          out += "          \"name\": ";
          appendJsonString(out, p.name);
          out += ",\n";
          out += "          \"direction\": ";
          appendJsonString(out, renderGraphPortDirectionName(p.direction));
          out += ",\n";
          out += "          \"shape\": ";
          appendJsonString(out, frameGraphResourceShapeName(p.shape));
          out += ",\n";
          out += "          \"usage\": ";
          appendJsonString(out, frameGraphUsageName(p.usage));
          out += ",\n";
          out += "          \"format\": ";
          appendJsonString(out, frameGraphFormatName(p.format));
          out += ",\n";
          out += "          \"binding\": " + std::to_string(p.binding) + ",\n";
          out += "          \"set\": " + std::to_string(p.set) + ",\n";
          out += std::string("          \"required\": ") +
                 (p.required ? "true" : "false");
          if (!p.in_place_source_port.empty()) {
            out += ",\n          \"in_place_source_port\": ";
            appendJsonString(out, p.in_place_source_port);
          }
          out += "\n        }";
          out += (pi + 1 < n.ports.size()) ? ",\n" : "\n";
        }
        out += "      ],\n";
      }

      out += "      \"parameters\": {";
      auto sorted_params = n.parameters;
      std::sort(sorted_params.begin(), sorted_params.end(),
                [](const auto& a, const auto& b) { return a.first < b.first; });
      if (!sorted_params.empty()) {
        out += "\n";
        for (size_t pi = 0; pi < sorted_params.size(); ++pi) {
          out += "        ";
          appendJsonString(out, sorted_params[pi].first);
          out += ": ";
          emitParamValueJson(out, sorted_params[pi].second);
          out += (pi + 1 < sorted_params.size()) ? ",\n" : "\n";
        }
        out += "      ";
      }
      out += "}";

      if (!n.push_constants.empty()) {
        out += ",\n      \"push_constants\": [\n";
        for (size_t ci = 0; ci < n.push_constants.size(); ++ci) {
          const auto& pc = n.push_constants[ci];
          out += "        {\"name\": ";
          appendJsonString(out, pc.name);
          out += ", \"type\": ";
          appendJsonString(out, renderGraphParamTypeName(pc.value.type));
          out += ", \"value\": ";
          emitParamValueJson(out, pc.value);
          out += "}";
          out += (ci + 1 < n.push_constants.size()) ? ",\n" : "\n";
        }
        out += "      ]\n";
      } else {
        out += "\n";
      }

      out += "    }";
      out += (ni + 1 < asset.nodes.size()) ? ",\n" : "\n";
    }
    out += "  ";
  }
  out += "],\n";

  out += "  \"edges\": [";
  if (!asset.edges.empty()) {
    out += "\n";
    for (size_t ei = 0; ei < asset.edges.size(); ++ei) {
      const auto& e = asset.edges[ei];
      out += "    {";
      bool first = true;
      auto append_kv = [&](const char* k, const std::string& val) {
        if (!first) out += ", ";
        first = false;
        appendJsonString(out, k);
        out += ": ";
        appendJsonString(out, val);
      };
      if (!e.id.empty()) append_kv("id", e.id);
      if (!e.from_resource.empty()) {
        append_kv("from_resource", e.from_resource);
      } else {
        append_kv("from_node", e.from_node);
        append_kv("from_port", e.from_port);
      }
      if (!e.to_resource.empty()) {
        append_kv("to_resource", e.to_resource);
      } else {
        append_kv("to_node", e.to_node);
        append_kv("to_port", e.to_port);
      }
      if (!e.resource.empty()) append_kv("resource", e.resource);
      out += "}";
      out += (ei + 1 < asset.edges.size()) ? ",\n" : "\n";
    }
    out += "  ";
  }
  out += "]\n}\n";
  return out;
}

bool validateRenderGraphAsset(
    const RenderGraphAsset& asset, const FrameGraphNodeRegistry& registry,
    std::vector<RenderGraphDiagnostic>& out_diagnostics) {
  const size_t initial_diag_count = out_diagnostics.size();

  // 1. Header checks.
  if (asset.schema_version == 0u) {
    addDiag(out_diagnostics, RenderGraphDiagCode::MissingRequiredField,
            RenderGraphDiagSeverity::Error,
            "Missing required field 'schema_version'");
  } else if (asset.schema_version != k_render_graph_schema_version) {
    addDiag(out_diagnostics, RenderGraphDiagCode::UnsupportedSchemaVersion,
            RenderGraphDiagSeverity::Error,
            "Unsupported schema_version " +
                std::to_string(asset.schema_version) + " (expected " +
                std::to_string(k_render_graph_schema_version) + ")");
  }

  if (asset.name.empty()) {
    addDiag(out_diagnostics, RenderGraphDiagCode::MissingRequiredField,
            RenderGraphDiagSeverity::Error, "RenderGraph 'name' is required");
  }

  // 2. Resource table checks.
  std::unordered_map<std::string, const RenderGraphResourceEntry*> resource_map;
  auto validate_resource = [&](const RenderGraphResourceEntry& r) {
    if (r.id.empty()) {
      addDiag(out_diagnostics, RenderGraphDiagCode::MissingRequiredField,
              RenderGraphDiagSeverity::Error, "Resource 'id' is required");
      return;
    }
    if (!resource_map.emplace(r.id, &r).second) {
      addDiag(out_diagnostics, RenderGraphDiagCode::DuplicateResourceId,
              RenderGraphDiagSeverity::Error,
              "Duplicate resource id '" + r.id + "'", {}, {}, r.id);
    }
    if (r.kind == FrameGraphResourceKind::External && r.external_key.empty()) {
      addDiag(out_diagnostics, RenderGraphDiagCode::MissingRequiredField,
              RenderGraphDiagSeverity::Error,
              "External resource '" + r.id + "' requires 'external_key'", {},
              {}, r.id);
    }
    if (r.size_scale[0] <= 0.0f || r.size_scale[1] <= 0.0f ||
        !std::isfinite(r.size_scale[0]) || !std::isfinite(r.size_scale[1])) {
      addDiag(out_diagnostics, RenderGraphDiagCode::InvalidResourceDescriptor,
              RenderGraphDiagSeverity::Error,
              "Resource '" + r.id + "' size_scale must be > 0", {}, {}, r.id);
    }
    if (r.shape == FrameGraphResourceShape::Texture) {
      if (r.format == FrameGraphFormat::Undefined) {
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidResourceDescriptor,
                RenderGraphDiagSeverity::Error,
                "Texture resource '" + r.id + "' must specify a valid format",
                {}, {}, r.id);
      }
      if (r.size_mode == RenderGraphSizeMode::Fixed &&
          (r.width == 0u || r.height == 0u || r.depth == 0u)) {
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidResourceDescriptor,
                RenderGraphDiagSeverity::Error,
                "Fixed texture resource '" + r.id +
                    "' requires width > 0, height > 0, depth >= 1",
                {}, {}, r.id);
      }
      if (r.mip_count == 0u || r.array_layers == 0u || r.sample_count == 0u) {
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidResourceDescriptor,
                RenderGraphDiagSeverity::Error,
                "Texture resource '" + r.id +
                    "' requires mip_count/array_layers/sample_count >= 1",
                {}, {}, r.id);
      }
    } else {
      if (r.size_mode == RenderGraphSizeMode::Fixed && r.byte_size == 0u) {
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidResourceDescriptor,
                RenderGraphDiagSeverity::Error,
                "Fixed buffer resource '" + r.id + "' requires byte_size > 0",
                {}, {}, r.id);
      }
    }
  };
  for (const auto& r : asset.externals) validate_resource(r);
  for (const auto& r : asset.transients) validate_resource(r);

  // 3. Node table & effective port table.
  std::unordered_map<std::string, const RenderGraphNodeEntry*> node_map;
  std::unordered_map<std::string, const FrameGraphNodeDescriptor*> node_desc_map;
  std::unordered_map<std::string, std::unordered_map<std::string, EffectivePort>>
      node_ports_map;

  for (const auto& n : asset.nodes) {
    if (n.id.empty()) {
      addDiag(out_diagnostics, RenderGraphDiagCode::MissingRequiredField,
              RenderGraphDiagSeverity::Error, "Node 'id' is required");
      continue;
    }
    if (!node_map.emplace(n.id, &n).second) {
      addDiag(out_diagnostics, RenderGraphDiagCode::DuplicateNodeId,
              RenderGraphDiagSeverity::Error,
              "Duplicate node id '" + n.id + "'", n.id);
    }
    if (n.type.empty()) {
      addDiag(out_diagnostics, RenderGraphDiagCode::MissingRequiredField,
              RenderGraphDiagSeverity::Error,
              "Node '" + n.id + "' missing required field 'type'", n.id);
      continue;
    }
    const FrameGraphNodeDescriptor* desc = registry.find(n.type);
    if (!desc) {
      addDiag(out_diagnostics, RenderGraphDiagCode::UnknownNodeType,
              RenderGraphDiagSeverity::Error,
              "Unknown node type '" + n.type + "'", n.id);
      continue;
    }
    node_desc_map[n.id] = desc;

    const FrameGraphQueueKind eff_queue =
        n.has_explicit_queue ? n.queue : desc->default_queue;
    if (eff_queue == FrameGraphQueueKind::AsyncCompute &&
        !desc->allow_async_compute) {
      addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
              RenderGraphDiagSeverity::Error,
              "Node '" + n.id + "' of type '" + n.type +
                  "' does not support AsyncCompute queue",
              n.id);
    }

    const bool is_custom_pass =
        (n.type == "CustomComputePass" || n.type == "CustomFullscreenPass");
    if (is_custom_pass && n.has_allow_parallel_override &&
        n.allow_parallel_record) {
      addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
              RenderGraphDiagSeverity::Error,
              "Node '" + n.id + "' of type '" + n.type +
                  "' does not support allow_parallel_record: true",
              n.id);
    }

    bool fs_blend_enable = false;
    if (n.type == "CustomFullscreenPass") {
      if (const RenderGraphParamValue* bv = n.findParam("blend_enable")) {
        if (bv->type == RenderGraphParamType::Bool) {
          fs_blend_enable = bv->bool_val;
        }
      }
    }

    auto& eff_ports = node_ports_map[n.id];
    if (!desc->allows_custom_ports) {
      for (const auto& p : desc->ports) {
        EffectivePort ep{};
        ep.name = p.name;
        ep.direction = p.direction;
        ep.shape = p.shape;
        ep.usage = p.usage;
        ep.format = (p.allowed_formats.size() == 1u)
                        ? p.allowed_formats[0]
                        : FrameGraphFormat::Undefined;
        ep.binding = p.default_binding;
        ep.set = p.default_set;
        ep.required = p.required;
        ep.in_place_source_port = p.in_place_source_port;
        eff_ports[ep.name] = std::move(ep);
      }
      for (const auto& declared : n.ports) {
        if (eff_ports.find(declared.name) == eff_ports.end()) {
          addDiag(out_diagnostics, RenderGraphDiagCode::UnknownPortReference,
                  RenderGraphDiagSeverity::Error,
                  "Node '" + n.id + "' does not allow custom port '" +
                      declared.name + "'",
                  n.id, declared.name);
        }
      }
    } else {
      std::unordered_set<uint64_t> seen_desc_bindings;
      std::unordered_set<uint32_t> seen_color_targets;
      uint32_t color_output_count = 0;

      for (const auto& p : n.ports) {
        if (p.name.empty()) {
          addDiag(out_diagnostics, RenderGraphDiagCode::MissingRequiredField,
                  RenderGraphDiagSeverity::Error,
                  "Custom port on node '" + n.id + "' missing 'name'", n.id);
          continue;
        }
        if (eff_ports.find(p.name) != eff_ports.end()) {
          addDiag(out_diagnostics, RenderGraphDiagCode::DuplicatePortName,
                  RenderGraphDiagSeverity::Error,
                  "Duplicate port name '" + p.name + "' on node '" + n.id + "'",
                  n.id, p.name);
          continue;
        }
        if (!isRenderGraphUsageCompatibleWithShape(p.shape, p.usage)) {
          addDiag(out_diagnostics, RenderGraphDiagCode::ResourceUsageMismatch,
                  RenderGraphDiagSeverity::Error,
                  "Port '" + p.name + "' usage '" +
                      frameGraphUsageName(p.usage) +
                      "' is incompatible with shape '" +
                      frameGraphResourceShapeName(p.shape) + "'",
                  n.id, p.name);
        }
        if (n.type == "CustomComputePass") {
          if (!isRenderGraphUsageComputeLegal(p.usage)) {
            addDiag(out_diagnostics, RenderGraphDiagCode::ResourceUsageMismatch,
                    RenderGraphDiagSeverity::Error,
                    "CustomComputePass port '" + p.name + "' uses non-compute "
                        "usage '" +
                        frameGraphUsageName(p.usage) + "'",
                    n.id, p.name);
          }
          bool is_in_place_input = false;
          if (p.direction == RenderGraphPortDirection::Input) {
            for (const auto& op : n.ports) {
              if (op.direction == RenderGraphPortDirection::Output &&
                  op.in_place_source_port == p.name) {
                is_in_place_input = true;
                break;
              }
            }
          }
          if (!is_in_place_input &&
              (p.usage == FrameGraphUsage::Sampled ||
               p.usage == FrameGraphUsage::Storage)) {
            const uint64_t key =
                (static_cast<uint64_t>(p.set) << 32) | p.binding;
            if (!seen_desc_bindings.insert(key).second) {
              addDiag(out_diagnostics,
                      RenderGraphDiagCode::InvalidCustomPassConfig,
                      RenderGraphDiagSeverity::Error,
                      "Duplicate descriptor binding (set=" +
                          std::to_string(p.set) +
                          ", binding=" + std::to_string(p.binding) + ")",
                      n.id, p.name);
            }
          }
        } else if (n.type == "CustomFullscreenPass") {
          if (p.usage != FrameGraphUsage::ColorAttachment &&
              p.usage != FrameGraphUsage::Sampled &&
              p.usage != FrameGraphUsage::Storage) {
            addDiag(out_diagnostics, RenderGraphDiagCode::ResourceUsageMismatch,
                    RenderGraphDiagSeverity::Error,
                    "CustomFullscreenPass port '" + p.name +
                        "' does not support usage '" +
                        frameGraphUsageName(p.usage) +
                        "' (only ColorAttachment, Sampled, Storage allowed)",
                    n.id, p.name);
          } else if (p.usage == FrameGraphUsage::ColorAttachment) {
            bool is_in_place_input = false;
            if (p.direction == RenderGraphPortDirection::Input) {
              for (const auto& op : n.ports) {
                if (op.direction == RenderGraphPortDirection::Output &&
                    op.in_place_source_port == p.name) {
                  is_in_place_input = true;
                  break;
                }
              }
            }
            if (p.direction != RenderGraphPortDirection::Output &&
                !is_in_place_input) {
              addDiag(out_diagnostics,
                      RenderGraphDiagCode::InvalidCustomPassConfig,
                      RenderGraphDiagSeverity::Error,
                      "CustomFullscreenPass ColorAttachment port '" + p.name +
                          "' must be an Output port",
                      n.id, p.name);
            }
            if (p.shape != FrameGraphResourceShape::Texture ||
                isDepthFormat(p.format)) {
              addDiag(out_diagnostics,
                      RenderGraphDiagCode::ResourceFormatMismatch,
                      RenderGraphDiagSeverity::Error,
                      "CustomFullscreenPass ColorAttachment port '" + p.name +
                          "' must be a non-depth Texture",
                      n.id, p.name);
            }
            if (p.direction == RenderGraphPortDirection::Output) {
              if (fs_blend_enable && isIntegerColorFormat(p.format)) {
                addDiag(out_diagnostics,
                        RenderGraphDiagCode::InvalidCustomPassConfig,
                        RenderGraphDiagSeverity::Error,
                        "CustomFullscreenPass ColorAttachment port '" + p.name +
                            "' cannot enable blending on integer format " +
                            frameGraphFormatName(p.format),
                        n.id, p.name);
              }
              if (!seen_color_targets.insert(p.binding).second) {
                addDiag(out_diagnostics,
                        RenderGraphDiagCode::InvalidCustomPassConfig,
                        RenderGraphDiagSeverity::Error,
                        "Duplicate ColorAttachment target index " +
                            std::to_string(p.binding),
                        n.id, p.name);
              }
              ++color_output_count;
            }
          } else if (p.usage == FrameGraphUsage::Sampled ||
                     p.usage == FrameGraphUsage::Storage) {
            bool is_in_place_input = false;
            if (p.direction == RenderGraphPortDirection::Input &&
                p.usage == FrameGraphUsage::Storage) {
              for (const auto& op : n.ports) {
                if (op.direction == RenderGraphPortDirection::Output &&
                    op.in_place_source_port == p.name) {
                  is_in_place_input = true;
                  break;
                }
              }
            }
            if (!is_in_place_input) {
              const uint64_t key =
                  (static_cast<uint64_t>(p.set) << 32) | p.binding;
              if (!seen_desc_bindings.insert(key).second) {
                addDiag(out_diagnostics,
                        RenderGraphDiagCode::InvalidCustomPassConfig,
                        RenderGraphDiagSeverity::Error,
                        "Duplicate descriptor binding (set=" +
                            std::to_string(p.set) +
                            ", binding=" + std::to_string(p.binding) + ")",
                        n.id, p.name);
              }
            }
          }
        }

        EffectivePort ep{};
        ep.name = p.name;
        ep.direction = p.direction;
        ep.shape = p.shape;
        ep.usage = p.usage;
        ep.format = p.format;
        ep.binding = p.binding;
        ep.set = p.set;
        ep.required = p.required;
        ep.in_place_source_port = p.in_place_source_port;
        eff_ports[ep.name] = std::move(ep);
      }

      // Validate in_place_source_port references on custom ports.
      for (const auto& p : n.ports) {
        if (p.in_place_source_port.empty()) continue;
        if (p.direction != RenderGraphPortDirection::Output) {
          addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
                  RenderGraphDiagSeverity::Error,
                  "in_place_source_port is only valid on Output ports ('" +
                      p.name + "')",
                  n.id, p.name);
          continue;
        }
        if (p.in_place_source_port == p.name) {
          addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
                  RenderGraphDiagSeverity::Error,
                  "Port '" + p.name + "' cannot reference itself as "
                      "in_place_source_port",
                  n.id, p.name);
          continue;
        }
        auto sit = eff_ports.find(p.in_place_source_port);
        if (sit == eff_ports.end()) {
          addDiag(out_diagnostics, RenderGraphDiagCode::UnknownPortReference,
                  RenderGraphDiagSeverity::Error,
                  "Port '" + p.name +
                      "' in_place_source_port references unknown port '" +
                      p.in_place_source_port + "'",
                  n.id, p.name);
          continue;
        }
        const EffectivePort& src_p = sit->second;
        if (src_p.direction != RenderGraphPortDirection::Input) {
          addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
                  RenderGraphDiagSeverity::Error,
                  "Port '" + p.name +
                      "' in_place_source_port must reference an Input port",
                  n.id, p.name);
        }
        if (src_p.shape != p.shape) {
          addDiag(out_diagnostics, RenderGraphDiagCode::ResourceShapeMismatch,
                  RenderGraphDiagSeverity::Error,
                  "Port '" + p.name +
                      "' shape does not match in_place_source_port '" +
                      src_p.name + "'",
                  n.id, p.name);
        }
        if (src_p.usage != p.usage) {
          addDiag(out_diagnostics, RenderGraphDiagCode::ResourceUsageMismatch,
                  RenderGraphDiagSeverity::Error,
                  "Port '" + p.name +
                      "' usage does not match in_place_source_port '" +
                      src_p.name + "'",
                  n.id, p.name);
        }
        if (p.shape == FrameGraphResourceShape::Texture &&
            src_p.format != FrameGraphFormat::Undefined &&
            p.format != FrameGraphFormat::Undefined &&
            src_p.format != p.format) {
          addDiag(out_diagnostics, RenderGraphDiagCode::ResourceFormatMismatch,
                  RenderGraphDiagSeverity::Error,
                  "Port '" + p.name +
                      "' format does not match in_place_source_port '" +
                      src_p.name + "'",
                  n.id, p.name);
        }
      }

      if (n.type == "CustomFullscreenPass") {
        if (color_output_count == 0u) {
          addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
                  RenderGraphDiagSeverity::Error,
                  "CustomFullscreenPass '" + n.id +
                      "' requires at least one Output ColorAttachment port",
                  n.id);
        } else if (color_output_count > 4u) {
          addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
                  RenderGraphDiagSeverity::Error,
                  "CustomFullscreenPass '" + n.id +
                      "' supports at most 4 ColorAttachment output ports",
                  n.id);
        } else {
          for (uint32_t idx = 0; idx < color_output_count; ++idx) {
            if (seen_color_targets.find(idx) == seen_color_targets.end()) {
              addDiag(out_diagnostics,
                      RenderGraphDiagCode::InvalidCustomPassConfig,
                      RenderGraphDiagSeverity::Error,
                      "CustomFullscreenPass '" + n.id +
                          "' ColorAttachment binding indices must be contiguous"
                          " 0.." +
                          std::to_string(color_output_count - 1),
                      n.id);
              break;
            }
          }
        }
      }
    }

    // Parameter schema checks.
    for (const auto& schema : desc->parameters) {
      const RenderGraphParamValue* val = n.findParam(schema.name);
      if (!val) {
        if (schema.required) {
          addDiag(out_diagnostics, RenderGraphDiagCode::MissingRequiredField,
                  RenderGraphDiagSeverity::Error,
                  "Node '" + n.id + "' missing required parameter '" +
                      schema.name + "'",
                  n.id, schema.name);
        }
        continue;
      }
      if (!isParamTypeCompatible(schema.type, *val)) {
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidParameterType,
                RenderGraphDiagSeverity::Error,
                "Parameter '" + schema.name + "' on node '" + n.id +
                    "' expects type " + renderGraphParamTypeName(schema.type) +
                    " but got " + renderGraphParamTypeName(val->type),
                n.id, schema.name);
        continue;
      }
      if (schema.type == RenderGraphParamType::String &&
          val->string_val.empty() && schema.required) {
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
                RenderGraphDiagSeverity::Error,
                "Required string parameter '" + schema.name + "' on node '" +
                    n.id + "' must be non-empty",
                n.id, schema.name);
      }
      if (schema.has_min || schema.has_max) {
        double num = 0.0;
        if (tryExtractDouble(*val, num)) {
          if (schema.has_min && num < schema.min_value) {
            addDiag(out_diagnostics, RenderGraphDiagCode::ParameterOutOfRange,
                    RenderGraphDiagSeverity::Error,
                    "Parameter '" + schema.name + "' value " +
                        std::to_string(num) + " is below min " +
                        std::to_string(schema.min_value),
                    n.id, schema.name);
          }
          if (schema.has_max && num > schema.max_value) {
            addDiag(out_diagnostics, RenderGraphDiagCode::ParameterOutOfRange,
                    RenderGraphDiagSeverity::Error,
                    "Parameter '" + schema.name + "' value " +
                        std::to_string(num) + " exceeds max " +
                        std::to_string(schema.max_value),
                    n.id, schema.name);
          }
        }
      }
      if (!schema.enum_values.empty() &&
          val->type == RenderGraphParamType::String) {
        const auto it = std::find(schema.enum_values.begin(),
                                  schema.enum_values.end(), val->string_val);
        if (it == schema.enum_values.end()) {
          addDiag(out_diagnostics, RenderGraphDiagCode::ParameterOutOfRange,
                  RenderGraphDiagSeverity::Error,
                  "Parameter '" + schema.name + "' has invalid enum value '" +
                      val->string_val + "'",
                  n.id, schema.name);
        }
      }
    }

    // Push constant checks (std430-aligned size).
    size_t pc_bytes = 0;
    for (const auto& pc : n.push_constants) {
      if (pc.value.type == RenderGraphParamType::String) {
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidParameterType,
                RenderGraphDiagSeverity::Error,
                "Push constant '" + pc.name + "' cannot be of type String",
                n.id, pc.name);
        continue;
      }
      const size_t align = pushConstantAlign(pc.value.type);
      pc_bytes = (pc_bytes + align - 1u) & ~(align - 1u);
      pc_bytes += pushConstantByteSize(pc.value.type);
    }
    pc_bytes = (pc_bytes + 3u) & ~size_t{3u};
    if (pc_bytes > 128u) {
      addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
              RenderGraphDiagSeverity::Error,
              "Node '" + n.id + "' push constants size (" +
                  std::to_string(pc_bytes) + " bytes) exceeds 128-byte limit",
              n.id);
    }
  }

  // 4. Edge checks + connectivity tracking for enabled nodes.
  std::unordered_set<std::string> bound_ports;  // "node_id\x1fport_name"
  std::unordered_map<std::string, std::string> port_explicit_resource;
  std::unordered_map<std::string, std::string> input_port_source_sig;
  std::unordered_map<std::string, std::unordered_set<std::string>> adj;
  std::unordered_map<std::string, int> indegree;
  std::unordered_map<std::string, std::unordered_set<std::string>>
      res_writers;  // res_id -> nodes writing via to_resource
  std::unordered_map<std::string, std::unordered_set<std::string>>
      res_readers;  // res_id -> nodes reading via from_resource
  // Union-find parent map to verify every connected port component resolves
  // to a known resource.
  std::unordered_map<std::string, std::string> uf_parent;
  std::unordered_map<std::string, std::string> uf_resource;
  auto uf_find = [&](const std::string& x) -> std::string {
    auto it = uf_parent.find(x);
    if (it == uf_parent.end()) {
      uf_parent[x] = x;
      return x;
    }
    std::string r = x;
    while (uf_parent[r] != r) r = uf_parent[r];
    std::string cur = x;
    while (uf_parent[cur] != r) {
      std::string nxt = uf_parent[cur];
      uf_parent[cur] = r;
      cur = std::move(nxt);
    }
    return r;
  };
  auto uf_union = [&](const std::string& a, const std::string& b) {
    std::string ra = uf_find(a);
    std::string rb = uf_find(b);
    if (ra == rb) return;
    uf_parent[rb] = ra;
    if (uf_resource.find(ra) == uf_resource.end() &&
        uf_resource.find(rb) != uf_resource.end()) {
      uf_resource[ra] = uf_resource[rb];
    }
  };
  auto uf_bind_res = [&](const std::string& a, const std::string& res_id) {
    if (res_id.empty()) return;
    std::string ra = uf_find(a);
    if (uf_resource.find(ra) == uf_resource.end()) {
      uf_resource[ra] = res_id;
    }
  };

  for (const auto& n : asset.nodes) {
    if (n.enabled && !n.id.empty()) {
      indegree[n.id] = 0;
    }
  }

  auto port_key = [](const std::string& nid, const std::string& pname) {
    return nid + "\x1f" + pname;
  };

  // Pre-union in_place_source_port pairs on enabled nodes.
  for (const auto& n : asset.nodes) {
    if (!n.enabled) continue;
    auto pit_map = node_ports_map.find(n.id);
    if (pit_map == node_ports_map.end()) continue;
    for (const auto& [pname, p] : pit_map->second) {
      if (!p.in_place_source_port.empty() &&
          pit_map->second.count(p.in_place_source_port)) {
        uf_union(port_key(n.id, p.in_place_source_port),
                 port_key(n.id, pname));
      }
    }
  }

  auto check_port_resource_compat = [&](const std::string& node_id,
                                        const EffectivePort& port,
                                        const RenderGraphResourceEntry& res) {
    if (port.shape != res.shape) {
      addDiag(out_diagnostics, RenderGraphDiagCode::ResourceShapeMismatch,
              RenderGraphDiagSeverity::Error,
              "Shape mismatch connecting resource '" + res.id + "' (" +
                  frameGraphResourceShapeName(res.shape) + ") to port '" +
                  port.name + "' (" + frameGraphResourceShapeName(port.shape) +
                  ")",
              node_id, port.name, res.id);
    }
    if (!isRenderGraphUsageCompatibleWithShape(res.shape, port.usage)) {
      addDiag(out_diagnostics, RenderGraphDiagCode::ResourceUsageMismatch,
              RenderGraphDiagSeverity::Error,
              "Port '" + port.name + "' usage '" +
                  frameGraphUsageName(port.usage) +
                  "' is incompatible with resource '" + res.id + "' shape '" +
                  frameGraphResourceShapeName(res.shape) + "'",
              node_id, port.name, res.id);
    }
    if (res.shape == FrameGraphResourceShape::Texture) {
      if (port.format != FrameGraphFormat::Undefined &&
          res.format != FrameGraphFormat::Undefined &&
          port.format != res.format) {
        addDiag(out_diagnostics, RenderGraphDiagCode::ResourceFormatMismatch,
                RenderGraphDiagSeverity::Error,
                "Format mismatch between resource '" + res.id + "' (" +
                    frameGraphFormatName(res.format) + ") and port '" +
                    port.name + "' (" + frameGraphFormatName(port.format) + ")",
                node_id, port.name, res.id);
      }
      if (port.usage == FrameGraphUsage::DepthAttachment &&
          res.format != FrameGraphFormat::Undefined &&
          !isDepthFormat(res.format)) {
        addDiag(out_diagnostics, RenderGraphDiagCode::ResourceFormatMismatch,
                RenderGraphDiagSeverity::Error,
                "DepthAttachment port '" + port.name +
                    "' requires a depth format, got " +
                    frameGraphFormatName(res.format),
                node_id, port.name, res.id);
      }
      if (port.usage == FrameGraphUsage::ColorAttachment &&
          res.format != FrameGraphFormat::Undefined &&
          isDepthFormat(res.format)) {
        addDiag(out_diagnostics, RenderGraphDiagCode::ResourceFormatMismatch,
                RenderGraphDiagSeverity::Error,
                "ColorAttachment port '" + port.name +
                    "' cannot bind depth format " +
                    frameGraphFormatName(res.format),
                node_id, port.name, res.id);
      }
      auto nit = node_map.find(node_id);
      if (nit != node_map.end() &&
          nit->second->type == "CustomFullscreenPass" &&
          port.usage == FrameGraphUsage::ColorAttachment) {
        if (res.sample_count > 1u) {
          addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
                  RenderGraphDiagSeverity::Error,
                  "CustomFullscreenPass ColorAttachment '" + port.name +
                      "' does not support MSAA resource '" + res.id +
                      "' (sample_count=" + std::to_string(res.sample_count) +
                      ")",
                  node_id, port.name, res.id);
        }
        const RenderGraphParamValue* bv =
            nit->second->findParam("blend_enable");
        if (bv && bv->type == RenderGraphParamType::Bool && bv->bool_val &&
            isIntegerColorFormat(res.format)) {
          addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
                  RenderGraphDiagSeverity::Error,
                  "CustomFullscreenPass ColorAttachment '" + port.name +
                      "' cannot enable blending on integer resource '" +
                      res.id + "' (" + frameGraphFormatName(res.format) + ")",
                  node_id, port.name, res.id);
        }
      }
    }
  };

  for (const auto& e : asset.edges) {
    const bool has_from_res = !e.from_resource.empty();
    const bool has_from_node = !e.from_node.empty() || !e.from_port.empty();
    const bool has_to_res = !e.to_resource.empty();
    const bool has_to_node = !e.to_node.empty() || !e.to_port.empty();

    if (has_from_res == has_from_node || has_to_res == has_to_node) {
      addDiag(out_diagnostics, RenderGraphDiagCode::InvalidEdgeEndpoint,
              RenderGraphDiagSeverity::Error,
              "Edge must specify exactly one source and one destination "
              "endpoint");
      continue;
    }
    if (has_from_res && has_to_res) {
      addDiag(out_diagnostics, RenderGraphDiagCode::InvalidEdgeEndpoint,
              RenderGraphDiagSeverity::Error,
              "Direct resource-to-resource edge is not allowed", {}, {},
              e.from_resource);
      continue;
    }

    const RenderGraphResourceEntry* explicit_res = nullptr;
    if (!e.resource.empty()) {
      auto rit = resource_map.find(e.resource);
      if (rit == resource_map.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownResourceReference,
                RenderGraphDiagSeverity::Error,
                "Edge references unknown resource '" + e.resource + "'", {}, {},
                e.resource);
      } else {
        explicit_res = rit->second;
      }
    }

    if (has_from_res && has_to_node) {
      auto rit = resource_map.find(e.from_resource);
      if (rit == resource_map.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownResourceReference,
                RenderGraphDiagSeverity::Error,
                "Edge references unknown resource '" + e.from_resource + "'",
                {}, {}, e.from_resource);
      }
      auto nit = node_map.find(e.to_node);
      if (nit == node_map.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownNodeReference,
                RenderGraphDiagSeverity::Error,
                "Edge references unknown destination node '" + e.to_node + "'",
                e.to_node, e.to_port);
        continue;
      }
      auto pit_map = node_ports_map.find(e.to_node);
      if (pit_map == node_ports_map.end()) continue;
      auto pit = pit_map->second.find(e.to_port);
      if (pit == pit_map->second.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownPortReference,
                RenderGraphDiagSeverity::Error,
                "Edge references unknown port '" + e.to_port + "' on node '" +
                    e.to_node + "'",
                e.to_node, e.to_port);
        continue;
      }
      const EffectivePort& to_p = pit->second;
      if (to_p.direction != RenderGraphPortDirection::Input) {
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidEdgeDirection,
                RenderGraphDiagSeverity::Error,
                "Resource-to-node edge must target an Input port (got Output '" +
                    e.to_port + "')",
                e.to_node, e.to_port, e.from_resource);
      }
      if (rit != resource_map.end()) {
        check_port_resource_compat(e.to_node, to_p, *rit->second);
      }
      const std::string pk = port_key(e.to_node, e.to_port);
      if (nit->second->enabled) {
        bound_ports.insert(pk);
        const std::string src_sig = "R:" + e.from_resource;
        auto sit = input_port_source_sig.find(pk);
        if (sit != input_port_source_sig.end() && sit->second != src_sig) {
          addDiag(out_diagnostics,
                  RenderGraphDiagCode::ConflictingResourceBinding,
                  RenderGraphDiagSeverity::Error,
                  "Input port '" + e.to_port + "' on node '" + e.to_node +
                      "' has multiple incoming edges",
                  e.to_node, e.to_port, e.from_resource);
        } else {
          input_port_source_sig[pk] = src_sig;
        }
        if (rit != resource_map.end()) {
          uf_bind_res(pk, e.from_resource);
          res_readers[e.from_resource].insert(e.to_node);
        }
        auto prev = port_explicit_resource.find(pk);
        if (prev != port_explicit_resource.end() &&
            prev->second != e.from_resource) {
          addDiag(out_diagnostics,
                  RenderGraphDiagCode::ConflictingResourceBinding,
                  RenderGraphDiagSeverity::Error,
                  "Port '" + e.to_port + "' on node '" + e.to_node +
                      "' has conflicting resource bindings ('" + prev->second +
                      "' vs '" + e.from_resource + "')",
                  e.to_node, e.to_port, e.from_resource);
        } else {
          port_explicit_resource[pk] = e.from_resource;
        }
      }
    } else if (has_from_node && has_to_res) {
      auto rit = resource_map.find(e.to_resource);
      if (rit == resource_map.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownResourceReference,
                RenderGraphDiagSeverity::Error,
                "Edge references unknown resource '" + e.to_resource + "'", {},
                {}, e.to_resource);
      }
      auto nit = node_map.find(e.from_node);
      if (nit == node_map.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownNodeReference,
                RenderGraphDiagSeverity::Error,
                "Edge references unknown source node '" + e.from_node + "'",
                e.from_node, e.from_port);
        continue;
      }
      auto pit_map = node_ports_map.find(e.from_node);
      if (pit_map == node_ports_map.end()) continue;
      auto pit = pit_map->second.find(e.from_port);
      if (pit == pit_map->second.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownPortReference,
                RenderGraphDiagSeverity::Error,
                "Edge references unknown port '" + e.from_port + "' on node '" +
                    e.from_node + "'",
                e.from_node, e.from_port);
        continue;
      }
      const EffectivePort& from_p = pit->second;
      if (from_p.direction != RenderGraphPortDirection::Output) {
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidEdgeDirection,
                RenderGraphDiagSeverity::Error,
                "Node-to-resource edge must originate from an Output port",
                e.from_node, e.from_port, e.to_resource);
      }
      if (rit != resource_map.end()) {
        check_port_resource_compat(e.from_node, from_p, *rit->second);
      }
      const std::string pk = port_key(e.from_node, e.from_port);
      if (nit->second->enabled) {
        bound_ports.insert(pk);
        if (rit != resource_map.end()) {
          uf_bind_res(pk, e.to_resource);
          res_writers[e.to_resource].insert(e.from_node);
        }
        auto prev = port_explicit_resource.find(pk);
        if (prev != port_explicit_resource.end() &&
            prev->second != e.to_resource) {
          addDiag(out_diagnostics,
                  RenderGraphDiagCode::ConflictingResourceBinding,
                  RenderGraphDiagSeverity::Error,
                  "Port '" + e.from_port + "' on node '" + e.from_node +
                      "' has conflicting resource bindings ('" + prev->second +
                      "' vs '" + e.to_resource + "')",
                  e.from_node, e.from_port, e.to_resource);
        } else {
          port_explicit_resource[pk] = e.to_resource;
        }
      }
    } else {
      // Node-to-node edge.
      auto src_nit = node_map.find(e.from_node);
      auto dst_nit = node_map.find(e.to_node);
      if (src_nit == node_map.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownNodeReference,
                RenderGraphDiagSeverity::Error,
                "Edge references unknown source node '" + e.from_node + "'",
                e.from_node, e.from_port);
      }
      if (dst_nit == node_map.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownNodeReference,
                RenderGraphDiagSeverity::Error,
                "Edge references unknown destination node '" + e.to_node + "'",
                e.to_node, e.to_port);
      }
      if (src_nit == node_map.end() || dst_nit == node_map.end()) continue;

      auto src_pm = node_ports_map.find(e.from_node);
      auto dst_pm = node_ports_map.find(e.to_node);
      if (src_pm == node_ports_map.end() || dst_pm == node_ports_map.end()) {
        continue;
      }
      auto src_pit = src_pm->second.find(e.from_port);
      auto dst_pit = dst_pm->second.find(e.to_port);
      if (src_pit == src_pm->second.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownPortReference,
                RenderGraphDiagSeverity::Error,
                "Unknown source port '" + e.from_port + "' on node '" +
                    e.from_node + "'",
                e.from_node, e.from_port);
      }
      if (dst_pit == dst_pm->second.end()) {
        addDiag(out_diagnostics, RenderGraphDiagCode::UnknownPortReference,
                RenderGraphDiagSeverity::Error,
                "Unknown destination port '" + e.to_port + "' on node '" +
                    e.to_node + "'",
                e.to_node, e.to_port);
      }
      if (src_pit == src_pm->second.end() || dst_pit == dst_pm->second.end()) {
        continue;
      }
      const EffectivePort& sp = src_pit->second;
      const EffectivePort& dp = dst_pit->second;
      if (sp.direction != RenderGraphPortDirection::Output ||
          dp.direction != RenderGraphPortDirection::Input) {
        addDiag(out_diagnostics, RenderGraphDiagCode::InvalidEdgeDirection,
                RenderGraphDiagSeverity::Error,
                "Node-to-node edge must connect Output port to Input port",
                e.from_node, e.from_port);
      }
      if (sp.shape != dp.shape) {
        addDiag(out_diagnostics, RenderGraphDiagCode::ResourceShapeMismatch,
                RenderGraphDiagSeverity::Error,
                "Shape mismatch between '" + e.from_node + "." + e.from_port +
                    "' (" + frameGraphResourceShapeName(sp.shape) + ") and '" +
                    e.to_node + "." + e.to_port + "' (" +
                    frameGraphResourceShapeName(dp.shape) + ")",
                e.to_node, e.to_port);
      }
      if (sp.shape == FrameGraphResourceShape::Texture &&
          sp.format != FrameGraphFormat::Undefined &&
          dp.format != FrameGraphFormat::Undefined && sp.format != dp.format) {
        addDiag(out_diagnostics, RenderGraphDiagCode::ResourceFormatMismatch,
                RenderGraphDiagSeverity::Error,
                "Format mismatch between '" + e.from_node + "." + e.from_port +
                    "' (" + frameGraphFormatName(sp.format) + ") and '" +
                    e.to_node + "." + e.to_port + "' (" +
                    frameGraphFormatName(dp.format) + ")",
                e.to_node, e.to_port);
      }
      if (explicit_res != nullptr) {
        check_port_resource_compat(e.from_node, sp, *explicit_res);
        check_port_resource_compat(e.to_node, dp, *explicit_res);
      }

      if (src_nit->second->enabled && dst_nit->second->enabled) {
        const std::string spk = port_key(e.from_node, e.from_port);
        const std::string dpk = port_key(e.to_node, e.to_port);
        bound_ports.insert(spk);
        bound_ports.insert(dpk);
        uf_union(spk, dpk);
        const std::string src_sig = "N:" + e.from_node + "\x1f" + e.from_port;
        auto sit = input_port_source_sig.find(dpk);
        if (sit != input_port_source_sig.end() && sit->second != src_sig) {
          addDiag(out_diagnostics,
                  RenderGraphDiagCode::ConflictingResourceBinding,
                  RenderGraphDiagSeverity::Error,
                  "Input port '" + e.to_port + "' on node '" + e.to_node +
                      "' has multiple incoming edges",
                  e.to_node, e.to_port, e.resource);
        } else {
          input_port_source_sig[dpk] = src_sig;
        }
        if (explicit_res != nullptr) {
          uf_bind_res(spk, explicit_res->id);
          auto sprev = port_explicit_resource.find(spk);
          if (sprev != port_explicit_resource.end() &&
              sprev->second != explicit_res->id) {
            addDiag(out_diagnostics,
                    RenderGraphDiagCode::ConflictingResourceBinding,
                    RenderGraphDiagSeverity::Error,
                    "Source port '" + e.from_port + "' on node '" +
                        e.from_node + "' has conflicting resource bindings",
                    e.from_node, e.from_port, explicit_res->id);
          } else {
            port_explicit_resource[spk] = explicit_res->id;
          }
          auto dprev = port_explicit_resource.find(dpk);
          if (dprev != port_explicit_resource.end() &&
              dprev->second != explicit_res->id) {
            addDiag(out_diagnostics,
                    RenderGraphDiagCode::ConflictingResourceBinding,
                    RenderGraphDiagSeverity::Error,
                    "Destination port '" + e.to_port + "' on node '" +
                        e.to_node + "' has conflicting resource bindings",
                    e.to_node, e.to_port, explicit_res->id);
          } else {
            port_explicit_resource[dpk] = explicit_res->id;
          }
        }
        if (adj[e.from_node].insert(e.to_node).second) {
          indegree[e.to_node]++;
        }
      }
    }
  }

  // Add resource-mediated writer -> reader ordering edges (excluding self on
  // in-place RMW ports and avoiding false cycles between two RMW nodes).
  for (const auto& [rid, writers] : res_writers) {
    auto rit = res_readers.find(rid);
    if (rit == res_readers.end()) continue;
    const auto& readers = rit->second;
    for (const std::string& w : writers) {
      const bool w_is_rmw = readers.count(w) > 0;
      for (const std::string& rd : readers) {
        if (w == rd) {
          continue;
        }
        const bool r_is_rmw = writers.count(rd) > 0;
        if (w_is_rmw && r_is_rmw) {
          continue;
        }
        if (adj[w].insert(rd).second) {
          indegree[rd]++;
        }
      }
    }
  }

  // Verify every connected component of bound ports resolves to a resource.
  for (const std::string& pk : bound_ports) {
    if (uf_resource.find(uf_find(pk)) == uf_resource.end()) {
      const size_t sep = pk.find('\x1f');
      const std::string nid = sep == std::string::npos ? pk : pk.substr(0, sep);
      const std::string pname =
          sep == std::string::npos ? std::string{} : pk.substr(sep + 1);
      addDiag(out_diagnostics, RenderGraphDiagCode::UnknownResourceReference,
              RenderGraphDiagSeverity::Error,
              "Connected port '" + pname + "' on node '" + nid +
                  "' does not resolve to any declared resource",
              nid, pname);
    }
  }

  // 5. Required port check & sink check across enabled nodes.
  size_t enabled_sink_count = 0;
  for (const auto& n : asset.nodes) {
    if (!n.enabled) continue;
    auto dit = node_desc_map.find(n.id);
    if (dit == node_desc_map.end()) continue;
    const FrameGraphNodeDescriptor* desc = dit->second;
    const bool is_sink = n.has_explicit_sink ? n.sink : desc->default_sink;
    if (is_sink) {
      ++enabled_sink_count;
    }

    auto pit_map = node_ports_map.find(n.id);
    if (pit_map != node_ports_map.end()) {
      for (const auto& [pname, p] : pit_map->second) {
        if (!p.required) continue;
        const bool direct_bound =
            bound_ports.find(port_key(n.id, pname)) != bound_ports.end();
        const bool in_place_bound =
            !p.in_place_source_port.empty() &&
            bound_ports.find(port_key(n.id, p.in_place_source_port)) !=
                bound_ports.end();
        if (!direct_bound && !in_place_bound) {
          addDiag(out_diagnostics, RenderGraphDiagCode::MissingRequiredPort,
                  RenderGraphDiagSeverity::Error,
                  "Enabled node '" + n.id + "' missing required port '" +
                      pname + "'",
                  n.id, pname);
        }
      }
    }
  }

  if (enabled_sink_count == 0u) {
    addDiag(out_diagnostics, RenderGraphDiagCode::NoSinkPass,
            RenderGraphDiagSeverity::Error,
            "RenderGraph has no enabled sink pass");
  }

  // 6. Deterministic Kahn cycle detection on enabled nodes.
  std::vector<std::string> zero_in;
  for (const auto& [nid, deg] : indegree) {
    if (deg == 0) zero_in.push_back(nid);
  }
  std::sort(zero_in.begin(), zero_in.end());
  std::queue<std::string> q;
  for (const auto& nid : zero_in) q.push(nid);

  size_t visited = 0;
  while (!q.empty()) {
    const std::string cur = q.front();
    q.pop();
    ++visited;
    auto it = adj.find(cur);
    if (it == adj.end()) continue;
    std::vector<std::string> nexts(it->second.begin(), it->second.end());
    std::sort(nexts.begin(), nexts.end());
    for (const auto& nxt : nexts) {
      if (--indegree[nxt] == 0) {
        q.push(nxt);
      }
    }
  }
  if (visited < indegree.size()) {
    std::vector<std::string> cycle_nodes;
    for (const auto& [nid, deg] : indegree) {
      if (deg > 0) cycle_nodes.push_back(nid);
    }
    std::sort(cycle_nodes.begin(), cycle_nodes.end());
    std::string msg = "Cycle detected involving nodes: ";
    for (size_t i = 0; i < cycle_nodes.size(); ++i) {
      if (i > 0) msg += ", ";
      msg += cycle_nodes[i];
    }
    addDiag(out_diagnostics, RenderGraphDiagCode::CycleDetected,
            RenderGraphDiagSeverity::Error, std::move(msg),
            cycle_nodes.empty() ? std::string{} : cycle_nodes[0]);
  }

  for (size_t i = initial_diag_count; i < out_diagnostics.size(); ++i) {
    if (out_diagnostics[i].severity == RenderGraphDiagSeverity::Error) {
      return false;
    }
  }
  return true;
}

}  // namespace Blunder
