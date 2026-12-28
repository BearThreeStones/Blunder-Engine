#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "runtime/function/editor/render_graph_editor_controller.h"
#include "runtime/function/render/frame_graph/frame_graph_live_snapshot.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "render_graph_editor_controller_test must remain device-free and must not include vulkan.h"
#endif

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void testDefaultGraphCreation() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;

  MainRenderGraphConfig deferred_cfg{};
  deferred_cfg.width = 1280;
  deferred_cfg.height = 720;
  deferred_cfg.use_deferred = true;
  ctrl.newFromDefault(deferred_cfg);
  expect_true("deferred nodes non-empty", !ctrl.asset().nodes.empty());
  expect_true("deferred edges non-empty", !ctrl.asset().edges.empty());
  expect_true("deferred clean dirty==false", !ctrl.isDirty());
  expect_true("deferred zero errors",
              !hasRenderGraphErrors(ctrl.editDiagnostics()));

  MainRenderGraphConfig forward_cfg{};
  forward_cfg.width = 1280;
  forward_cfg.height = 720;
  forward_cfg.use_deferred = false;
  ctrl.newFromDefault(forward_cfg);
  expect_true("forward nodes non-empty", !ctrl.asset().nodes.empty());
  expect_true("forward edges non-empty", !ctrl.asset().edges.empty());
  expect_true("forward clean dirty==false", !ctrl.isDirty());
  expect_true("forward zero errors",
              !hasRenderGraphErrors(ctrl.editDiagnostics()));
}

void testAddAndDeleteNodesFromRegistry() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  const auto all = ctrl.filterPalette("", "");
  expect_true("palette covers full registry", all.size() == ctrl.registry().size());
  expect_true("palette categories non-empty", !ctrl.paletteCategories().empty());

  const auto custom_hits = ctrl.filterPalette("CustomCompute", "");
  expect_true("search finds CustomComputePass", !custom_hits.empty());

  const size_t before_nodes = ctrl.asset().nodes.size();
  const std::string c1 = ctrl.addNode("CustomComputePass", 100.0f, 120.0f);
  const std::string c2 = ctrl.addNode("CustomComputePass", 400.0f, 120.0f);
  expect_true("added unique ids", !c1.empty() && !c2.empty() && c1 != c2);
  expect_true("node count increased by 2",
              ctrl.asset().nodes.size() == before_nodes + 2);
  expect_true("custom compute seeded ports",
              ctrl.asset().findNode(c1)->ports.size() == 2);

  const std::string fs1 = ctrl.addNode("CustomFullscreenPass", 650.0f, 120.0f);
  expect_true("custom fullscreen seeded ports",
              !fs1.empty() && ctrl.asset().findNode(fs1)->ports.size() == 2);

  expect_true("connect c1->c2 ok",
              ctrl.connectPorts({c1, "output_0", true},
                                {c2, "input_0", false}));
  const size_t edges_with_link = ctrl.asset().edges.size();
  expect_true("delete c1 succeeds", ctrl.deleteNode(c1));
  expect_true("incident edge removed on delete",
              ctrl.asset().edges.size() == edges_with_link - 1);
  expect_true("c1 no longer exists", ctrl.asset().findNode(c1) == nullptr);
}

void testPortCompatibilityValidation() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;

  const std::string a = ctrl.addNode("CustomComputePass", 0.0f, 0.0f);
  const std::string b = ctrl.addNode("CustomComputePass", 300.0f, 0.0f);
  const std::string c = ctrl.addNode("CustomFullscreenPass", 600.0f, 0.0f);

  // Output -> Input valid, Input -> Output auto-normalized valid.
  expect_true("out->in valid",
              ctrl.canConnectPorts({a, "output_0", true}, {b, "input_0", false})
                  .compatible);
  expect_true("in->out normalized valid",
              ctrl.canConnectPorts({b, "input_0", false}, {a, "output_0", true})
                  .compatible);

  // Self-loop rejected.
  expect_true("self-loop rejected",
              !ctrl.canConnectPorts({a, "output_0", true}, {a, "input_0", false})
                   .compatible);

  // Same direction rejected.
  expect_true("in->in rejected",
              !ctrl.canConnectPorts({a, "input_0", false}, {b, "input_0", false})
                   .compatible);
  expect_true("out->out rejected",
              !ctrl.canConnectPorts({a, "output_0", true}, {b, "output_0", true})
                   .compatible);

  // Buffer vs Texture shape mismatch rejected.
  RenderGraphPortDecl buf_out{};
  buf_out.name = "buf_out";
  buf_out.direction = RenderGraphPortDirection::Output;
  buf_out.shape = FrameGraphResourceShape::Buffer;
  buf_out.usage = FrameGraphUsage::Storage;
  buf_out.set = 0;
  buf_out.binding = 2;
  expect_true("add buf_out", ctrl.addCustomPort(a, buf_out));
  expect_true("shape mismatch rejected",
              !ctrl.canConnectPorts({a, "buf_out", true}, {b, "input_0", false})
                   .compatible);

  // Format mismatch rejected.
  RenderGraphPortDecl depth_in{};
  depth_in.name = "depth_in";
  depth_in.direction = RenderGraphPortDirection::Input;
  depth_in.shape = FrameGraphResourceShape::Texture;
  depth_in.usage = FrameGraphUsage::DepthAttachment;
  depth_in.format = FrameGraphFormat::D32_SFLOAT;
  depth_in.set = 0;
  depth_in.binding = 3;
  expect_true("add depth_in", ctrl.addCustomPort(c, depth_in));
  expect_true("format/usage mismatch rejected",
              !ctrl.canConnectPorts({a, "output_0", true}, {c, "depth_in", false})
                   .compatible);

  // Depth format -> ColorAttachment rejected.
  RenderGraphPortDecl depth_out{};
  depth_out.name = "depth_out";
  depth_out.direction = RenderGraphPortDirection::Output;
  depth_out.shape = FrameGraphResourceShape::Texture;
  depth_out.usage = FrameGraphUsage::Storage;
  depth_out.format = FrameGraphFormat::D32_SFLOAT;
  depth_out.set = 0;
  depth_out.binding = 4;
  expect_true("add depth_out", ctrl.addCustomPort(a, depth_out));
  RenderGraphPortDecl color_in{};
  color_in.name = "color_in";
  color_in.direction = RenderGraphPortDirection::Input;
  color_in.shape = FrameGraphResourceShape::Texture;
  color_in.usage = FrameGraphUsage::ColorAttachment;
  color_in.format = FrameGraphFormat::Undefined;
  color_in.set = 0;
  color_in.binding = 5;
  expect_true("add color_in", ctrl.addCustomPort(c, color_in));
  expect_true("depth->color attachment rejected",
              !ctrl.canConnectPorts({a, "depth_out", true}, {c, "color_in", false})
                   .compatible);

  // AsyncCompute illegal usage rejected.
  expect_true("set b to AsyncCompute",
              ctrl.setNodeQueue(b, FrameGraphQueueKind::AsyncCompute));
  RenderGraphPortDecl illegal_ac{};
  illegal_ac.name = "col_ac";
  illegal_ac.direction = RenderGraphPortDirection::Output;
  illegal_ac.shape = FrameGraphResourceShape::Texture;
  illegal_ac.usage = FrameGraphUsage::ColorAttachment;
  illegal_ac.format = FrameGraphFormat::R8G8B8A8_UNORM;
  illegal_ac.set = 0;
  illegal_ac.binding = 6;
  expect_true("add illegal_ac", ctrl.addCustomPort(b, illegal_ac));
  expect_true("AsyncCompute ColorAttachment rejected",
              !ctrl.canConnectPorts({b, "col_ac", true}, {c, "input_0", false})
                   .compatible);

  // Cycle introduction rejected.
  expect_true("connect a->b ok",
              ctrl.connectPorts({a, "output_0", true}, {b, "input_0", false}));
  expect_true("cycle b->a rejected",
              !ctrl.canConnectPorts({b, "output_0", true}, {a, "input_0", false})
                   .compatible);
}

