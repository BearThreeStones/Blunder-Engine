#include "runtime/function/editor/animation_tree_editor_controller.h"

#if defined(VK_VERSION_1_0)
#error "animation_tree_editor_controller_test must remain device-free (no Vulkan header)"
#endif

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "runtime/core/log/log_system.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/function/editor/animation_tree_canvas_document.h"
#include "runtime/function/global/global_context.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset/asset_yaml.h"

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_near(const char* label, float actual, float expected,
                 float eps = 1.0e-2f) {
  if (std::fabs(actual - expected) > eps) {
    std::fprintf(stderr, "FAIL %s: actual=%.6f expected=%.6f\n", label,
                 static_cast<double>(actual), static_cast<double>(expected));
    ++g_failures;
  }
}

using namespace Blunder;

const char* k_rich_topology_yaml =
    "version: 2\n"
    "start_state: Idle\n"
    "oneshot_clip: action_wave\n"
    "add2_clip: additive_breathe\n"
    "time_seek_explicit_elapse: true\n"
    "blend_spaces_1d:\n"
    "  - node_name: Loco1D\n"
    "    scalar: 0.0\n"
    "    min_scalar: 0.0\n"
    "    max_scalar: 10.0\n"
    "    points:\n"
    "      - clip_name: idle_clip\n"
    "        scalar: 0.0\n"
    "      - clip_name: run_clip\n"
    "        scalar: 10.0\n"
    "blend_spaces_2d:\n"
    "  - node_name: Strafe2D\n"
    "    x: 0.0\n"
    "    y: 0.0\n"
    "    min_x: -1.0\n"
    "    max_x: 1.0\n"
    "    min_y: -1.0\n"
    "    max_y: 1.0\n"
    "    points:\n"
    "      - clip_name: idle_clip\n"
    "        x: 0.0\n"
    "        y: 0.0\n"
    "      - clip_name: walk_clip\n"
    "        x: 0.0\n"
    "        y: 1.0\n"
    "      - clip_name: run_clip\n"
    "        x: 1.0\n"
    "        y: 0.0\n"
    "blend2_nodes:\n"
    "  - node_name: UpperBlend\n"
    "    clip_a: idle_clip\n"
    "    clip_b: walk_clip\n"
    "    amount: 0.25\n"
    "    bone_filter_enabled: false\n"
    "    bone_filter: []\n"
    "states:\n"
    "  - name: Idle\n"
    "    kind: clip\n"
    "    clip_name: idle_clip\n"
    "  - name: Walk\n"
    "    kind: blendSpace1D\n"
    "    blend_space_node: Loco1D\n"
    "  - name: Strafe\n"
    "    kind: blendSpace2D\n"
    "    blend_space_node: Strafe2D\n"
    "  - name: Upper\n"
    "    kind: blend2\n"
    "    blend_space_node: UpperBlend\n"
    "  - name: Run\n"
    "    kind: clip\n"
    "    clip_name: run_clip\n"
    "tree_params:\n"
    "  - name: speed\n"
    "    kind: float\n"
    "    float_default: 0.0\n"
    "  - name: grounded\n"
    "    kind: bool\n"
    "    bool_default: true\n"
    "  - name: gear\n"
    "    kind: int\n"
    "    int_default: 0\n"
    "  - name: jump\n"
    "    kind: trigger\n"
    "transitions:\n"
    "  - from_state: Idle\n"
    "    to_state: Walk\n"
    "    fade_duration: 0.25\n"
    "    at_end: false\n"
    "    priority: 1\n"
    "    conditions:\n"
    "      - source: treeParam\n"
    "        param_name: speed\n"
    "        op: gt\n"
    "        float_operand: 0.5\n"
    "      - source: treeParam\n"
    "        param_name: grounded\n"
    "        is_bool_predicate: true\n"
    "        op: eq\n"
    "        bool_operand: true\n"
    "  - from_state: Walk\n"
    "    to_state: Idle\n"
    "    fade_duration: 0.15\n"
    "    at_end: false\n"
    "    priority: 0\n"
    "    conditions:\n"
    "      - source: treeParam\n"
    "        param_name: speed\n"
    "        op: le\n"
    "        float_operand: 0.5\n"
    "  - from_state: Idle\n"
    "    to_state: Run\n"
    "    fade_duration: 0.10\n"
    "    at_end: false\n"
    "    priority: 2\n"
    "    conditions:\n"
    "      - source: treeParam\n"
    "        param_name: jump\n"
    "        is_bool_predicate: true\n"
    "        op: eq\n"
    "        bool_operand: true\n";

AnimationClipData makeClip(const char* name, float duration, float tx) {
  AnimationClipData clip;
  clip.name = name;
  clip.duration = duration;
  AnimationTrack track;
  track.bone = "Root";
  track.channel = AnimationChannel::Translation;
  track.interpolation = AnimationInterpolation::Linear;
  AnimationKeyframe k0;
  k0.time = 0.0f;
  k0.value = {tx, 0.0f, 0.0f};
  AnimationKeyframe k1;
  k1.time = duration;
  k1.value = {tx, 0.0f, 0.0f};
  track.keys.push_back(k0);
  track.keys.push_back(k1);
  clip.tracks.push_back(track);
  return clip;
}

struct Rig {
  ObjectId id{k_invalid_object_id};
  Skeleton* skeleton{nullptr};
  AnimationPlayer* player{nullptr};
  AnimationTree* tree{nullptr};

  Rig() {
    ObjectDB::clear();
    id = ObjectDB::create();
    Object* obj = ObjectDB::get(id);
    skeleton = obj->ensureSkeleton();
    player = obj->ensureAnimationPlayer();
    tree = obj->ensureAnimationTree();
    skeleton->addBone("Root", -1);
    skeleton->setBoneInverseBind(0, Mat4(1.0f));
    skeleton->resetPoseToRest();
    tree->bindAnimationPlayer(player);
    tree->bindSamplingSkeleton(skeleton);
  }

  ~Rig() {
    ObjectDB::destroy(id);
    ObjectDB::clear();
  }

  void addClip(const char* name, const char* guid, float duration, float tx) {
    player->setClipGuid(name, guid);
    player->injectClipData(guid, makeClip(name, duration, tx));
  }
};

