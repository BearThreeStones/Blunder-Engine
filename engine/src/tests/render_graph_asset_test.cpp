#include "runtime/function/render/frame_graph/frame_graph_node_registry.h"
#include "runtime/function/render/frame_graph/render_graph_asset.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "render_graph_asset_test must remain device-free and must not include vulkan.h"
#endif

#include <algorithm>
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

bool hasDiagCode(const std::vector<Blunder::RenderGraphDiagnostic>& diags,
                 Blunder::RenderGraphDiagCode code) {
  for (const auto& d : diags) {
    if (d.code == code) return true;
  }
  return false;
}

Blunder::RenderGraphAsset makeMinimalCustomGraph() {
  using namespace Blunder;
  RenderGraphAsset a{};
  a.schema_version = k_render_graph_schema_version;
  a.name = "custom_roundtrip";
  a.metadata.emplace_back("author", "test");
  a.metadata.emplace_back("description", "Slice 5a test graph");

  RenderGraphResourceEntry ext_color{};
  ext_color.id = "ext.color";
  ext_color.name = "viewport.color";
  ext_color.external_key = "viewport.color";
  ext_color.kind = FrameGraphResourceKind::External;
  ext_color.shape = FrameGraphResourceShape::Texture;
  ext_color.format = FrameGraphFormat::R8G8B8A8_UNORM;
  ext_color.size_mode = RenderGraphSizeMode::Viewport;
  a.externals.push_back(ext_color);

  RenderGraphResourceEntry tmp_tex{};
  tmp_tex.id = "res.tmp";
  tmp_tex.name = "custom.tmp";
  tmp_tex.kind = FrameGraphResourceKind::Transient;
  tmp_tex.shape = FrameGraphResourceShape::Texture;
  tmp_tex.format = FrameGraphFormat::R16G16B16A16_SFLOAT;
  tmp_tex.size_mode = RenderGraphSizeMode::Viewport;
  tmp_tex.size_scale[0] = 0.5f;
  tmp_tex.size_scale[1] = 0.5f;
  a.transients.push_back(tmp_tex);

  RenderGraphNodeEntry n{};
  n.id = "custom_tint";
  n.type = "CustomFullscreenPass";
  n.label = "Custom Tint";
  n.enabled = true;
  n.has_explicit_queue = true;
  n.queue = FrameGraphQueueKind::Graphics;
  n.has_explicit_sink = true;
  n.sink = true;
  n.editor_pos[0] = 123.5f;
  n.editor_pos[1] = 456.25f;

  RenderGraphPortDecl in_p{};
  in_p.name = "src";
  in_p.direction = RenderGraphPortDirection::Input;
  in_p.shape = FrameGraphResourceShape::Texture;
  in_p.usage = FrameGraphUsage::Sampled;
  in_p.format = FrameGraphFormat::Undefined;
  in_p.binding = 0;
  in_p.set = 0;
  in_p.required = true;
  n.ports.push_back(in_p);

  RenderGraphPortDecl out_p{};
  out_p.name = "dst";
  out_p.direction = RenderGraphPortDirection::Output;
  out_p.shape = FrameGraphResourceShape::Texture;
  out_p.usage = FrameGraphUsage::ColorAttachment;
  out_p.format = FrameGraphFormat::R8G8B8A8_UNORM;
  out_p.binding = 0;
  out_p.set = 0;
  out_p.required = true;
  n.ports.push_back(out_p);

  n.parameters.emplace_back("blend_enable",
                            RenderGraphParamValue::makeBool(false));
  n.parameters.emplace_back(
      "clear_color", RenderGraphParamValue::makeVec4(0.1f, 0.2f, 0.3f, 1.0f));
  n.parameters.emplace_back("fragment_entry",
                            RenderGraphParamValue::makeString("fragmentMain"));
  n.parameters.emplace_back("load_op",
                            RenderGraphParamValue::makeString("Clear"));
  n.parameters.emplace_back("sampler_filter",
                            RenderGraphParamValue::makeString("Linear"));
  n.parameters.emplace_back(
      "shader_path", RenderGraphParamValue::makeString("shaders/tint.slang"));
  n.parameters.emplace_back("vertex_entry",
                            RenderGraphParamValue::makeString("vertexMain"));

  RenderGraphPushConstantEntry pc{};
  pc.name = "tint";
  pc.value = RenderGraphParamValue::makeVec4(1.0f, 0.9f, 0.8f, 1.0f);
  n.push_constants.push_back(pc);
  a.nodes.push_back(n);

  RenderGraphEdgeEntry e1{};
  e1.from_resource = "res.tmp";
  e1.to_node = "custom_tint";
  e1.to_port = "src";
  a.edges.push_back(e1);

  RenderGraphEdgeEntry e2{};
  e2.from_node = "custom_tint";
  e2.from_port = "dst";
  e2.to_resource = "ext.color";
  a.edges.push_back(e2);

  return a;
}