void testConnectDisconnectAndAutoTransient() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  const std::string a = ctrl.addNode("CustomComputePass", 0.0f, 0.0f);
  const std::string b = ctrl.addNode("CustomComputePass", 260.0f, 0.0f);

  const size_t t_before = ctrl.asset().transients.size();
  const size_t e_before = ctrl.asset().edges.size();
  std::string err;
  expect_true("connect synthesizes transient",
              ctrl.connectPorts({a, "output_0", true}, {b, "input_0", false}, &err));
  expect_true("transient added", ctrl.asset().transients.size() == t_before + 1);
  expect_true("edge added", ctrl.asset().edges.size() == e_before + 1);

  expect_true("disconnectPort removes edge",
              ctrl.disconnectPort({b, "input_0", false}));
  expect_true("edge count restored", ctrl.asset().edges.size() == e_before);
}

void testParamShaderAndPushConstantEdits() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  const std::string c = ctrl.addNode("CustomComputePass", 10.0f, 20.0f);
  expect_true("set shader path",
              ctrl.setCustomShaderPath(c, "shaders/custom_blur.slang"));
  const auto* sp = ctrl.asset().findNode(c)->findParam("shader_path");
  expect_true("shader path updated",
              sp && sp->string_val == "shaders/custom_blur.slang");

  expect_true("set Bool param",
              ctrl.setNodeParameter(c, "flag", RenderGraphParamValue::makeBool(true)));
  expect_true("set Int param",
              ctrl.setNodeParameter(c, "iters", RenderGraphParamValue::makeInt(4)));
  expect_true("set UInt param",
              ctrl.setNodeParameter(c, "mask", RenderGraphParamValue::makeUInt(0xFu)));
  expect_true("set Float param",
              ctrl.setNodeParameter(c, "gain", RenderGraphParamValue::makeFloat(1.5f)));
  expect_true("set Vec4 param",
              ctrl.setNodeParameter(c, "tint",
                                    RenderGraphParamValue::makeVec4(1, 2, 3, 4)));

  // std430 packing: Float@0(4), Vec2@8(8), Vec3@16(12), Vec4@32(16) -> 48B total.
  ctrl.addPushConstant(c, {"f", RenderGraphParamValue::makeFloat(1.0f)});
  ctrl.addPushConstant(c, {"v2", RenderGraphParamValue::makeVec2(1, 2)});
  ctrl.addPushConstant(c, {"v3", RenderGraphParamValue::makeVec3(1, 2, 3)});
  ctrl.addPushConstant(c, {"v4", RenderGraphParamValue::makeVec4(1, 2, 3, 4)});

  uint32_t total = 0;
  bool overflow = false;
  const auto layout = ctrl.computePushConstantLayout(c, &total, &overflow);
  expect_true("4 push constant items", layout.size() == 4);
  expect_true("Float@0 size 4",
              layout[0].offset_bytes == 0 && layout[0].size_bytes == 4);
  expect_true("Vec2@8 size 8",
              layout[1].offset_bytes == 8 && layout[1].size_bytes == 8);
  expect_true("Vec3@16 size 12",
              layout[2].offset_bytes == 16 && layout[2].size_bytes == 12);
  expect_true("Vec4@32 size 16",
              layout[3].offset_bytes == 32 && layout[3].size_bytes == 16);
  expect_true("total 48B no overflow", total == 48u && !overflow);

  // Push past 128B and verify overflow detection.
  for (int i = 0; i < 6; ++i) {
    ctrl.addPushConstant(
        c, {"extra" + std::to_string(i), RenderGraphParamValue::makeVec4(0, 0, 0, 0)});
  }
  ctrl.computePushConstantLayout(c, &total, &overflow);
  expect_true("push constant overflow > 128B", total > 128u && overflow);

  // Edit & remove push constant.
  expect_true("update push constant",
              ctrl.updatePushConstant(
                  c, 0, {"f_mod", RenderGraphParamValue::makeFloat(2.0f)}));
  expect_true("remove push constant", ctrl.removePushConstant(c, 9));

  // Custom port update & remove.
  RenderGraphPortDecl extra{};
  extra.name = "extra_in";
  extra.direction = RenderGraphPortDirection::Input;
  extra.shape = FrameGraphResourceShape::Texture;
  extra.usage = FrameGraphUsage::Sampled;
  extra.set = 0;
  extra.binding = 5;
  expect_true("add custom port", ctrl.addCustomPort(c, extra));
  extra.binding = 6;
  expect_true("update custom port", ctrl.updateCustomPort(c, 2, extra));
  expect_true("remove custom port", ctrl.removeCustomPort(c, 2));
}

void testEditorPosDragCoalescingAndRoundTrip() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  const std::string c = ctrl.addNode("CustomComputePass", 50.0f, 60.0f);
  const size_t undo_before = ctrl.undoDepth();

  ctrl.beginNodeDrag(c);
  ctrl.updateNodeDragDelta(c, 10.0f, 20.0f);
  ctrl.updateNodeDragDelta(c, 30.0f, 40.0f);
  ctrl.updateNodeDragDelta(c, 50.0f, 60.0f);
  ctrl.endNodeDrag(c);

  expect_true("drag coalesced into exactly 1 undo entry",
              ctrl.undoDepth() == undo_before + 1);

  const float ex = ctrl.asset().findNode(c)->editor_pos[0];
  const float ey = ctrl.asset().findNode(c)->editor_pos[1];

  const std::string yaml = ctrl.serializeCurrentYaml();
  RenderGraphEditorController ctrl2;
  expect_true("openFromText round-trip ok", ctrl2.openFromText(yaml));
  const auto* loaded = ctrl2.asset().findNode(c);
  expect_true("round-trip editor_pos preserved",
              loaded && std::fabs(loaded->editor_pos[0] - ex) < 0.05f &&
                  std::fabs(loaded->editor_pos[1] - ey) < 0.05f);

  const std::filesystem::path tmp =
      std::filesystem::temp_directory_path() / "blunder_rg_ctrl_test.rendergraph";
  std::string err;
  expect_true("saveAs ok", ctrl.saveAs(tmp, &err));
  expect_true("saveAs clears dirty", !ctrl.isDirty());
  expect_true("openFromFile ok", ctrl2.openFromFile(tmp, &err));
  expect_true("openFromFile clean", !ctrl2.isDirty());
  std::error_code ec;
  std::filesystem::remove(tmp, ec);
}