const AnimationTreeProjectedNode* findProjectedNode(
    const AnimationTreeCanvasLayout& layout, const char* node_id) {
  for (const auto& n : layout.nodes) {
    if (n.node_id == node_id) return &n;
  }
  return nullptr;
}

void test_viewport_pan_zoom_fit_reset_and_grid() {
  AnimationTreeCanvasDocument doc;
  expect_true("vp open", doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
  AnimationTreeEditorController ctrl(&doc);
  ctrl.setViewportSize(960.0f, 540.0f);

  float sx = 0.0f, sy = 0.0f, wx = 0.0f, wy = 0.0f;
  ctrl.worldToScreen(123.0f, 45.0f, sx, sy);
  ctrl.screenToWorld(sx, sy, wx, wy);
  expect_near("roundtrip wx", wx, 123.0f);
  expect_near("roundtrip wy", wy, 45.0f);

  ctrl.panByScreenDelta(25.0f, -15.0f);
  expect_near("pan x", ctrl.viewState().pan_x,
              AnimationTreeEditorController::k_default_pan_x + 25.0f);
  expect_near("pan y", ctrl.viewState().pan_y,
              AnimationTreeEditorController::k_default_pan_y - 15.0f);

  // Cursor world invariance under zoomAtCursor.
  const float cx = 420.0f, cy = 210.0f;
  float before_wx = 0.0f, before_wy = 0.0f;
  ctrl.screenToWorld(cx, cy, before_wx, before_wy);
  ctrl.zoomAtCursor(1.0f, cx, cy);
  float after_wx = 0.0f, after_wy = 0.0f;
  ctrl.screenToWorld(cx, cy, after_wx, after_wy);
  expect_near("zoom cursor wx invariant", after_wx, before_wx);
  expect_near("zoom cursor wy invariant", after_wy, before_wy);

  // Zoom clamping.
  for (int i = 0; i < 40; ++i) {
    ctrl.zoomAtCursor(1.0f, cx, cy);
  }
  expect_near("zoom clamped max", ctrl.viewState().zoom,
              AnimationTreeEditorController::k_max_zoom);
  for (int i = 0; i < 80; ++i) {
    ctrl.zoomAtCursor(-1.0f, cx, cy);
  }
  expect_near("zoom clamped min", ctrl.viewState().zoom,
              AnimationTreeEditorController::k_min_zoom);

  // Adaptive grid step when zoomed out.
  const auto grid_min = ctrl.buildGridMetrics();
  expect_true("grid minor non-empty", !grid_min.minor_svg_commands.empty());
  expect_true("grid major non-empty", !grid_min.major_svg_commands.empty());
  expect_true("grid adaptive step grew", grid_min.minor_step_world > 24.0f);

  ctrl.fitToView();
  expect_true("fit zoom valid",
              ctrl.viewState().zoom >=
                      AnimationTreeEditorController::k_min_zoom &&
                  ctrl.viewState().zoom <= 1.35f);

  ctrl.resetView();
  expect_near("reset zoom", ctrl.viewState().zoom, 1.0f);
  expect_near("reset pan_x", ctrl.viewState().pan_x,
              AnimationTreeEditorController::k_default_pan_x);
  expect_near("reset pan_y", ctrl.viewState().pan_y,
              AnimationTreeEditorController::k_default_pan_y);
}

void test_root_and_subgraph_projection_and_breadcrumb_drilldown() {
  AnimationTreeCanvasDocument doc;
  expect_true("proj open", doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
  AnimationTreeEditorController ctrl(&doc);
  ctrl.setViewportSize(1024.0f, 600.0f);

  const auto root = ctrl.buildCanvasLayout();
  expect_true("root kind",
              root.sub_graph_kind == AnimationTreeSubGraphKind::RootPipeline);
  expect_true("has StateMachine node",
              findProjectedNode(root, "StateMachine") != nullptr);
  expect_true("has Loco1D node", findProjectedNode(root, "Loco1D") != nullptr);
  expect_true("has Strafe2D node",
              findProjectedNode(root, "Strafe2D") != nullptr);
  expect_true("has UpperBlend node",
              findProjectedNode(root, "UpperBlend") != nullptr);
  expect_true("has OneShot node", findProjectedNode(root, "OneShot") != nullptr);
  expect_true("has Add2 node", findProjectedNode(root, "Add2") != nullptr);
  expect_true("has TimeSeek node",
              findProjectedNode(root, "TimeSeek") != nullptr);
  expect_true("has Output node", findProjectedNode(root, "Output") != nullptr);
  expect_true("root pipeline edges", root.edges.size() == 4);
  expect_true("root edge svg", !root.edges[0].svg_commands.empty() &&
                                   !root.edges[0].arrow_svg_commands.empty());

  // Drill into StateMachine.
  expect_true("drill SM", ctrl.onNodeDoubleClicked("StateMachine"));
  const auto sm = ctrl.buildCanvasLayout();
  expect_true("sm kind",
              sm.sub_graph_kind == AnimationTreeSubGraphKind::StateMachine);
  expect_true("sm breadcrumb count", sm.breadcrumbs.size() == 2);
  const auto* idle = findProjectedNode(sm, "Idle");
  expect_true("idle node exists", idle != nullptr);
  expect_true("idle is start", idle && idle->is_start_state);
  expect_true("sm edges count", sm.edges.size() == 3);

  // Bidirectional bowing check (Idle->Walk vs Walk->Idle must differ).
  const AnimationTreeProjectedEdge* e_iw = nullptr;
  const AnimationTreeProjectedEdge* e_wi = nullptr;
  for (const auto& e : sm.edges) {
    if (e.from_node_id == "Idle" && e.to_node_id == "Walk") e_iw = &e;
    if (e.from_node_id == "Walk" && e.to_node_id == "Idle") e_wi = &e;
  }
  expect_true("both bidirectional edges present",
              e_iw != nullptr && e_wi != nullptr);
  if (e_iw && e_wi) {
    expect_true("bidirectional midpoints differ",
                std::fabs(e_iw->mid_y - e_wi->mid_y) > 1.0f);
    expect_true("fade badge formatted", e_iw->fade_badge == "0.25s");
    expect_true("multi-cond label formatted",
                e_iw->label.find("speed") != eastl::string::npos &&
                    e_iw->label.find("grounded") != eastl::string::npos);
  }

  // Drill into BlendSpace1D state.
  expect_true("drill BS1D", ctrl.onNodeDoubleClicked("Walk"));
  const auto bs1 = ctrl.buildCanvasLayout();
  expect_true("bs1 kind",
              bs1.sub_graph_kind == AnimationTreeSubGraphKind::BlendSpace1D);
  expect_true("bs1 overlay visible",
              bs1.blend_space_overlay.visible && !bs1.blend_space_overlay.is_2d);
  expect_true("bs1 points projected", bs1.nodes.size() == 2);
  expect_true("bs1 breadcrumb depth 3", bs1.breadcrumbs.size() == 3);

  expect_true("nav up to SM", ctrl.navigateUp());
  expect_true("drill BS2D", ctrl.onNodeDoubleClicked("Strafe"));
  const auto bs2 = ctrl.buildCanvasLayout();
  expect_true("bs2 kind",
              bs2.sub_graph_kind == AnimationTreeSubGraphKind::BlendSpace2D);
  expect_true("bs2 overlay 2d",
              bs2.blend_space_overlay.visible && bs2.blend_space_overlay.is_2d);
  expect_true("bs2 points projected", bs2.nodes.size() == 3);

  expect_true("nav up to SM again", ctrl.navigateUp());
  expect_true("drill Blend2", ctrl.onNodeDoubleClicked("Upper"));
  const auto b2 = ctrl.buildCanvasLayout();
  expect_true("b2 kind", b2.sub_graph_kind == AnimationTreeSubGraphKind::Blend2);
  expect_true("b2 4 nodes", b2.nodes.size() == 4);
  expect_true("b2 3 edges", b2.edges.size() == 3);

  expect_true("jump root breadcrumb", ctrl.jumpToBreadcrumb(0));
  expect_true("back at root",
              ctrl.buildCanvasLayout().sub_graph_kind ==
                  AnimationTreeSubGraphKind::RootPipeline);
}

void test_node_drag_coalescing_undo_redo_and_crud() {
  AnimationTreeCanvasDocument doc;
  expect_true("crud open", doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
  AnimationTreeEditorController ctrl(&doc);
  expect_true("clean initially", !doc.isDirty());

  // Coalesced drag -> exactly 1 undo entry.
  expect_true("begin drag", ctrl.beginNodeDrag("StateMachine"));
  expect_true("drag delta 1", ctrl.updateNodeDragDelta("StateMachine", 20.0f, 10.0f));
  expect_true("drag delta 2", ctrl.updateNodeDragDelta("StateMachine", 60.0f, 30.0f));
  expect_true("end drag", ctrl.endNodeDrag("StateMachine"));
  expect_true("coalesced undo depth == 1", doc.undoDepth() == 1);
  expect_true("dirty after drag", doc.isDirty());

  // Cancel drag -> restores position, 0 new undo entries.
  const auto after_drag = findProjectedNode(ctrl.buildCanvasLayout(), "StateMachine");
  const float saved_x = after_drag ? after_drag->world_x : 0.0f;
  expect_true("begin cancel drag", ctrl.beginNodeDrag("StateMachine"));
  expect_true("update cancel drag",
              ctrl.updateNodeDragDelta("StateMachine", 100.0f, 100.0f));
  ctrl.cancelNodeDrag();
  expect_true("cancel undo depth unchanged", doc.undoDepth() == 1);
  const auto after_cancel = findProjectedNode(ctrl.buildCanvasLayout(), "StateMachine");
  expect_near("cancel restored x", after_cancel ? after_cancel->world_x : -1.0f,
              saved_x);

  expect_true("undo drag", ctrl.undo());
  expect_true("clean after undo", !doc.isDirty());
  expect_true("redo drag", ctrl.redo());
  expect_true("dirty after redo", doc.isDirty());

  // Create, rename, delete in RootPipeline.
  eastl::string created_id;
  expect_true("create bs1d",
              ctrl.createNodeInCurrentGraph("BlendSpace1D", 120.0f, 220.0f, &created_id));
  expect_true("bs1d selected",
              ctrl.selection().kind == AnimationTreeSelectionKind::BlendSpace1D &&
                  ctrl.selection().primary_id == created_id);
  expect_true("rename bs1d", ctrl.renameSelectedNode("Dash1D"));
  expect_true("selection tracks rename", ctrl.selection().primary_id == "Dash1D");
  expect_true("delete bs1d", ctrl.deleteSelected());
  expect_true("selection reconciled to root",
              ctrl.selection().kind == AnimationTreeSelectionKind::Root);

  // StateMachine state CRUD + BlendSpace point drag coalescing.
  expect_true("enter SM", ctrl.onNodeDoubleClicked("StateMachine"));
  eastl::string st_id;
  expect_true("create state",
              ctrl.createNodeInCurrentGraph("StateClip", 200.0f, 200.0f, &st_id));
  expect_true("rename state", ctrl.renameSelectedNode("Jump"));
  expect_true("set start state", ctrl.setSelectedStateAsStart());
  expect_true("start updated", doc.topology().start_state == "Jump");
  expect_true("delete state", ctrl.deleteSelected());

  // Drill into BS1D and drag point 0 coalesced.
  expect_true("enter BS1D", ctrl.onNodeDoubleClicked("Walk"));
  const size_t depth_before_pt = doc.undoDepth();
  expect_true("begin pt drag", ctrl.beginNodeDrag("pt:0"));
  expect_true("move pt 1", ctrl.updateNodeDragDelta("pt:0", 50.0f, 0.0f));
  expect_true("move pt 2", ctrl.updateNodeDragDelta("pt:0", 140.0f, 0.0f));
  expect_true("end pt drag", ctrl.endNodeDrag("pt:0"));
  expect_true("pt drag coalesced 1 undo", doc.undoDepth() == depth_before_pt + 1);
  expect_true("pt 0 scalar increased",
              doc.topology().blend_spaces_1d[0].points[0].scalar > 0.5f);
}

void test_port_wiring_disconnect_and_transition_creation() {
  AnimationTreeCanvasDocument doc;
  expect_true("wire open", doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
  AnimationTreeEditorController ctrl(&doc);

  // RootPipeline: Pose output -> Output input sets base node.
  AnimationTreePortRef bs_out{"Loco1D", "Pose", true, AnimationTreePortType::Pose};
  AnimationTreePortRef out_in{"Output", "Pose", false, AnimationTreePortType::Pose};
  AnimationTreePortRef bad_self{"Output", "Pose", true, AnimationTreePortType::Pose};
  AnimationTreePortRef bad_dir{"Strafe2D", "Pose", true, AnimationTreePortType::Pose};
  AnimationTreePortRef bad_type{"Idle", "In", false, AnimationTreePortType::Transition};

  expect_true("reject same direction", !ctrl.canConnectPorts(bs_out, bad_dir));
  expect_true("reject type mismatch", !ctrl.canConnectPorts(bs_out, bad_type));
  expect_true("reject self loop", !ctrl.canConnectPorts(out_in, bad_self));

  ctrl.beginPortWire(bs_out, 100.0f, 100.0f);
  ctrl.updatePortWirePointer(300.0f, 150.0f);
  float wx = 0.0f, wy = 0.0f, ww = 0.0f, wh = 0.0f;
  eastl::string cmd;
  expect_true("pending wire svg", ctrl.buildPendingWireSvg(wx, wy, ww, wh, cmd) && !cmd.empty());
  expect_true("complete root wire", ctrl.completePortWire(out_in));
  expect_true("base set to Loco1D", doc.topology().base_blend_space_node == "Loco1D");
  expect_true("disconnect clears base", ctrl.disconnectPort(out_in));
  expect_true("base cleared", doc.topology().base_blend_space_node.empty());

  // StateMachine: wiring creates transition and selects it.
  expect_true("enter SM for wire", ctrl.onNodeDoubleClicked("StateMachine"));
  const size_t before_tr = doc.topology().transitions.size();
  AnimationTreePortRef idle_out{"Idle", "Out", true, AnimationTreePortType::Transition};
  AnimationTreePortRef upper_in{"Upper", "In", false, AnimationTreePortType::Transition};
  ctrl.beginPortWire(idle_out, 10.0f, 10.0f);
  expect_true("complete SM wire", ctrl.completePortWire(upper_in));
  expect_true("transition added", doc.topology().transitions.size() == before_tr + 1);
  expect_true("new transition selected",
              ctrl.selection().kind == AnimationTreeSelectionKind::Transition);
  expect_true("delete selected transition", ctrl.deleteSelected());
  expect_true("transition count restored", doc.topology().transitions.size() == before_tr);
}

void test_dual_track_inspector_sync_and_live_hot_apply() {
  Rig rig;
  rig.addClip("idle_clip", "00000000-0000-0000-0000-000000000201", 1.0f, 0.0f);
  rig.addClip("walk_clip", "00000000-0000-0000-0000-000000000202", 1.0f, 5.0f);
  rig.addClip("run_clip", "00000000-0000-0000-0000-000000000203", 1.0f, 12.0f);
  rig.addClip("action_wave", "00000000-0000-0000-0000-000000000204", 1.0f, 3.0f);
  rig.addClip("additive_breathe", "00000000-0000-0000-0000-000000000205", 1.0f, 1.0f);

  AnimationTreeCanvasDocument doc;
  expect_true("insp open", doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
  AnimationTreeEditorController ctrl(&doc);
  expect_true("initial hot apply", ctrl.hotApplyToLiveTree(rig.tree));
  rig.tree->setActive(true);
  rig.tree->start("Idle");

  // Select transition & edit fade + at_end via Inspector -> hot-applies.
  ctrl.selectTransition(0);
  auto im = ctrl.buildInspectorModel();
  expect_true("insp transition kind",
              im.selection_kind == AnimationTreeSelectionKind::Transition);
  expect_near("insp fade initial", im.fade_duration, 0.25f);
  expect_true("insp set fade", ctrl.inspectorSetTransitionFade(0, 0.40f, rig.tree));
  expect_true("insp set at_end", ctrl.inspectorSetTransitionAtEnd(0, true, rig.tree));
  expect_true("hot apply ok", ctrl.lastHotApplyOk());
  expect_true("live state preserved", rig.tree->getCurrentStateName() == "Idle");

  // Add condition -> canvas edge label updates immediately.
  AnimationTreeTopologyData::TransitionConditionDef extra;
  extra.source = "treeParam";
  extra.param_name = "gear";
  extra.is_int_predicate = true;
  extra.op = "ge";
  extra.int_operand = 2;
  expect_true("add cond", ctrl.inspectorAddTransitionCondition(0, extra, rig.tree));
  expect_true("enter SM check label", ctrl.onNodeDoubleClicked("StateMachine"));
  const auto sm = ctrl.buildCanvasLayout();
  expect_true("canvas label reflects inspector edits",
              sm.edges[0].fade_badge == "0.40s" &&
                  sm.edges[0].label.find("[AtEnd]") != eastl::string::npos &&
                  sm.edges[0].label.find("gear") != eastl::string::npos);

  // Parameter CRUD + dual-track YAML replace.
  expect_true("add param", ctrl.inspectorAddParam("sprint", "bool", rig.tree));
  expect_true("rename param", ctrl.inspectorRenameParam("sprint", "is_sprinting", rig.tree));
  expect_true("set param type", ctrl.inspectorSetParamType("is_sprinting", "float", rig.tree));
  expect_true("set param float default",
              ctrl.inspectorSetParamFloatDefault("is_sprinting", 2.5f, rig.tree));

  const eastl::string exported = doc.exportTopologyYaml();
  expect_true("yaml replace roundtrip",
              ctrl.inspectorReplaceTopologyYaml(exported, rig.tree));
  expect_true("quick edit on root", ctrl.jumpToBreadcrumb(0));
  ctrl.selectNode("OneShot");
  expect_true("quick edit oneshot", ctrl.inspectorApplyQuickEdit("run_clip", rig.tree));
  expect_true("oneshot updated", doc.topology().oneshot_clip == "run_clip");
}

void test_live_inspector_overlays_parameter_scrubbing_and_viewport_pose() {
  Rig rig;
  rig.addClip("idle_clip", "00000000-0000-0000-0000-000000000301", 2.0f, 0.0f);
  rig.addClip("walk_clip", "00000000-0000-0000-0000-000000000302", 2.0f, 10.0f);
  rig.addClip("run_clip", "00000000-0000-0000-0000-000000000303", 2.0f, 20.0f);
  rig.addClip("action_wave", "00000000-0000-0000-0000-000000000304", 1.0f, 5.0f);
  rig.addClip("additive_breathe", "00000000-0000-0000-0000-000000000305", 1.0f, 1.0f);

  AnimationTreeCanvasDocument doc;
  expect_true("live open", doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
  AnimationTreeEditorController ctrl(&doc);
  expect_true("live hot apply", ctrl.hotApplyToLiveTree(rig.tree));
  rig.tree->setActive(true);
  rig.tree->start("Idle");
  rig.tree->advance(0.5f);
  rig.tree->sampleBoundSkeleton();
  ctrl.updateLiveSnapshot(rig.tree, rig.id, "Actor");

  expect_true("live online", ctrl.isLiveOnline());
  expect_true("enter SM live", ctrl.onNodeDoubleClicked("StateMachine"));
  auto sm = ctrl.buildCanvasLayout();
  const auto* idle = findProjectedNode(sm, "Idle");
  expect_true("Idle live_active", idle && idle->live_active && idle->live_progress > 0.1f);
  const float x_idle = rig.skeleton->getBonePoseLocal(0).translation.x;
  expect_near("skeleton sampled idle x", x_idle, 0.0f, 0.05f);

  // Scrub parameter float + force travel with crossfade overlay.
  expect_true("scrub float", ctrl.scrubParamFloat(rig.tree, "speed", 1.2f));
  expect_true("scrub bool", ctrl.scrubParamBool(rig.tree, "grounded", true));
  expect_true("scrub int", ctrl.scrubParamInt(rig.tree, "gear", 3));
  expect_true("force travel crossfade", ctrl.forceTravelState(rig.tree, "Run", 0.5f));
  rig.tree->advance(0.25f);
  rig.tree->sampleBoundSkeleton();
  ctrl.updateLiveSnapshot(rig.tree, rig.id, "Actor");
  sm = ctrl.buildCanvasLayout();

  bool found_cf_edge = false;
  for (const auto& e : sm.edges) {
    if (e.live_active_crossfade && e.from_node_id == "Idle" &&
        e.to_node_id == "Run") {
      found_cf_edge = true;
    }
  }
  expect_true("crossfade overlay active",
              ctrl.liveSnapshot().crossfade.in_crossfade && found_cf_edge);
  const float x_mid = rig.skeleton->getBonePoseLocal(0).translation.x;
  expect_true("skeleton moved during crossfade", x_mid > 1.0f);

  // Trigger scrub & OneShot pulse.
  expect_true("fire trigger", ctrl.fireParamTrigger(rig.tree, "jump"));
  expect_true("fire oneshot", ctrl.fireOneShot(rig.tree, "action_wave"));
  expect_true("jump back root for oneshot", ctrl.jumpToBreadcrumb(0));
  const auto root_live = ctrl.buildCanvasLayout();
  const auto* os_node = findProjectedNode(root_live, "OneShot");
  expect_true("oneshot pulse active", os_node && os_node->live_pulse);

  // BlendSpace1D live cursor + pointer scrub.
  expect_true("enter SM then BS1D",
              ctrl.onNodeDoubleClicked("StateMachine") &&
                  ctrl.onNodeDoubleClicked("Walk"));
  expect_true("scrub bs1d direct", ctrl.scrubBlendSpace1D(rig.tree, "Loco1D", 5.0f));
  auto bs1 = ctrl.buildCanvasLayout();
  expect_true("bs1 has live cursor", bs1.blend_space_overlay.has_live_cursor);
  expect_near("bs1 cursor val", bs1.blend_space_overlay.live_cursor_val_x, 5.0f);
  float mid_sx = 0.0f, mid_sy = 0.0f;
  ctrl.worldToScreen(AnimationTreeEditorController::k_bs1d_domain_x1, 170.0f,
                     mid_sx, mid_sy);
  expect_true("scrub bs1d pointer",
              ctrl.scrubBlendSpaceCanvasPointer(rig.tree, mid_sx, mid_sy));
  bs1 = ctrl.buildCanvasLayout();
  expect_near("bs1 cursor moved to max", bs1.blend_space_overlay.live_cursor_val_x,
              10.0f, 0.2f);
}

void test_offline_fallback_and_pinned_vs_follow_binding() {
  AnimationTreeCanvasDocument doc;
  expect_true("off open", doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
  AnimationTreeEditorController ctrl(&doc);

  ctrl.pinLiveTarget(42, "PinnedActor");
  expect_true("pinned mode",
              ctrl.liveBindMode() == AnimationTreeLiveBindMode::PinnedTarget &&
                  ctrl.pinnedTargetId() == 42);
  ctrl.unpinLiveTarget();
  expect_true("follow mode",
              ctrl.liveBindMode() == AnimationTreeLiveBindMode::FollowSelection &&
                  ctrl.pinnedTargetId() == k_invalid_object_id);

  ctrl.updateLiveSnapshot(nullptr, k_invalid_object_id, {});
  expect_true("offline valid==false", !ctrl.isLiveOnline());
  expect_true("offline scrub bool", !ctrl.scrubParamBool(nullptr, "b", true));
  expect_true("offline scrub float", !ctrl.scrubParamFloat(nullptr, "f", 1.0f));
  expect_true("offline scrub int", !ctrl.scrubParamInt(nullptr, "i", 1));
  expect_true("offline trigger", !ctrl.fireParamTrigger(nullptr, "t"));
  expect_true("offline bs1d", !ctrl.scrubBlendSpace1D(nullptr, "Loco1D", 1.0f));
  expect_true("offline bs2d",
              !ctrl.scrubBlendSpace2D(nullptr, "Strafe2D", 0.5f, 0.5f));
  expect_true("offline oneshot", !ctrl.fireOneShot(nullptr, "action_wave"));
  expect_true("offline travel", !ctrl.forceTravelState(nullptr, "Idle", 0.1f));

  // Offline authoring still works cleanly.
  expect_true("offline create node",
              ctrl.createNodeInCurrentGraph("BlendSpace1D", 80.0f, 240.0f));
  for (const auto& n : ctrl.buildCanvasLayout().nodes) {
    expect_true("node live_active false offline", !n.live_active && !n.live_pulse);
  }
}

void test_save_roundtrip_yaml_and_dirty_baseline() {
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
  const std::filesystem::path tmp =
      std::filesystem::temp_directory_path() / "blunder_anim_tree_s2_test";
  std::error_code ec;
  std::filesystem::remove_all(tmp, ec);
  std::filesystem::create_directories(tmp / "assets" / "anim", ec);

  const std::filesystem::path desc_abs =
      tmp / "assets" / "anim" / "loco.animationtree.yaml";
  const std::filesystem::path body_abs =
      tmp / "assets" / "anim" / "loco.animtree.yaml";
  {
    AnimationTreeAssetDescriptor desc;
    desc.guid = "11111111-2222-3333-4444-555555555555";
    desc.source = "assets/anim/loco.animtree.yaml";
    const eastl::string desc_yaml =
        AssetYaml::serializeAnimationTreeAssetDescriptor(desc);
    std::ofstream d(desc_abs, std::ios::binary);
    d.write(desc_yaml.data(), static_cast<std::streamsize>(desc_yaml.size()));
    std::ofstream b(body_abs, std::ios::binary);
    b << k_rich_topology_yaml;
  }

  FileSystemInitInfo fs_info;
  fs_info.project_root = tmp;
  fs_info.assets_subdir = "assets";
  FileSystem fs;
  fs.initialize(fs_info);

  AnimationTreeCanvasDocument doc;
  expect_true("fs open",
              doc.openFromDescriptorPath(fs, "assets/anim/loco.animationtree.yaml"));
  AnimationTreeEditorController ctrl(&doc);
  expect_true("clean on open", !doc.isDirty());

  expect_true("drag SM", ctrl.beginNodeDrag("StateMachine"));
  expect_true("move SM", ctrl.updateNodeDragDelta("StateMachine", 80.0f, 40.0f));
  expect_true("end SM drag", ctrl.endNodeDrag("StateMachine"));
  expect_true("add bs1d", ctrl.createNodeInCurrentGraph("BlendSpace1D", 150.0f, 260.0f));
  expect_true("edit transition fade", ctrl.inspectorSetTransitionFade(0, 0.35f));
  expect_true("dirty before save", doc.isDirty());

  expect_true("save ok", ctrl.save(fs));
  expect_true("clean after save", !doc.isDirty());

  AnimationTreeCanvasDocument reopened;
  expect_true("reopen ok",
              reopened.openFromDescriptorPath(
                  fs, "assets/anim/loco.animationtree.yaml"));
  expect_true("roundtrip equality", reopened.topology() == doc.topology());
  expect_near("saved fade persisted",
              reopened.topology().transitions[0].fade_duration, 0.35f);

  std::filesystem::remove_all(tmp, ec);
}

void test_stage3b_regressions() {
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }

  // C4: Untitled in-memory document must have empty paths and refuse Save.
  {
    const std::filesystem::path tmp =
        std::filesystem::temp_directory_path() / "blunder_anim_tree_s3b_c4";
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);
    std::filesystem::create_directories(tmp / "assets", ec);

    FileSystemInitInfo fs_info;
    fs_info.project_root = tmp;
    fs_info.assets_subdir = "assets";
    FileSystem fs;
    fs.initialize(fs_info);

    AnimationTreeCanvasDocument doc;
    AnimationTreeEditorController ctrl(&doc);
    expect_true("c4 create untitled", ctrl.createNewInMemoryDocument("Untitled"));
    expect_true("c4 empty descriptor path", doc.descriptorPath().empty());
    expect_true("c4 empty topology path", doc.topologyPath().empty());
    expect_true("c4 create node dirty",
                ctrl.createNodeInCurrentGraph("BlendSpace1D", 100.0f, 200.0f));
    expect_true("c4 doc dirty", doc.isDirty());
    expect_true("c4 save rejected", !ctrl.save(fs));
    expect_true("c4 no orphan Untitled file",
                !std::filesystem::exists(tmp / "Untitled", ec));

    std::filesystem::remove_all(tmp, ec);
  }

  // I4: RootPipeline base edge precedence matches runtime even when states non-empty.
  {
    AnimationTreeCanvasDocument doc;
    expect_true("i4 open", doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
    expect_true("i4 states non-empty", !doc.topology().states.empty());
    AnimationTreeEditorController ctrl(&doc);

    auto find_base_from = [](const AnimationTreeCanvasLayout& layout) -> eastl::string {
      for (const auto& e : layout.edges) {
        if (!e.is_transition && e.label == "Base") {
          return e.from_node_id;
        }
      }
      return {};
    };

    expect_true("i4 default base is StateMachine",
                find_base_from(ctrl.buildCanvasLayout()) == "StateMachine" &&
                    ctrl.buildInspectorModel().base_node_summary ==
                        "StateMachine");
    expect_true("i4 set base bs1d", doc.setBaseBlendSpace1D("Loco1D"));
    expect_true("i4 base edge is Loco1D with non-empty states",
                find_base_from(ctrl.buildCanvasLayout()) == "Loco1D" &&
                    ctrl.buildInspectorModel().base_node_summary ==
                        "BlendSpace1D: Loco1D");
    expect_true("i4 set base bs2d", doc.setBaseBlendSpace2D("Strafe2D"));
    expect_true("i4 base edge is Strafe2D with non-empty states",
                find_base_from(ctrl.buildCanvasLayout()) == "Strafe2D" &&
                    ctrl.buildInspectorModel().base_node_summary ==
                        "BlendSpace2D: Strafe2D");
    expect_true("i4 add blend2", doc.addBlend2("UpperB2", "idle_clip", "run_clip", 0.5f));
    expect_true("i4 set base blend2", doc.setBaseBlend2("UpperB2"));
    expect_true("i4 base edge is UpperB2 with non-empty states",
                find_base_from(ctrl.buildCanvasLayout()) == "UpperB2" &&
                    ctrl.buildInspectorModel().base_node_summary ==
                        "Blend2: UpperB2");
  }

  // I5: createNodeInCurrentGraph commits exactly 1 atomic Undo entry.
  {
    AnimationTreeCanvasDocument doc;
    AnimationTreeEditorController ctrl(&doc);
    expect_true("i5 new doc", ctrl.createNewInMemoryDocument("Untitled"));

    const size_t before_root = doc.undoDepth();
    eastl::string bs_id;
    expect_true("i5 create bs1d",
                ctrl.createNodeInCurrentGraph("BlendSpace1D", 140.0f, 220.0f, &bs_id));
    expect_true("i5 bs1d single undo entry", doc.undoDepth() == before_root + 1);
    expect_true("i5 single undo removes bs1d",
                ctrl.undo() && doc.topology().blend_spaces_1d.empty());

    expect_true("i5 enter SM", ctrl.onNodeDoubleClicked("StateMachine"));
    const size_t before_sm = doc.undoDepth();
    eastl::string st_id;
    expect_true("i5 create StateBlend1D",
                ctrl.createNodeInCurrentGraph("StateBlend1D", 200.0f, 150.0f, &st_id));
    expect_true("i5 StateBlend1D single undo entry",
                doc.undoDepth() == before_sm + 1);
    expect_true("i5 state and backing bs1d exist",
                doc.topology().states.size() == 1 &&
                    doc.topology().blend_spaces_1d.size() == 1 &&
                    doc.topology().start_state == st_id);
    expect_true("i5 single undo reverts all of StateBlend1D",
                ctrl.undo() && doc.topology().states.empty() &&
                    doc.topology().blend_spaces_1d.empty() &&
                    doc.topology().start_state.empty());
  }

  // I6: Sub-graph navigation cancels active node drag cleanly.
  {
    AnimationTreeCanvasDocument doc;
    expect_true("i6 open", doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
    AnimationTreeEditorController ctrl(&doc);

    expect_true("i6 begin drag SM", ctrl.beginNodeDrag("StateMachine"));
    expect_true("i6 move SM", ctrl.updateNodeDragDelta("StateMachine", 120.0f, 90.0f));
    expect_true("i6 dragging active", ctrl.isDragging() && doc.isDragging());
    expect_true("i6 drill into SM", ctrl.onNodeDoubleClicked("StateMachine"));
    expect_true("i6 drag cancelled on drill-down",
                !ctrl.isDragging() && !doc.isDragging());

    expect_true("i6 begin drag Idle", ctrl.beginNodeDrag("Idle"));
    expect_true("i6 move Idle", ctrl.updateNodeDragDelta("Idle", 50.0f, 50.0f));
    expect_true("i6 navigateUp", ctrl.navigateUp());
    expect_true("i6 drag cancelled on navigateUp",
                !ctrl.isDragging() && !doc.isDragging());

    expect_true("i6 re-enter SM", ctrl.onNodeDoubleClicked("StateMachine"));
    expect_true("i6 begin drag Idle 2", ctrl.beginNodeDrag("Idle"));
    expect_true("i6 jumpToBreadcrumb root", ctrl.jumpToBreadcrumb(0));
    expect_true("i6 drag cancelled on jumpToBreadcrumb",
                !ctrl.isDragging() && !doc.isDragging());
  }

  // I8: Legacy v1 flat transition conditions surface in Inspector model.
  {
    const char* k_v1_flat_yaml =
        "version: 1\n"
        "start_state: Idle\n"
        "states:\n"
        "  - name: Idle\n"
        "    kind: clip\n"
        "    clip_name: idle_clip\n"
        "  - name: Run\n"
        "    kind: clip\n"
        "    clip_name: run_clip\n"
        "transitions:\n"
        "  - from_state: Idle\n"
        "    to_state: Run\n"
        "    fade_duration: 0.2\n"
        "    source: treeParam\n"
        "    param_name: speed\n"
        "    op: gt\n"
        "    float_operand: 1.5\n"
        "  - from_state: Run\n"
        "    to_state: Idle\n"
        "    fade_duration: 0.2\n"
        "    source: add2Weight\n"
        "    op: le\n"
        "    float_operand: 0.1\n";
    AnimationTreeCanvasDocument doc;
    expect_true("i8 open v1", doc.openFromYaml("g", "d", "t", k_v1_flat_yaml));
    AnimationTreeEditorController ctrl(&doc);
    ctrl.selectTransition(0);
    auto insp0 = ctrl.buildInspectorModel();
    expect_true("i8 flat param condition surfaced",
                insp0.conditions.size() == 1 &&
                    insp0.conditions[0].param_name == "speed" &&
                    insp0.conditions[0].op == "gt");
    expect_near("i8 flat param operand", insp0.conditions[0].float_operand, 1.5f);

    ctrl.selectTransition(1);
    auto insp1 = ctrl.buildInspectorModel();
    expect_true("i8 flat add2Weight condition surfaced",
                insp1.conditions.size() == 1 &&
                    insp1.conditions[0].source == "add2Weight" &&
                    insp1.conditions[0].op == "le");
  }

  // I9: inspectorApplyQuickEdit validates numbers with end_ptr and isfinite.
  {
    AnimationTreeCanvasDocument doc;
    expect_true("i9 open", doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
    expect_true("i9 add blend2", doc.addBlend2("B2", "idle_clip", "run_clip", 0.4f));
    AnimationTreeEditorController ctrl(&doc);

    ctrl.selectNode("Loco1D");
    expect_true("i9 reject abc bs1d", !ctrl.inspectorApplyQuickEdit("abc"));
    expect_true("i9 reject nan bs1d", !ctrl.inspectorApplyQuickEdit("nan"));
    expect_true("i9 reject inf bs1d", !ctrl.inspectorApplyQuickEdit("inf"));
    expect_true("i9 reject trailing garbage bs1d", !ctrl.inspectorApplyQuickEdit("2.5abc"));
    expect_near("i9 bs1d unchanged", doc.topology().blend_spaces_1d[0].scalar, 0.0f);
    expect_true("i9 accept valid bs1d", ctrl.inspectorApplyQuickEdit(" 3.25 "));
    expect_near("i9 bs1d updated", doc.topology().blend_spaces_1d[0].scalar, 3.25f);

    ctrl.selectNode("Strafe2D");
    expect_true("i9 reject nan bs2d", !ctrl.inspectorApplyQuickEdit("nan, 0.5"));
    expect_true("i9 reject inf bs2d", !ctrl.inspectorApplyQuickEdit("0.5, inf"));
    expect_true("i9 reject abc bs2d", !ctrl.inspectorApplyQuickEdit("0.5, abc"));
    expect_true("i9 accept valid bs2d", ctrl.inspectorApplyQuickEdit("0.25, -0.5"));
    expect_near("i9 bs2d x updated", doc.topology().blend_spaces_2d[0].x, 0.25f);
    expect_near("i9 bs2d y updated", doc.topology().blend_spaces_2d[0].y, -0.5f);

    ctrl.selectNode("B2");
    expect_true("i9 reject bad blend2", !ctrl.inspectorApplyQuickEdit("oops"));
    expect_true("i9 B2 at index 1",
                doc.topology().blend2_nodes.size() >= 2 &&
                    doc.topology().blend2_nodes[1].node_name == "B2");
    expect_near("i9 blend2 unchanged", doc.topology().blend2_nodes[1].amount, 0.4f);

    ctrl.selectTransition(0);
    const float orig_fade = doc.topology().transitions[0].fade_duration;
    expect_true("i9 reject nan transition fade", !ctrl.inspectorApplyQuickEdit("nan"));
    expect_near("i9 transition fade unchanged",
                doc.topology().transitions[0].fade_duration, orig_fade);
  }
}

void test_singleton_add_actions_do_not_overwrite_existing() {
  // Existing authored singletons must reject add actions without mutating
  // clips, dirty state, or pushing spurious Undo entries.
  {
    AnimationTreeCanvasDocument doc;
    expect_true("singleton open rich",
                doc.openFromYaml("g", "d", "t", k_rich_topology_yaml));
    AnimationTreeEditorController ctrl(&doc);
    const size_t initial_undo = doc.undoDepth();
    expect_true("singleton starts clean", !doc.isDirty());

    eastl::string created_id;
    expect_true("reject duplicate OneShot",
                !ctrl.createNodeInCurrentGraph("OneShot", 10.0f, 20.0f,
                                               &created_id));
    expect_true("OneShot clip preserved",
                doc.topology().oneshot_clip == "action_wave");
    expect_true("OneShot created_id untouched", created_id.empty());
    expect_true("OneShot no undo pushed", doc.undoDepth() == initial_undo);
    expect_true("OneShot stays clean", !doc.isDirty());

    expect_true("reject duplicate Add2",
                !ctrl.createNodeInCurrentGraph("Add2", 30.0f, 40.0f,
                                               &created_id));
    expect_true("Add2 clip preserved",
                doc.topology().add2_clip == "additive_breathe");
    expect_true("Add2 created_id untouched", created_id.empty());
    expect_true("Add2 no undo pushed", doc.undoDepth() == initial_undo);
    expect_true("Add2 stays clean", !doc.isDirty());

    expect_true("reject duplicate TimeSeek",
                !ctrl.createNodeInCurrentGraph("TimeSeek", 50.0f, 60.0f,
                                               &created_id));
    expect_true("TimeSeek preserved",
                doc.topology().time_seek_explicit_elapse);
    expect_true("TimeSeek created_id untouched", created_id.empty());
    expect_true("TimeSeek no undo pushed", doc.undoDepth() == initial_undo);
    expect_true("TimeSeek stays clean", !doc.isDirty());
  }

  // Fresh document allows creating each singleton once, then rejects repeats.
  {
    AnimationTreeCanvasDocument doc;
    AnimationTreeEditorController ctrl(&doc);
    expect_true("singleton new doc", ctrl.createNewInMemoryDocument("Untitled"));

    expect_true("create OneShot once",
                ctrl.createNodeInCurrentGraph("OneShot", 310.0f, 40.0f));
    expect_true("edit OneShot clip",
                ctrl.inspectorSetOneShotClip("authored_wave"));
    const size_t undo_after_oneshot = doc.undoDepth();
    expect_true("reject second OneShot",
                !ctrl.createNodeInCurrentGraph("OneShot", 400.0f, 80.0f));
    expect_true("authored OneShot clip preserved",
                doc.topology().oneshot_clip == "authored_wave");
    expect_true("second OneShot no undo",
                doc.undoDepth() == undo_after_oneshot);

    expect_true("create Add2 once",
                ctrl.createNodeInCurrentGraph("Add2", 540.0f, 40.0f));
    expect_true("edit Add2 clip",
                ctrl.inspectorSetAdd2Clip("authored_additive"));
    const size_t undo_after_add2 = doc.undoDepth();
    expect_true("reject second Add2",
                !ctrl.createNodeInCurrentGraph("Add2", 620.0f, 80.0f));
    expect_true("authored Add2 clip preserved",
                doc.topology().add2_clip == "authored_additive");
    expect_true("second Add2 no undo", doc.undoDepth() == undo_after_add2);

    expect_true("create TimeSeek once",
                ctrl.createNodeInCurrentGraph("TimeSeek", 760.0f, 40.0f));
    const size_t undo_after_timeseek = doc.undoDepth();
    expect_true("reject second TimeSeek",
                !ctrl.createNodeInCurrentGraph("TimeSeek", 840.0f, 80.0f));
    expect_true("second TimeSeek no undo",
                doc.undoDepth() == undo_after_timeseek);
  }
}

}  // namespace

int main() {
  test_viewport_pan_zoom_fit_reset_and_grid();
  test_root_and_subgraph_projection_and_breadcrumb_drilldown();
  test_node_drag_coalescing_undo_redo_and_crud();
  test_port_wiring_disconnect_and_transition_creation();
  test_dual_track_inspector_sync_and_live_hot_apply();
  test_live_inspector_overlays_parameter_scrubbing_and_viewport_pose();
  test_offline_fallback_and_pinned_vs_follow_binding();
  test_save_roundtrip_yaml_and_dirty_baseline();
  test_stage3b_regressions();
  test_singleton_add_actions_do_not_overwrite_existing();
  Blunder::g_runtime_global_context.m_logger_system.reset();
  if (g_failures != 0) {
    std::fprintf(stderr, "TOTAL FAILURES: %d\n", g_failures);
    return 1;
  }
  std::printf("animation_tree_editor_controller_test PASSED\n");
  return 0;
}