void testRoundTripDeterminism() {
  using namespace Blunder;
  const FrameGraphNodeRegistry reg = FrameGraphNodeRegistry::createDefault();
  const RenderGraphAsset orig = makeMinimalCustomGraph();

  std::vector<RenderGraphDiagnostic> diags;
  expect("original valid", validateRenderGraphAsset(orig, reg, diags));
  expect("original no errors", !hasRenderGraphErrors(diags));

  const std::string yaml1 = serializeRenderGraphYaml(orig);
  RenderGraphAsset parsed1;
  diags.clear();
  expect("parse yaml1", parseRenderGraphAsset(yaml1, parsed1, diags));
  expect("yaml1 no errors", diags.empty());
  expect("yaml orig == parsed1", orig == parsed1);

  const std::string yaml2 = serializeRenderGraphYaml(parsed1);
  expect("yaml deterministic byte-for-byte", yaml1 == yaml2);

  RenderGraphAsset parsed2;
  diags.clear();
  expect("parse yaml2", parseRenderGraphAsset(yaml2, parsed2, diags));
  expect("yaml roundtrip ast equality", parsed1 == parsed2);
  expect("editor_pos preserved",
         parsed1.nodes[0].editor_pos[0] == 123.5f &&
             parsed1.nodes[0].editor_pos[1] == 456.25f);
  expect("yaml roundtrip validates",
         validateRenderGraphAsset(parsed1, reg, diags));

  // JSON export & parse compatibility.
  const std::string json1 = serializeRenderGraphJson(orig);
  RenderGraphAsset parsed_json;
  diags.clear();
  expect("parse json1", parseRenderGraphAsset(json1, parsed_json, diags));
  expect("json1 validates", validateRenderGraphAsset(parsed_json, reg, diags));
  expect("json roundtrip matches yaml",
         serializeRenderGraphJson(parsed_json) == json1);
  expect("json parsed matches yaml parsed", parsed_json == parsed1);
}