void testUndoRedoAndDirtyBaseline() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  expect_true("initial clean", !ctrl.isDirty());
  const std::string c = ctrl.addNode("CustomComputePass", 0.0f, 0.0f);
  expect_true("dirty after add", ctrl.isDirty());
  expect_true("can undo", ctrl.canUndo());
  ctrl.setNodeLabel(c, "RenamedPass");
  expect_true("undo depth 2", ctrl.undoDepth() == 2);

  expect_true("undo rename", ctrl.undo());
  expect_true("label restored", ctrl.asset().findNode(c)->label != "RenamedPass");
  expect_true("can redo", ctrl.canRedo());

  expect_true("undo add", ctrl.undo());
  expect_true("back to save baseline -> clean", !ctrl.isDirty());

  expect_true("redo add", ctrl.redo());
  expect_true("dirty again after redo", ctrl.isDirty());
  // New edit after undo clears redo stack.
  ctrl.setNodeEnabled(c, false);
  expect_true("redo cleared after new mutation", !ctrl.canRedo());
}

void testCompilerDiagnosticsAndFocus() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  const std::string c = ctrl.addNode("CustomComputePass", 420.0f, -150.0f);
  // Missing shader_path triggers error diagnostic tied to node c.
  expect_true("invalid custom pass produces diagnostic",
              !ctrl.mergedDiagnostics().empty());
  size_t found_idx = static_cast<size_t>(-1);
  for (size_t i = 0; i < ctrl.mergedDiagnostics().size(); ++i) {
    if (ctrl.mergedDiagnostics()[i].diag.node_id == c) {
      found_idx = i;
      break;
    }
  }
  expect_true("diagnostic references custom node",
              found_idx != static_cast<size_t>(-1));
  ctrl.clearSelection();
  expect_true("focusDiagnostic selects node", ctrl.focusDiagnostic(found_idx));
  expect_true("selected node matches diagnostic", ctrl.selectedNodeId() == c);

  // Merge runtime failure diagnostics from RenderGraphHotReloadManager.
  RenderGraphHotReloadManager mgr;
  RenderGraphBuildInputs inputs{};
  mgr.loadFromText("not: [valid yaml", ctrl.registry(), inputs);
  ctrl.syncHotReloadStatus(&mgr, true, "broken.rendergraph");
  bool saw_runtime = false;
  for (const auto& md : ctrl.mergedDiagnostics()) {
    if (md.from_runtime) {
      saw_runtime = true;
      break;
    }
  }
  expect_true("runtime diagnostic tagged from_runtime", saw_runtime);
}

void testBidirectionalLiveSelectionSync() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  const std::string c = ctrl.addNode("CustomComputePass", 100.0f, 100.0f);

  FrameGraphLiveSnapshotStore store;
  auto snap = std::make_shared<FrameGraphLiveSnapshot>();
  snap->frame_number = 9;
  FrameGraphLivePassEntry p0{};
  p0.pass_index = 0;
  p0.live_order = 0;
  p0.name = "custom_exec";
  p0.node_id = c;
  p0.read_resources = {0u};
  p0.written_resources = {1u};
  snap->passes.push_back(p0);

  FrameGraphLiveResourceEntry r1{};
  r1.resource_index = 1u;
  r1.name = "res.custom_out";
  snap->resources.push_back(FrameGraphLiveResourceEntry{});
  snap->resources.push_back(r1);
  store.publish(snap);

  expect_true("force poll snapshot", ctrl.pollLiveSnapshot(store, 100, true));

  // Node -> Live Pass
  ctrl.selectNode(c);
  expect_true("node selects matching live pass",
              ctrl.selectedLivePassOrder() == 0);

  // Live Pass -> Node
  ctrl.clearSelection();
  ctrl.selectLivePass(0);
  expect_true("live pass selects matching canvas node",
              ctrl.selectedNodeId() == c);

  // Live Resource -> Canvas Node highlight
  ctrl.selectLiveResource(1u);
  std::vector<RenderGraphNodeLayout> nodes;
  std::vector<RenderGraphPortLayout> ports;
  std::vector<RenderGraphEdgeLayout> edges;
  ctrl.buildCanvasLayout(nodes, ports, edges);
  bool highlighted = false;
  for (const auto& nl : nodes) {
    if (nl.node_id == c && nl.live_highlighted) {
      highlighted = true;
      break;
    }
  }
  expect_true("live resource highlights touching node", highlighted);
}

void testHotReloadStatesAndReset() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  RenderGraphHotReloadManager mgr;
  RenderGraphBuildInputs inputs{};
  inputs.width = 1280u;
  inputs.height = 720u;
  inputs.use_transient_for_missing_externals = true;

  // 1. DefaultPipeline (clean manager, no override)
  ctrl.syncHotReloadStatus(&mgr, false, "");
  expect_true("HR DefaultPipeline on startup",
              ctrl.hotReloadStatus().state ==
                  RenderGraphHotReloadStatus::State::DefaultPipeline);

  // 2. ErrorDefaultFallback on failed initial in-memory apply
  expect_true("invalid initial apply fails",
              !mgr.loadFromTextWithBaseDir("not: [valid yaml", {},
                                           ctrl.registry(), inputs));
  ctrl.syncHotReloadStatus(&mgr, mgr.hasActiveAsset(), "");
  expect_true("HR ErrorDefaultFallback on failed initial apply",
              ctrl.hotReloadStatus().state ==
                  RenderGraphHotReloadStatus::State::ErrorDefaultFallback);

  // 3. ActiveOk on valid apply
  const std::string valid_yaml = ctrl.serializeCurrentYaml();
  expect_true("valid apply succeeds",
              mgr.loadFromTextWithBaseDir(valid_yaml, {}, ctrl.registry(),
                                          inputs));
  ctrl.syncHotReloadStatus(&mgr, mgr.hasActiveAsset(), "");
  expect_true("HR ActiveOk after valid apply",
              ctrl.hotReloadStatus().state ==
                  RenderGraphHotReloadStatus::State::ActiveOk);

  // 4. FallbackKeptActive on subsequent failed apply
  expect_true("invalid subsequent apply fails",
              !mgr.loadFromTextWithBaseDir("not: [valid yaml", {},
                                           ctrl.registry(), inputs));
  expect_true("previous active asset retained on fallback",
              mgr.hasActiveAsset());
  ctrl.syncHotReloadStatus(&mgr, mgr.hasActiveAsset(), "");
  expect_true("HR FallbackKeptActive on failed reload",
              ctrl.hotReloadStatus().state ==
                  RenderGraphHotReloadStatus::State::FallbackKeptActive);

  // 5. reset() clears active asset, diagnostics, and attempt flag
  mgr.reset();
  expect_true("reset clears active asset", !mgr.hasActiveAsset());
  expect_true("reset clears diagnostics", mgr.lastDiagnostics().empty());
  expect_true("reset clears attempted flag", !mgr.hasAttemptedReload());
  expect_true("reset zeroes generation", mgr.activeGeneration() == 0u);
  ctrl.syncHotReloadStatus(&mgr, false, "");
  expect_true("HR DefaultPipeline after reset",
              ctrl.hotReloadStatus().state ==
                  RenderGraphHotReloadStatus::State::DefaultPipeline);

  // Invalid apply after reset must NOT resurrect the cleared graph!
  expect_true("invalid apply after reset fails",
              !mgr.loadFromTextWithBaseDir("not: [valid yaml", {},
                                           ctrl.registry(), inputs));
  expect_true("invalid apply after reset leaves hasActiveAsset false",
              !mgr.hasActiveAsset());
  ctrl.syncHotReloadStatus(&mgr, mgr.hasActiveAsset(), "");
  expect_true("HR ErrorDefaultFallback after reset + failed apply",
              ctrl.hotReloadStatus().state ==
                  RenderGraphHotReloadStatus::State::ErrorDefaultFallback);

  // 6. Runtime fallback after staging succeeded must report ErrorDefaultFallback
  //    with the runtime diagnostic even though lastReloadSucceeded() is true.
  expect_true("re-apply valid graph succeeds",
              mgr.loadFromTextWithBaseDir(valid_yaml, {}, ctrl.registry(),
                                          inputs));
  expect_true("manager reports lastReloadSucceeded true",
              mgr.lastReloadSucceeded() && mgr.hasActiveAsset());
  RenderGraphDiagnostic rt_diag{};
  rt_diag.code = RenderGraphDiagCode::CompileFailed;
  rt_diag.severity = RenderGraphDiagSeverity::Error;
  rt_diag.message =
      "First live access to exclusive external texture cannot run on AsyncCompute";
  mgr.reportRuntimeBuildFallback({rt_diag});
  ctrl.syncHotReloadStatus(&mgr, true, "custom.rendergraph");
  expect_true("HR ErrorDefaultFallback when runtime fallback active",
              ctrl.hotReloadStatus().state ==
                  RenderGraphHotReloadStatus::State::ErrorDefaultFallback);
  expect_true("HR last_error carries runtime diagnostic message",
              ctrl.hotReloadStatus().last_error == rt_diag.message);
  expect_true("HR fallback_count reflects runtime fallback",
              ctrl.hotReloadStatus().fallback_count >= 1u);
  bool saw_rt_diag = false;
  for (const auto& md : ctrl.mergedDiagnostics()) {
    if (md.from_runtime && md.diag.message == rt_diag.message) {
      saw_rt_diag = true;
      break;
    }
  }
  expect_true("mergedDiagnostics includes runtime fallback diagnostic",
              saw_rt_diag);

  // Successful runtime build clears runtime fallback and restores ActiveOk.
  mgr.reportRuntimeBuildSucceeded();
  ctrl.syncHotReloadStatus(&mgr, true, "custom.rendergraph");
  expect_true("HR ActiveOk after runtime build succeeds",
              ctrl.hotReloadStatus().state ==
                  RenderGraphHotReloadStatus::State::ActiveOk);
  expect_true("HR last_error cleared after runtime build succeeds",
              ctrl.hotReloadStatus().last_error.empty());

  // Re-applying a new valid asset also clears stale runtime fallback.
  mgr.reportRuntimeBuildFallback({rt_diag});
  expect_true("re-apply valid clears runtime fallback",
              mgr.loadFromTextWithBaseDir(valid_yaml, {}, ctrl.registry(),
                                          inputs));
  expect_true("runtimeFallbackActive cleared on successful apply",
              !mgr.runtimeFallbackActive());
  ctrl.syncHotReloadStatus(&mgr, true, "custom.rendergraph");
  expect_true("HR ActiveOk after new valid apply",
              ctrl.hotReloadStatus().state ==
                  RenderGraphHotReloadStatus::State::ActiveOk);

  // reset() clears runtime fallback state and diagnostics.
  mgr.reportRuntimeBuildFallback({rt_diag});
  mgr.reset();
  expect_true("reset clears runtimeFallbackActive",
              !mgr.runtimeFallbackActive());
  expect_true("reset clears runtimeFallbackDiagnostics",
              mgr.runtimeFallbackDiagnostics().empty());
  ctrl.syncHotReloadStatus(&mgr, false, "");
  expect_true("HR DefaultPipeline after reset from runtime fallback",
              ctrl.hotReloadStatus().state ==
                  RenderGraphHotReloadStatus::State::DefaultPipeline);
}

void testCycleCheckIgnoresDisabledNodes() {
  using namespace Blunder;

  // 1. Direct edge path A -> D (disabled) -> B: connecting B -> A must be allowed.
  {
    RenderGraphEditorController ctrl;
    const std::string a = ctrl.addNode("CustomComputePass", 0.0f, 0.0f);
    const std::string d = ctrl.addNode("CustomComputePass", 260.0f, 0.0f);
    const std::string b = ctrl.addNode("CustomComputePass", 520.0f, 0.0f);

    expect_true("direct connect a->d ok",
                ctrl.connectPorts({a, "output_0", true}, {d, "input_0", false}));
    expect_true("direct connect d->b ok",
                ctrl.connectPorts({d, "output_0", true}, {b, "input_0", false}));

    // Enabled path blocks cycle.
    expect_true("direct cycle b->a rejected while d enabled",
                !ctrl.canConnectPorts({b, "output_0", true},
                                      {a, "input_0", false})
                     .compatible);

    // Disabling middle node removes it from cycle checks (matches compiler/validator).
    expect_true("disable d ok", ctrl.setNodeEnabled(d, false));
    expect_true("direct b->a allowed when d disabled",
                ctrl.canConnectPorts({b, "output_0", true},
                                     {a, "input_0", false})
                    .compatible);
    expect_true("direct connect b->a succeeds when d disabled",
                ctrl.connectPorts({b, "output_0", true},
                                  {a, "input_0", false}));
  }

  // 2. Resource-mediated path A -> res_ad -> D (disabled) -> res_db -> B:
  //    connecting B -> A must be allowed when D is disabled.
  {
    RenderGraphAsset asset{};
    asset.schema_version = k_render_graph_schema_version;
    asset.name = "DisabledNodeResourceCycle";

    auto make_tex = [](const char* id) {
      RenderGraphResourceEntry r{};
      r.id = id;
      r.name = id;
      r.kind = FrameGraphResourceKind::Transient;
      r.shape = FrameGraphResourceShape::Texture;
      r.format = FrameGraphFormat::R16G16B16A16_SFLOAT;
      r.size_mode = RenderGraphSizeMode::Viewport;
      return r;
    };
    asset.transients.push_back(make_tex("res_ad"));
    asset.transients.push_back(make_tex("res_db"));

    auto make_node = [](const char* id) {
      RenderGraphNodeEntry n{};
      n.id = id;
      n.type = "CustomComputePass";
      n.enabled = true;
      n.parameters.emplace_back(
          "shader_path", RenderGraphParamValue::makeString("shaders/pass.slang"));
      RenderGraphPortDecl in_p{};
      in_p.name = "input_0";
      in_p.direction = RenderGraphPortDirection::Input;
      in_p.shape = FrameGraphResourceShape::Texture;
      in_p.usage = FrameGraphUsage::Storage;
      in_p.format = FrameGraphFormat::R16G16B16A16_SFLOAT;
      in_p.required = false;
      in_p.set = 0;
      in_p.binding = 0;
      RenderGraphPortDecl out_p = in_p;
      out_p.name = "output_0";
      out_p.direction = RenderGraphPortDirection::Output;
      out_p.binding = 1;
      n.ports.push_back(in_p);
      n.ports.push_back(out_p);
      return n;
    };
    asset.nodes.push_back(make_node("a"));
    asset.nodes.push_back(make_node("d"));
    asset.nodes.push_back(make_node("b"));

    RenderGraphEdgeEntry e0{};
    e0.from_node = "a";
    e0.from_port = "output_0";
    e0.to_resource = "res_ad";
    RenderGraphEdgeEntry e1{};
    e1.from_resource = "res_ad";
    e1.to_node = "d";
    e1.to_port = "input_0";
    RenderGraphEdgeEntry e2{};
    e2.from_node = "d";
    e2.from_port = "output_0";
    e2.to_resource = "res_db";
    RenderGraphEdgeEntry e3{};
    e3.from_resource = "res_db";
    e3.to_node = "b";
    e3.to_port = "input_0";
    asset.edges = {e0, e1, e2, e3};

    RenderGraphEditorController ctrl;
    expect_true("open resource-mediated graph ok",
                ctrl.openFromText(serializeRenderGraphYaml(asset)));

    // Enabled path blocks cycle.
    expect_true("resource-mediated cycle b->a rejected while d enabled",
                !ctrl.canConnectPorts({"b", "output_0", true},
                                      {"a", "input_0", false})
                     .compatible);

    // Disabling D removes its writer/reader edges from cycle check.
    expect_true("disable d in resource-mediated graph ok",
                ctrl.setNodeEnabled("d", false));
    expect_true("resource-mediated b->a allowed when d disabled",
                ctrl.canConnectPorts({"b", "output_0", true},
                                     {"a", "input_0", false})
                    .compatible);
  }

  // 3. Proposed endpoint itself disabled: matches compiler (allowed).
  {
    RenderGraphEditorController ctrl;
    const std::string a = ctrl.addNode("CustomComputePass", 0.0f, 0.0f);
    const std::string b = ctrl.addNode("CustomComputePass", 260.0f, 0.0f);
    expect_true("connect a->b ok",
                ctrl.connectPorts({a, "output_0", true}, {b, "input_0", false}));
    expect_true("disable b ok", ctrl.setNodeEnabled(b, false));
    expect_true("connecting disabled endpoint b->a allowed",
                ctrl.canConnectPorts({b, "output_0", true},
                                     {a, "input_0", false})
                    .compatible);
  }
}