void testValidationDiagnostics() {
  using namespace Blunder;
  const FrameGraphNodeRegistry reg = FrameGraphNodeRegistry::createDefault();

  // Malformed YAML.
  {
    RenderGraphAsset a;
    std::vector<RenderGraphDiagnostic> diags;
    expect("malformed yaml fails",
           !parseRenderGraphAsset("schema_version: [1, 2", a, diags));
    expect("malformed yaml ParseError",
           hasDiagCode(diags, RenderGraphDiagCode::ParseError));
  }

  // Non-map root.
  {
    RenderGraphAsset a;
    std::vector<RenderGraphDiagnostic> diags;
    expect("non-map root fails", !parseRenderGraphAsset("- item1\n", a, diags));
    expect("non-map ParseError",
           hasDiagCode(diags, RenderGraphDiagCode::ParseError));
  }

  // Missing schema_version & unsupported schema_version.
  {
    RenderGraphAsset a;
    std::vector<RenderGraphDiagnostic> diags;
    expect("missing schema_version",
           !parseRenderGraphAsset("name: \"x\"\n", a, diags));
    expect("missing schema code",
           hasDiagCode(diags, RenderGraphDiagCode::MissingRequiredField));

    diags.clear();
    a.schema_version = 99;
    a.name = "x";
    expect("unsupported schema fails", !validateRenderGraphAsset(a, reg, diags));
    expect("unsupported schema code",
           hasDiagCode(diags, RenderGraphDiagCode::UnsupportedSchemaVersion));
  }

  // Duplicate IDs & unknown node type & missing sink.
  {
    RenderGraphAsset a = makeMinimalCustomGraph();
    a.externals.push_back(a.externals[0]);
    a.nodes.push_back(a.nodes[0]);
    RenderGraphNodeEntry bad_type{};
    bad_type.id = "bad";
    bad_type.type = "DoesNotExist";
    a.nodes.push_back(bad_type);
    a.nodes[0].sink = false;
    a.nodes[1].sink = false;
    std::vector<RenderGraphDiagnostic> diags;
    expect("dup/unknown/nosink fails", !validateRenderGraphAsset(a, reg, diags));
    expect("DuplicateResourceId",
           hasDiagCode(diags, RenderGraphDiagCode::DuplicateResourceId));
    expect("DuplicateNodeId",
           hasDiagCode(diags, RenderGraphDiagCode::DuplicateNodeId));
    expect("UnknownNodeType",
           hasDiagCode(diags, RenderGraphDiagCode::UnknownNodeType));
    expect("NoSinkPass", hasDiagCode(diags, RenderGraphDiagCode::NoSinkPass));
  }

  // Cycle detection (3-node cycle).
  {
    RenderGraphAsset a{};
    a.schema_version = 1;
    a.name = "cyclic";
    RenderGraphResourceEntry t{};
    t.id = "r0";
    t.name = "r0";
    t.kind = FrameGraphResourceKind::Transient;
    t.shape = FrameGraphResourceShape::Texture;
    t.format = FrameGraphFormat::R8G8B8A8_UNORM;
    a.transients.push_back(t);

    auto make_fs = [&](const char* id, bool sink) {
      RenderGraphNodeEntry n{};
      n.id = id;
      n.type = "CustomFullscreenPass";
      n.has_explicit_sink = true;
      n.sink = sink;
      n.parameters.emplace_back("shader_path",
                                RenderGraphParamValue::makeString("s.slang"));
      RenderGraphPortDecl in_p{"in", RenderGraphPortDirection::Input,
                               FrameGraphResourceShape::Texture,
                               FrameGraphUsage::Sampled,
                               FrameGraphFormat::R8G8B8A8_UNORM, 0, 0, true, ""};
      RenderGraphPortDecl out_p{"out", RenderGraphPortDirection::Output,
                                FrameGraphResourceShape::Texture,
                                FrameGraphUsage::ColorAttachment,
                                FrameGraphFormat::R8G8B8A8_UNORM, 0, 0, true, ""};
      n.ports = {in_p, out_p};
      return n;
    };
    a.nodes = {make_fs("A", false), make_fs("B", false), make_fs("C", true)};
    a.edges = {
        {"", "A", "out", "", "B", "in", "", "r0"},
        {"", "B", "out", "", "C", "in", "", "r0"},
        {"", "C", "out", "", "A", "in", "", "r0"},
    };
    std::vector<RenderGraphDiagnostic> diags;
    expect("cycle fails", !validateRenderGraphAsset(a, reg, diags));
    expect("CycleDetected",
           hasDiagCode(diags, RenderGraphDiagCode::CycleDetected));
  }

  // Resource-mediated cycle (A -> r1 -> B -> r2 -> A).
  {
    RenderGraphAsset a{};
    a.schema_version = 1;
    a.name = "res_cycle";
    auto mk_tex = [](const char* id) {
      RenderGraphResourceEntry t{};
      t.id = id;
      t.name = id;
      t.kind = FrameGraphResourceKind::Transient;
      t.shape = FrameGraphResourceShape::Texture;
      t.format = FrameGraphFormat::R8G8B8A8_UNORM;
      return t;
    };
    a.transients = {mk_tex("r1"), mk_tex("r2")};
    auto make_fs = [&](const char* id, bool sink) {
      RenderGraphNodeEntry n{};
      n.id = id;
      n.type = "CustomFullscreenPass";
      n.has_explicit_sink = true;
      n.sink = sink;
      n.parameters.emplace_back("shader_path",
                                RenderGraphParamValue::makeString("s.slang"));
      RenderGraphPortDecl in_p{"in", RenderGraphPortDirection::Input,
                               FrameGraphResourceShape::Texture,
                               FrameGraphUsage::Sampled,
                               FrameGraphFormat::R8G8B8A8_UNORM, 0, 0, true, ""};
      RenderGraphPortDecl out_p{"out", RenderGraphPortDirection::Output,
                                FrameGraphResourceShape::Texture,
                                FrameGraphUsage::ColorAttachment,
                                FrameGraphFormat::R8G8B8A8_UNORM, 0, 0, true, ""};
      n.ports = {in_p, out_p};
      return n;
    };
    a.nodes = {make_fs("A", false), make_fs("B", true)};
    a.edges = {
        {"", "A", "out", "", "", "", "r1", ""},
        {"", "", "", "r1", "B", "in", "", ""},
        {"", "B", "out", "", "", "", "r2", ""},
        {"", "", "", "r2", "A", "in", "", ""},
    };
    std::vector<RenderGraphDiagnostic> diags;
    expect("resource-mediated cycle fails",
           !validateRenderGraphAsset(a, reg, diags));
    expect("resource-mediated CycleDetected",
           hasDiagCode(diags, RenderGraphDiagCode::CycleDetected));
  }

  // CustomComputePass UInt round-trip + in_place_source_port RMW.
  {
    RenderGraphAsset a{};
    a.schema_version = 1;
    a.name = "cs_rmw";
    RenderGraphResourceEntry buf{};
    buf.id = "ext.buf";
    buf.name = "buf";
    buf.external_key = "buf";
    buf.kind = FrameGraphResourceKind::External;
    buf.shape = FrameGraphResourceShape::Buffer;
    buf.size_mode = RenderGraphSizeMode::Fixed;
    buf.byte_size = 256;
    a.externals.push_back(buf);

    RenderGraphNodeEntry n{};
    n.id = "cs";
    n.type = "CustomComputePass";
    n.has_explicit_sink = true;
    n.sink = true;
    n.parameters.emplace_back("dispatch_x", RenderGraphParamValue::makeUInt(4));
    n.parameters.emplace_back("dispatch_y", RenderGraphParamValue::makeUInt(2));
    n.parameters.emplace_back("dispatch_z", RenderGraphParamValue::makeUInt(1));
    n.parameters.emplace_back("shader_path",
                              RenderGraphParamValue::makeString("rmw.slang"));
    std::sort(n.parameters.begin(), n.parameters.end(),
              [](const auto& x, const auto& y) { return x.first < y.first; });
    n.ports = {
        {"buf_in", RenderGraphPortDirection::Input,
         FrameGraphResourceShape::Buffer, FrameGraphUsage::Storage,
         FrameGraphFormat::Undefined, 0, 0, true, ""},
        {"buf_out", RenderGraphPortDirection::Output,
         FrameGraphResourceShape::Buffer, FrameGraphUsage::Storage,
         FrameGraphFormat::Undefined, 0, 0, true, "buf_in"},
    };
    a.nodes.push_back(n);
    a.edges = {
        {"", "", "", "ext.buf", "cs", "buf_in", "", ""},
    };
    std::vector<RenderGraphDiagnostic> diags;
    expect("cs rmw valid", validateRenderGraphAsset(a, reg, diags));
    const std::string y = serializeRenderGraphYaml(a);
    RenderGraphAsset parsed;
    diags.clear();
    expect("cs rmw parse", parseRenderGraphAsset(y, parsed, diags));
    expect("cs rmw orig == parsed (UInt preserved)", a == parsed);
  }

  // allow_parallel_record: true, Buffer+Sampled, non-contiguous MRT,
  // DepthAttachment, integer blend, MSAA, bad in_place_source_port.
  {
    RenderGraphAsset a = makeMinimalCustomGraph();
    a.nodes[0].has_allow_parallel_override = true;
    a.nodes[0].allow_parallel_record = true;
    a.nodes[0].ports[1].binding = 1;  // non-contiguous (missing 0)
    a.nodes[0].ports.push_back(
        {"d", RenderGraphPortDirection::Output, FrameGraphResourceShape::Texture,
         FrameGraphUsage::DepthAttachment, FrameGraphFormat::D32_SFLOAT, 0, 0,
         false, ""});
    a.nodes[0].ports.push_back(
        {"bad_ip", RenderGraphPortDirection::Output,
         FrameGraphResourceShape::Texture, FrameGraphUsage::ColorAttachment,
         FrameGraphFormat::R8G8B8A8_UNORM, 0, 0, false, "bad_ip"});
    a.externals[0].sample_count = 4;  // MSAA
    a.externals[0].format = FrameGraphFormat::R8_UINT;
    for (auto& kv : a.nodes[0].parameters) {
      if (kv.first == "blend_enable") {
        kv.second = RenderGraphParamValue::makeBool(true);
      }
    }
    std::vector<RenderGraphDiagnostic> diags;
    expect("custom pass restrictions fail",
           !validateRenderGraphAsset(a, reg, diags));
    expect("Buffer+Sampled rejected",
           !isRenderGraphUsageCompatibleWithShape(
               FrameGraphResourceShape::Buffer, FrameGraphUsage::Sampled));
    expect("custom invalid config diag",
           hasDiagCode(diags, RenderGraphDiagCode::InvalidCustomPassConfig));
    expect("DepthAttachment usage mismatch",
           hasDiagCode(diags, RenderGraphDiagCode::ResourceUsageMismatch));
  }

  // Disabled-node edge isolation & multiple incoming edges to one Input port.
  {
    RenderGraphAsset a = makeMinimalCustomGraph();
    RenderGraphResourceEntry other_ext = a.externals[0];
    other_ext.id = "ext.other";
    other_ext.external_key = "other";
    a.externals.push_back(other_ext);

    RenderGraphNodeEntry disabled_prod{};
    disabled_prod.id = "disabled_p";
    disabled_prod.type = "CustomFullscreenPass";
    disabled_prod.enabled = false;
    disabled_prod.parameters.emplace_back(
        "shader_path", RenderGraphParamValue::makeString("s.slang"));
    disabled_prod.ports = {
        {"dst", RenderGraphPortDirection::Output,
         FrameGraphResourceShape::Texture, FrameGraphUsage::ColorAttachment,
         FrameGraphFormat::R8G8B8A8_UNORM, 0, 0, true, ""},
    };
    a.nodes.push_back(disabled_prod);
    a.edges.push_back({"", "disabled_p", "dst", "", "", "", "ext.other", ""});
    a.edges.push_back({"", "disabled_p", "dst", "", "", "", "ext.color", ""});
    std::vector<RenderGraphDiagnostic> diags;
    expect("disabled node edges do not conflict",
           validateRenderGraphAsset(a, reg, diags));

    // Multiple incoming edges targeting same enabled Input port.
    a.edges.push_back({"", "", "", "ext.other", "custom_tint", "src", "", ""});
    diags.clear();
    expect("multiple incoming edges rejected",
           !validateRenderGraphAsset(a, reg, diags));
    expect("multiple incoming ConflictingResourceBinding",
           hasDiagCode(diags, RenderGraphDiagCode::ConflictingResourceBinding));
  }

  // Empty YAML sections & strict numeric parsing (" -1", 1e300, %.9g).
  {
    RenderGraphAsset a;
    std::vector<RenderGraphDiagnostic> diags;
    const char* empty_sections =
        "schema_version: 1\n"
        "name: \"empty_secs\"\n"
        "metadata:\n"
        "externals:\n"
        "transients:\n"
        "nodes:\n"
        "edges:\n";
    expect("empty yaml sections parse",
           parseRenderGraphAsset(empty_sections, a, diags));

    diags.clear();
    const char* bad_uint =
        "schema_version: \" -1\"\n"
        "name: \"bad_uint\"\n";
    expect("leading-space negative uint rejected",
           !parseRenderGraphAsset(bad_uint, a, diags));

    diags.clear();
    const char* huge_float =
        "schema_version: 1\n"
        "name: \"huge_float\"\n"
        "nodes:\n"
        "  - id: n\n"
        "    type: CustomFullscreenPass\n"
        "    push_constants:\n"
        "      - { name: f, type: Float, value: 1e300 }\n";
    expect("float overflow rejected",
           !parseRenderGraphAsset(huge_float, a, diags));

    RenderGraphAsset p_in = makeMinimalCustomGraph();
    p_in.nodes[0].editor_pos[0] = 0.123456789f;
    const std::string py = serializeRenderGraphYaml(p_in);
    RenderGraphAsset p_out;
    diags.clear();
    expect("9-digit float parse", parseRenderGraphAsset(py, p_out, diags));
    expect("9-digit float exact roundtrip",
           p_out.nodes[0].editor_pos[0] == p_in.nodes[0].editor_pos[0]);
  }

  // Shape / format / usage / direction / descriptor / custom pass checks.
  {
    RenderGraphAsset a = makeMinimalCustomGraph();
    // Shape mismatch: buffer into texture port.
    RenderGraphResourceEntry buf{};
    buf.id = "res.buf";
    buf.name = "buf";
    buf.kind = FrameGraphResourceKind::Transient;
    buf.shape = FrameGraphResourceShape::Buffer;
    buf.size_mode = RenderGraphSizeMode::Fixed;
    buf.byte_size = 0;  // InvalidResourceDescriptor
    a.transients.push_back(buf);
    a.edges[0].from_resource = "res.buf";

    // Fixed texture 0x0.
    RenderGraphResourceEntry bad_tex{};
    bad_tex.id = "res.bad_tex";
    bad_tex.name = "bad_tex";
    bad_tex.kind = FrameGraphResourceKind::Transient;
    bad_tex.shape = FrameGraphResourceShape::Texture;
    bad_tex.format = FrameGraphFormat::D32_SFLOAT;
    bad_tex.size_mode = RenderGraphSizeMode::Fixed;
    bad_tex.width = 0;
    bad_tex.height = 0;
    a.transients.push_back(bad_tex);
    a.edges[1].to_resource = "res.bad_tex";  // depth into ColorAttachment

    // Custom pass bad config: AsyncCompute on fullscreen, duplicate port, >128B PC, bad enum.
    a.nodes[0].queue = FrameGraphQueueKind::AsyncCompute;
    a.nodes[0].ports.push_back(a.nodes[0].ports[0]);  // DuplicatePortName
    for (int i = 0; i < 9; ++i) {
      RenderGraphPushConstantEntry pc{};
      pc.name = "pc" + std::to_string(i);
      pc.value = RenderGraphParamValue::makeVec4(1, 2, 3, 4);
      a.nodes[0].push_constants.push_back(pc);  // 144 > 128 bytes
    }
    a.nodes[0].parameters.clear();
    a.nodes[0].parameters.emplace_back(
        "shader_path", RenderGraphParamValue::makeString("s.slang"));
    a.nodes[0].parameters.emplace_back(
        "load_op", RenderGraphParamValue::makeString("Bogus"));
    a.nodes[0].parameters.emplace_back("blend_enable",
                                       RenderGraphParamValue::makeString("yes"));

    std::vector<RenderGraphDiagnostic> diags;
    expect("multi-error fails", !validateRenderGraphAsset(a, reg, diags));
    expect("ResourceShapeMismatch",
           hasDiagCode(diags, RenderGraphDiagCode::ResourceShapeMismatch));
    expect("ResourceFormatMismatch",
           hasDiagCode(diags, RenderGraphDiagCode::ResourceFormatMismatch));
    expect("InvalidResourceDescriptor",
           hasDiagCode(diags, RenderGraphDiagCode::InvalidResourceDescriptor));
    expect("DuplicatePortName",
           hasDiagCode(diags, RenderGraphDiagCode::DuplicatePortName));
    expect("InvalidCustomPassConfig",
           hasDiagCode(diags, RenderGraphDiagCode::InvalidCustomPassConfig));
    expect("ParameterOutOfRange",
           hasDiagCode(diags, RenderGraphDiagCode::ParameterOutOfRange));
    expect("InvalidParameterType",
           hasDiagCode(diags, RenderGraphDiagCode::InvalidParameterType));
  }
}

}  // namespace

int main() {
  testRoundTripDeterminism();
  testValidationDiagnostics();
  if (g_failures > 0) {
    std::fprintf(stderr, "render_graph_asset_test: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("render_graph_asset_test PASSED\n");
  return 0;
}