void testUndefinedFormatAttachmentsAndTypedDstTransient() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  const std::string a = ctrl.addNode("CustomFullscreenPass", 0.0f, 0.0f);
  const std::string b = ctrl.addNode("CustomFullscreenPass", 300.0f, 0.0f);

  // Add unbound Undefined-format DepthAttachment output and ColorAttachment input.
  RenderGraphPortDecl d_out{};
  d_out.name = "d_out_undef";
  d_out.direction = RenderGraphPortDirection::Output;
  d_out.shape = FrameGraphResourceShape::Texture;
  d_out.usage = FrameGraphUsage::DepthAttachment;
  d_out.format = FrameGraphFormat::Undefined;
  d_out.set = 0;
  d_out.binding = 4;
  expect_true("add d_out_undef", ctrl.addCustomPort(a, d_out));

  RenderGraphPortDecl c_in{};
  c_in.name = "c_in_undef";
  c_in.direction = RenderGraphPortDirection::Input;
  c_in.shape = FrameGraphResourceShape::Texture;
  c_in.usage = FrameGraphUsage::ColorAttachment;
  c_in.format = FrameGraphFormat::Undefined;
  c_in.set = 0;
  c_in.binding = 5;
  expect_true("add c_in_undef", ctrl.addCustomPort(b, c_in));

  expect_true("undef DepthAttachment -> ColorAttachment rejected",
              !ctrl.canConnectPorts({a, "d_out_undef", true},
                                    {b, "c_in_undef", false})
                   .compatible);

  // Symmetric check: ColorAttachment -> DepthAttachment with Undefined format.
  RenderGraphPortDecl c_out{};
  c_out.name = "c_out_undef";
  c_out.direction = RenderGraphPortDirection::Output;
  c_out.shape = FrameGraphResourceShape::Texture;
  c_out.usage = FrameGraphUsage::ColorAttachment;
  c_out.format = FrameGraphFormat::Undefined;
  c_out.set = 0;
  c_out.binding = 6;
  expect_true("add c_out_undef", ctrl.addCustomPort(a, c_out));

  RenderGraphPortDecl d_in{};
  d_in.name = "d_in_undef";
  d_in.direction = RenderGraphPortDirection::Input;
  d_in.shape = FrameGraphResourceShape::Texture;
  d_in.usage = FrameGraphUsage::DepthAttachment;
  d_in.format = FrameGraphFormat::Undefined;
  d_in.set = 0;
  d_in.binding = 7;
  expect_true("add d_in_undef", ctrl.addCustomPort(b, d_in));

  expect_true("undef ColorAttachment -> DepthAttachment rejected",
              !ctrl.canConnectPorts({a, "c_out_undef", true},
                                    {b, "d_in_undef", false})
                   .compatible);

  // Typed dst_port format must be used when src_port format is Undefined.
  RenderGraphPortDecl hdr_in{};
  hdr_in.name = "hdr_in";
  hdr_in.direction = RenderGraphPortDirection::Input;
  hdr_in.shape = FrameGraphResourceShape::Texture;
  hdr_in.usage = FrameGraphUsage::ColorAttachment;
  hdr_in.format = FrameGraphFormat::R16G16B16A16_SFLOAT;
  hdr_in.set = 0;
  hdr_in.binding = 8;
  expect_true("add hdr_in", ctrl.addCustomPort(b, hdr_in));

  expect_true("connect undef src -> R16G16B16A16_SFLOAT dst ok",
              ctrl.connectPorts({a, "c_out_undef", true},
                                {b, "hdr_in", false}));
  const std::string created_res_id = ctrl.asset().edges.back().resource;
  const RenderGraphResourceEntry* created_res =
      ctrl.asset().findResource(created_res_id);
  expect_true("synthesized transient adopts dst format R16G16B16A16_SFLOAT",
              created_res &&
                  created_res->format == FrameGraphFormat::R16G16B16A16_SFLOAT);
}

void testResourceMediatedEdgesAndInPlacePortRewire() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  MainRenderGraphConfig cfg{};
  cfg.width = 1280;
  cfg.height = 720;
  cfg.use_deferred = true;
  cfg.enable_gpu_driven = true;
  cfg.enable_shadows = true;
  ctrl.newFromDefault(cfg);

  // Resource-mediated edges (e.g., cull -> shadow / cull -> gbuffer) must be visible.
  std::vector<RenderGraphNodeLayout> nodes;
  std::vector<RenderGraphPortLayout> ports;
  std::vector<RenderGraphEdgeLayout> edges;
  ctrl.buildCanvasLayout(nodes, ports, edges);
  bool saw_cull_edge = false;
  for (const auto& e : edges) {
    if (e.from_node == "cull" && !e.to_node.empty()) {
      saw_cull_edge = true;
      break;
    }
  }
  expect_true("resource-mediated cull edge visible in canvas layout",
              saw_cull_edge);

  // Default pipeline live resource highlight when pe.node_id is empty.
  FrameGraphLiveSnapshotStore store;
  auto snap = std::make_shared<FrameGraphLiveSnapshot>();
  FrameGraphLivePassEntry p0{};
  p0.pass_index = 0;
  p0.live_order = 0;
  p0.name = "viewport.cull";
  p0.node_id.clear();
  p0.written_resources = {0u};
  snap->passes.push_back(p0);
  FrameGraphLiveResourceEntry r0{};
  r0.resource_index = 0u;
  r0.name = "indirect_buf";
  snap->resources.push_back(r0);
  store.publish(snap);
  expect_true("poll default snap", ctrl.pollLiveSnapshot(store, 100, true));
  ctrl.selectLiveResource(0u);
  ctrl.buildCanvasLayout(nodes, ports, edges);
  bool saw_default_cull_hl = false;
  for (const auto& nl : nodes) {
    if (nl.type_id == "viewport.cull" && nl.live_highlighted) {
      saw_default_cull_hl = true;
      break;
    }
  }
  expect_true("default pipeline resource highlights node by type",
              saw_default_cull_hl);

  // In-place RMW output port rewiring must reuse its input resource.
  std::string in_place_node;
  std::string in_port_name;
  std::string out_port_name;
  std::string bound_in_res;
  for (const auto& n : ctrl.asset().nodes) {
    const auto* desc = ctrl.registry().find(n.type);
    if (!desc) continue;
    for (const auto& p : desc->ports) {
      if (p.direction == RenderGraphPortDirection::Output &&
          !p.in_place_source_port.empty()) {
        for (const auto& e : ctrl.asset().edges) {
          if (e.to_node == n.id && e.to_port == p.in_place_source_port) {
            const std::string r = !e.resource.empty() ? e.resource
                                                      : e.from_resource;
            if (!r.empty()) {
              in_place_node = n.id;
              in_port_name = p.in_place_source_port;
              out_port_name = p.name;
              bound_in_res = r;
              break;
            }
          }
        }
      }
      if (!in_place_node.empty()) break;
    }
    if (!in_place_node.empty()) break;
  }
  expect_true("found default in-place node to test", !in_place_node.empty());
  if (!in_place_node.empty()) {
    const std::string custom = ctrl.addNode("CustomComputePass", 800.0f, 0.0f);
    ctrl.disconnectPort({in_place_node, out_port_name, true});
    const size_t transients_before = ctrl.asset().transients.size();
    expect_true("rewire in-place output ok",
                ctrl.connectPorts({in_place_node, out_port_name, true},
                                  {custom, "input_0", false}));
    expect_true("no new conflicting transient synthesized",
                ctrl.asset().transients.size() == transients_before);
    expect_true("rewired edge reuses in_place_source_port resource",
                ctrl.asset().edges.back().resource == bound_in_res);
  }
}

void testRedoSanitizationUndoOverflowAndViewMath() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;

  // Redo after deleteNode must clear selected node & cancel drag.
  const std::string n = ctrl.addNode("CustomComputePass", 10.0f, 20.0f);
  ctrl.deleteNode(n);
  expect_true("undo delete restores node", ctrl.undo());
  ctrl.beginNodeDrag(n);
  expect_true("dragging active before redo", ctrl.isDraggingNode());
  expect_true("redo delete succeeds", ctrl.redo());
  expect_true("redo clears selectedNodeId for deleted node",
              ctrl.selectedNodeId().empty());
  expect_true("redo cancels active drag", !ctrl.isDraggingNode());

  // Redo after disconnectEdge must sanitize out-of-range selectedEdgeIndex.
  const std::string a = ctrl.addNode("CustomComputePass", 0.0f, 0.0f);
  const std::string b = ctrl.addNode("CustomComputePass", 260.0f, 0.0f);
  expect_true("connect a->b", ctrl.connectPorts({a, "output_0", true},
                                                {b, "input_0", false}));
  const int last_edge = static_cast<int>(ctrl.asset().edges.size()) - 1;
  expect_true("disconnect last edge",
              ctrl.disconnectEdge(static_cast<size_t>(last_edge)));
  expect_true("undo disconnect restores edge", ctrl.undo());
  ctrl.selectEdge(last_edge);
  expect_true("selected edge valid before redo",
              ctrl.selectedEdgeIndex() == last_edge);
  expect_true("redo disconnect succeeds", ctrl.redo());
  expect_true("redo sanitizes out-of-range selectedEdgeIndex",
              ctrl.selectedEdgeIndex() == -1);

  // Undo ring overflow past k_max_undo_depth (100).
  for (size_t i = 0; i < RenderGraphEditorController::k_max_undo_depth + 20u;
       ++i) {
    ctrl.setNodeLabel(a, "L" + std::to_string(i));
  }
  expect_true("undo depth capped at k_max_undo_depth",
              ctrl.undoDepth() == RenderGraphEditorController::k_max_undo_depth);

  // Screen-space pan/zoom/focus math.
  ctrl.setCanvasViewportSize(800.0f, 600.0f);
  ctrl.resetCanvasView();
  const float p0x = ctrl.viewState().pan_x;
  const float p0y = ctrl.viewState().pan_y;
  ctrl.panCanvas(25.0f, -15.0f);
  expect_true("panCanvas adds delta",
              std::fabs(ctrl.viewState().pan_x - (p0x + 25.0f)) < 1e-3f &&
                  std::fabs(ctrl.viewState().pan_y - (p0y - 15.0f)) < 1e-3f);

  const float z_before = ctrl.viewState().zoom;
  const float cursor_x = 400.0f;
  const float cursor_y = 300.0f;
  const float world_x_before = (cursor_x - ctrl.viewState().pan_x) / z_before;
  const float world_y_before = (cursor_y - ctrl.viewState().pan_y) / z_before;
  ctrl.zoomCanvasAt(1.0f, cursor_x, cursor_y);
  const float z_after = ctrl.viewState().zoom;
  const float world_x_after = (cursor_x - ctrl.viewState().pan_x) / z_after;
  const float world_y_after = (cursor_y - ctrl.viewState().pan_y) / z_after;
  expect_true("zoomCanvasAt keeps world point under cursor fixed",
              z_after > z_before &&
                  std::fabs(world_x_after - world_x_before) < 1e-2f &&
                  std::fabs(world_y_after - world_y_before) < 1e-2f);

  ctrl.setNodeEditorPos(a, 500.0f, 300.0f, false);
  expect_true("focusNode returns true", ctrl.focusNode(a));
  const float expected_pan_x =
      400.0f - (500.0f + 105.0f) * ctrl.viewState().zoom;
  const float expected_pan_y =
      300.0f - (300.0f + 50.0f) * ctrl.viewState().zoom;
  expect_true("focusNode centers node in viewport",
              std::fabs(ctrl.viewState().pan_x - expected_pan_x) < 1e-2f &&
                  std::fabs(ctrl.viewState().pan_y - expected_pan_y) < 1e-2f);

  // Live poll must bump liveRevision() without bumping revision().
  const uint64_t rev_before = ctrl.revision();
  const uint64_t live_rev_before = ctrl.liveRevision();
  FrameGraphLiveSnapshotStore store;
  auto snap = std::make_shared<FrameGraphLiveSnapshot>();
  snap->frame_number = 123u;
  store.publish(snap);
  expect_true("pollLiveSnapshot adopts", ctrl.pollLiveSnapshot(store, 500, true));
  expect_true("pollLiveSnapshot preserves edit revision()",
              ctrl.revision() == rev_before);
  expect_true("pollLiveSnapshot bumps liveRevision()",
              ctrl.liveRevision() > live_rev_before);

  // UTF-8 pathFromUtf8 round-trip with non-ASCII chars.
  const std::string utf8_rel = "shaders/\xE6\xB5\x8B\xE8\xAF\x95/test.rendergraph";
  const std::filesystem::path p = pathFromUtf8(utf8_rel);
  const std::u8string roundtrip = p.generic_u8string();
  const std::string roundtrip_s(reinterpret_cast<const char*>(roundtrip.data()),
                                roundtrip.size());
  expect_true("pathFromUtf8 preserves non-ASCII UTF-8", roundtrip_s == utf8_rel);
}

void testInitialViewportResizeAutoFitAndManualPanPreserved() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;

  MainRenderGraphConfig cfg{};
  cfg.width = 1280;
  cfg.height = 720;
  cfg.use_deferred = true;
  ctrl.newFromDefault(cfg);

  const uint64_t rev_before_zero = ctrl.revision();
  ctrl.setCanvasViewportSize(0.0f, 0.0f);
  ctrl.setCanvasViewportSize(16.0f, 100.0f);
  ctrl.setCanvasViewportSize(100.0f, 16.0f);
  expect_true("small/zero viewport sizes <= 16 ignored (no revision bump)",
              ctrl.revision() == rev_before_zero);

  // First intermediate valid canvas measurement triggers fit, without
  // consuming the pending initial-fit cycle.
  const uint64_t rev_before_small_fit = ctrl.revision();
  ctrl.setCanvasViewportSize(240.0f, 120.0f);
  expect_true("first intermediate valid viewport bumps revision for fit",
              ctrl.revision() > rev_before_small_fit);
  const float pan_x_small = ctrl.viewState().pan_x;

  // Later growth to the real canvas size (no manual view change) must refit.
  constexpr float k_vp_w = 960.0f;
  constexpr float k_vp_h = 192.0f;
  const uint64_t rev_before_fit = ctrl.revision();
  ctrl.setCanvasViewportSize(k_vp_w, k_vp_h);
  expect_true("subsequent larger viewport refits before manual view change",
              ctrl.revision() > rev_before_fit &&
                  std::fabs(ctrl.viewState().pan_x - pan_x_small) > 1.0f);

  const uint64_t rev_before_same = ctrl.revision();
  ctrl.setCanvasViewportSize(k_vp_w, k_vp_h);
  expect_true("unchanged viewport size does not redundantly refit",
              ctrl.revision() == rev_before_same);

  auto allNodesInViewport = [&](float vp_w, float vp_h) {
    std::vector<RenderGraphNodeLayout> nodes;
    std::vector<RenderGraphPortLayout> ports;
    std::vector<RenderGraphEdgeLayout> edges;
    ctrl.buildCanvasLayout(nodes, ports, edges);
    if (nodes.empty() || edges.empty()) {
      return false;
    }
    for (const auto& nl : nodes) {
      if (nl.screen_w <= 0.0f || nl.screen_h <= 0.0f || nl.screen_x < 0.0f ||
          nl.screen_y < 0.0f || nl.screen_x + nl.screen_w > vp_w ||
          nl.screen_y + nl.screen_h > vp_h) {
        return false;
      }
    }
    return true;
  };
  expect_true("refit places all default nodes inside larger viewport bounds",
              allNodesInViewport(k_vp_w, k_vp_h));

  // Manual pan + subsequent viewport resize must preserve user pan/zoom.
  ctrl.panCanvas(37.0f, -21.0f);
  const float pan_x_after_drag = ctrl.viewState().pan_x;
  const float pan_y_after_drag = ctrl.viewState().pan_y;
  const float zoom_after_drag = ctrl.viewState().zoom;
  const uint64_t rev_before_resize = ctrl.revision();
  ctrl.setCanvasViewportSize(1100.0f, 220.0f);
  expect_true("subsequent resize after manual pan preserves pan/zoom",
              ctrl.revision() == rev_before_resize &&
                  std::fabs(ctrl.viewState().pan_x - pan_x_after_drag) < 1e-4f &&
                  std::fabs(ctrl.viewState().pan_y - pan_y_after_drag) < 1e-4f &&
                  std::fabs(ctrl.viewState().zoom - zoom_after_drag) < 1e-4f);

  // newFromDefault starts a fresh initial-fit cycle even after a manual pan
  // on an earlier graph: it fits immediately to the measured viewport and
  // refits on subsequent resizes until manual view interaction.
  const std::string saved_yaml = ctrl.serializeCurrentYaml();
  ctrl.newFromDefault(cfg);
  expect_true("newFromDefault after manual pan fits immediately to measured size",
              allNodesInViewport(1100.0f, 220.0f));
  const uint64_t rev_before_new_resize = ctrl.revision();
  ctrl.setCanvasViewportSize(1280.0f, 320.0f);
  expect_true("resize after newFromDefault refits before manual view change",
              ctrl.revision() > rev_before_new_resize &&
                  allNodesInViewport(1280.0f, 320.0f));

  // openFromText starts a fresh initial-fit cycle even after a manual pan.
  ctrl.panCanvas(42.0f, -15.0f);
  expect_true("openFromText succeeds", ctrl.openFromText(saved_yaml));
  expect_true("openFromText after manual pan fits immediately to measured size",
              allNodesInViewport(1280.0f, 320.0f));
  const uint64_t rev_before_open_resize = ctrl.revision();
  ctrl.setCanvasViewportSize(1400.0f, 360.0f);
  expect_true("resize after openFromText refits before manual view change",
              ctrl.revision() > rev_before_open_resize &&
                  allNodesInViewport(1400.0f, 360.0f));

  // Verify manual pan before first real viewport measurement is also preserved.
  RenderGraphEditorController ctrl2;
  ctrl2.panCanvas(55.0f, -18.0f);
  const float pre_pan_x = ctrl2.viewState().pan_x;
  const float pre_pan_y = ctrl2.viewState().pan_y;
  const float pre_zoom = ctrl2.viewState().zoom;
  const uint64_t pre_rev = ctrl2.revision();
  ctrl2.setCanvasViewportSize(960.0f, 192.0f);
  expect_true("manual pan before first resize cancels pending initial fit",
              ctrl2.revision() == pre_rev &&
                  std::fabs(ctrl2.viewState().pan_x - pre_pan_x) < 1e-4f &&
                  std::fabs(ctrl2.viewState().pan_y - pre_pan_y) < 1e-4f &&
                  std::fabs(ctrl2.viewState().zoom - pre_zoom) < 1e-4f);
}

void testDefaultVolumetricFogConfigsValidateCleanly() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;

  for (bool use_hdr : {true, false}) {
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.use_deferred = true;
    cfg.enable_volumetric_fog = true;
    cfg.use_hdr_for_fog = use_hdr;
    ctrl.newFromDefault(cfg);
    expect_true(use_hdr ? "deferred volumetric fog HDR validates cleanly"
                        : "deferred volumetric fog non-HDR validates cleanly",
                !hasRenderGraphErrors(ctrl.editDiagnostics()));
  }

  // Adding an unwired viewport.fog_snapshot from the palette yields expected
  // MissingRequiredPort diagnostics for color_in and snapshot_out.
  MainRenderGraphConfig cfg{};
  cfg.width = 1280;
  cfg.height = 720;
  cfg.use_deferred = true;
  ctrl.newFromDefault(cfg);
  const std::string added = ctrl.addNode("viewport.fog_snapshot", 100.0f, 100.0f);
  expect_true("added unwired fog_snapshot node", !added.empty());
  bool saw_color_in = false;
  bool saw_snapshot_out = false;
  for (const auto& d : ctrl.editDiagnostics()) {
    if (d.code == RenderGraphDiagCode::MissingRequiredPort &&
        d.node_id == added) {
      if (d.message.find("color_in") != std::string::npos) {
        saw_color_in = true;
      }
      if (d.message.find("snapshot_out") != std::string::npos) {
        saw_snapshot_out = true;
      }
    }
  }
  expect_true("unwired fog_snapshot reports MissingRequiredPort color_in & snapshot_out",
              saw_color_in && saw_snapshot_out);
}

void testMinimumZoomLayoutAndSlintInvariants() {
  using namespace Blunder;
  RenderGraphEditorController ctrl;
  MainRenderGraphConfig cfg{};
  cfg.width = 1280;
  cfg.height = 720;
  cfg.use_deferred = true;
  cfg.enable_gpu_driven = true;
  cfg.enable_shadows = true;
  ctrl.newFromDefault(cfg);

  // At minimum zoom, all node dimensions scale by k_min_zoom and all ports lie on node bounds.
  ctrl.setZoom(RenderGraphEditorController::k_min_zoom);
  expect_true("zoom clamped to k_min_zoom",
              std::fabs(ctrl.viewState().zoom - RenderGraphEditorController::k_min_zoom) < 0.001f);

  std::vector<RenderGraphNodeLayout> nodes;
  std::vector<RenderGraphPortLayout> ports;
  std::vector<RenderGraphEdgeLayout> edges;
  ctrl.buildCanvasLayout(nodes, ports, edges);
  expect_true("min zoom layout has nodes", !nodes.empty());
  const float expected_w = 210.0f * RenderGraphEditorController::k_min_zoom;
  const float min_expected_h = 72.0f * RenderGraphEditorController::k_min_zoom;
  for (const auto& nl : nodes) {
    expect_true("min zoom node width scales by k_min_zoom",
                std::fabs(nl.screen_w - expected_w) < 0.05f);
    expect_true("min zoom node height respects floor",
                nl.screen_h >= min_expected_h - 0.05f);
    for (const auto& pl : ports) {
      if (pl.node_id != nl.node_id) continue;
      expect_true("min zoom port Y stays inside node bounds",
                  pl.screen_y >= nl.screen_y - 0.05f &&
                      pl.screen_y <= nl.screen_y + nl.screen_h + 0.05f);
      const float expected_x = pl.is_output ? (nl.screen_x + nl.screen_w) : nl.screen_x;
      expect_true("min zoom port X attaches to node edge",
                  std::fabs(pl.screen_x - expected_x) < 0.05f);
    }
  }

  // Undo/redo restores exact node set & selection after add/move/delete.
  const size_t initial_count = ctrl.asset().nodes.size();
  const std::string added = ctrl.addNode("CustomComputePass", 300.0f, 150.0f);
  expect_true("added node for undo check", !added.empty());
  ctrl.selectNode(added);
  ctrl.setNodeEditorPos(added, 420.0f, 210.0f, true);
  expect_true("delete added node", ctrl.deleteNode(added));
  expect_true("undo delete restores node", ctrl.undo() && ctrl.asset().findNode(added) != nullptr);
  expect_true("undo move restores pos", ctrl.undo());
  const RenderGraphNodeEntry* restored = ctrl.asset().findNode(added);
  expect_true("restored node at original pos",
              restored && std::fabs(restored->editor_pos[0] - 300.0f) < 0.05f &&
                  std::fabs(restored->editor_pos[1] - 150.0f) < 0.05f);
  expect_true("undo add restores count", ctrl.undo() && ctrl.asset().nodes.size() == initial_count);
  expect_true("redo add restores node", ctrl.redo() && ctrl.asset().findNode(added) != nullptr);

  // Source-level Slint layout, shortcut, and resizable splitter invariants.
  const std::filesystem::path repo_root =
      std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path();
  const std::filesystem::path rg_slint_path =
      repo_root / "engine" / "src" / "runtime" / "function" / "slint" /
      "render_graph_editor_panel.slint";
  std::ifstream in(rg_slint_path, std::ios::binary);
  std::ostringstream ss;
  ss << in.rdbuf();
  const std::string rg_slint = ss.str();
  expect_true("render_graph_editor_panel.slint readable", !rg_slint.empty());
  expect_true("rg panel declares canvas-zoom-scale",
              rg_slint.find("in property <float> canvas-zoom-scale: 1.0;") != std::string::npos);
  expect_true("rg node-rect clips content",
              rg_slint.find("node-rect := Rectangle {") != std::string::npos &&
                  rg_slint.find("clip: true;") != std::string::npos);
  expect_true("rg inspector removes hardcoded width: 298px",
              rg_slint.find("width: 298px;") == std::string::npos);
  expect_true("rg palette and inspector have draggable ew-resize splitters",
              rg_slint.find("rg-left-split-ta := TouchArea") != std::string::npos &&
                  rg_slint.find("rg-right-split-ta := TouchArea") != std::string::npos &&
                  rg_slint.find("MouseCursor.ew-resize") != std::string::npos);
  expect_true("rg panel wraps root in FocusScope and emits shortcut-focus-changed",
              rg_slint.find("rg-keys := FocusScope") != std::string::npos &&
                  rg_slint.find("callback shortcut-focus-changed(bool);") != std::string::npos);
}

}  // namespace

int main() {
  testDefaultGraphCreation();
  testAddAndDeleteNodesFromRegistry();
  testPortCompatibilityValidation();
  testConnectDisconnectAndAutoTransient();
  testParamShaderAndPushConstantEdits();
  testEditorPosDragCoalescingAndRoundTrip();
  testUndoRedoAndDirtyBaseline();
  testCompilerDiagnosticsAndFocus();
  testBidirectionalLiveSelectionSync();
  testHotReloadStatesAndReset();
  testCycleCheckIgnoresDisabledNodes();
  testUndefinedFormatAttachmentsAndTypedDstTransient();
  testResourceMediatedEdgesAndInPlacePortRewire();
  testRedoSanitizationUndoOverflowAndViewMath();
  testInitialViewportResizeAutoFitAndManualPanPreserved();
  testDefaultVolumetricFogConfigsValidateCleanly();
  testMinimumZoomLayoutAndSlintInvariants();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d FAIL\n", g_failures);
    return 1;
  }
  std::printf("render_graph_editor_controller_test OK\n");
  return 0;
}
