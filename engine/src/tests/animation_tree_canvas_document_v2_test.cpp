#include "runtime/function/editor/animation_tree_canvas_document.h"

#include "runtime/core/log/log_system.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/function/global/global_context.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset/asset_yaml.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_near(const char* label, float actual, float expected,
                 float eps = 1.0e-3f) {
  if (std::fabs(actual - expected) > eps) {
    std::fprintf(stderr, "FAIL %s: actual=%.6f expected=%.6f\n", label, actual,
                 expected);
    ++g_failures;
  }
}

using namespace Blunder;
namespace fs = std::filesystem;

void ensureLogger() {
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

void writeTextFile(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out << text;
}

struct TempProject {
  fs::path root;
  FileSystem file_system;

  TempProject() {
    ensureLogger();
    root = fs::temp_directory_path() /
           ("blunder_animtree_canvas_v2_" +
            std::to_string(
                static_cast<long long>(fs::file_time_type::clock::now()
                                           .time_since_epoch()
                                           .count())));
    fs::create_directories(root / "Assets" / "AnimationTrees");
    fs::create_directories(root / "Resources" / "AnimationTrees");
    FileSystemInitInfo info;
    info.project_root = root;
    file_system.initialize(info);
  }

  ~TempProject() {
    file_system.shutdown();
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

AnimationTreeCanvasDocument openEmptyDoc() {
  AnimationTreeCanvasDocument doc;
  AnimationTreeTopologyData empty;
  doc.openFromYaml("11111111-2222-3333-4444-555555555555",
                   "assets/AnimationTrees/test.animationtree.yaml",
                   "resources/AnimationTrees/test.animtree.yaml",
                   AssetYaml::serializeAnimationTreeTopologyData(empty));
  return doc;
}

void test_pipeline_nodes_and_base_selection_crud() {
  AnimationTreeCanvasDocument doc = openEmptyDoc();
  expect_true("add blend2", doc.addBlend2("Upper", "idle", "wave", 1.5f));
  expect_near("amount clamped", doc.topology().blend2_nodes[0].amount, 1.0f);
  expect_true("dup blend2 rejected", !doc.addBlend2("Upper", "a", "b", 0.0f));
  expect_true("set blend2 clips", doc.setBlend2Clips("Upper", "a", "b"));
  expect_true("set blend2 amount", doc.setBlend2Amount("Upper", 0.4f));
  expect_true("b2 filter on", doc.setBlend2BoneFilterEnabled("Upper", true));
  expect_true("b2 add spine", doc.addBlend2BoneFilterBone("Upper", "Spine"));
  expect_true("b2 add head", doc.addBlend2BoneFilterBone("Upper", "Head"));
  expect_true("b2 sorted",
              doc.topology().blend2_nodes[0].bone_filter[0] == "Head");
  expect_true("b2 remove head", doc.removeBlend2BoneFilterBone("Upper", "Head"));
  expect_true("b2 set filter",
              doc.setBlend2BoneFilter("Upper", {"B", "A", "B"}));
  expect_true("b2 dedup",
              doc.topology().blend2_nodes[0].bone_filter.size() == 2 &&
                  doc.topology().blend2_nodes[0].bone_filter[0] == "A");
  expect_true("b2 clear filter", doc.clearBlend2BoneFilter("Upper"));

  expect_true("base blend2", doc.setBaseBlend2("Upper"));
  expect_true("state using blend2", doc.addState("S", "blend2", "Upper"));
  expect_true("rename blend2", doc.renameBlend2("Upper", "UpperBody"));
  expect_true("base cascaded", doc.topology().base_blend2_node == "UpperBody");
  expect_true("state cascaded",
              doc.topology().states[0].blend_space_node == "UpperBody");
  expect_true("clear base", doc.clearBaseNode());
  expect_true("base empty", doc.topology().base_blend2_node.empty());
  expect_true("remove blend2", doc.removeBlend2("UpperBody"));
  expect_true("dependent blend2 state removed", doc.topology().states.empty());

  expect_true("oneshot set", doc.setOneShotClip("jump"));
  expect_true("oneshot clear", doc.clearOneShotClip());
  expect_true("add2 set", doc.setAdd2Clip("lean"));
  expect_true("add2 filter on", doc.setAdd2BoneFilterEnabled(true));
  expect_true("add2 add bone", doc.addAdd2BoneFilterBone("Neck"));
  expect_true("add2 remove bone", doc.removeAdd2BoneFilterBone("Neck"));
  expect_true("add2 clear", doc.clearAdd2Clip());
  expect_true("timeseek", doc.setTimeSeekExplicitElapse(true));
  expect_true("timeseek set", doc.topology().time_seek_explicit_elapse);
}

void test_state_machine_states_start_state_and_transitions_crud() {
  AnimationTreeCanvasDocument doc = openEmptyDoc();
  expect_true("add Idle", doc.addState("Idle", "clip", "idle"));
  expect_true("add Walk", doc.addState("Walk", "clip", "walk"));
  expect_true("add Run", doc.addState("Run", "clip", "run"));
  expect_true("bad kind rejected", !doc.addState("Bad", "unknown", "x"));
  expect_true("set start", doc.setStartState("Idle"));
  expect_true("rename Idle", doc.renameState("Idle", "Stand"));
  expect_true("start cascaded", doc.topology().start_state == "Stand");

  // Reject empty non-at_end edge
  AnimationTreeTopologyData::TransitionDef invalid_edge;
  invalid_edge.from_state = "Stand";
  invalid_edge.to_state = "Walk";
  expect_true("invalid edge rejected", !doc.addTransition(invalid_edge));

  // Valid at_end edge with empty conditions
  AnimationTreeTopologyData::TransitionDef e0;
  e0.from_state = "Stand";
  e0.to_state = "Walk";
  e0.at_end = true;
  e0.fade_duration = 0.2f;
  expect_true("add e0", doc.addTransition(e0));
  expect_true("cannot clear at_end when empty", !doc.setTransitionAtEnd(0, false));

  // Add condition -> now can clear at_end
  AnimationTreeTopologyData::TransitionConditionDef cond;
  cond.source = "treeParam";
  cond.param_name = "speed";
  cond.op = "gt";
  cond.float_operand = 0.5f;
  expect_true("add cond", doc.addTransitionCondition(0, cond));
  expect_true("clear at_end ok", doc.setTransitionAtEnd(0, false));
  expect_true("set fade", doc.setTransitionFadeDuration(0, 0.4f));
  expect_true("set priority", doc.setTransitionPriority(0, 5));
  expect_true("cannot remove last non-at_end cond",
              !doc.removeTransitionCondition(0, 0));

  AnimationTreeTopologyData::TransitionDef e1;
  e1.from_state = "Walk";
  e1.to_state = "Run";
  e1.at_end = true;
  expect_true("add e1", doc.addTransition(e1));
  expect_true("reorder", doc.reorderTransition(1, 0));
  expect_true("reordered first", doc.topology().transitions[0].to_state == "Run");

  // Remove state Run cascades transition removal
  expect_true("remove Run", doc.removeState("Run"));
  expect_true("only 1 edge left", doc.topology().transitions.size() == 1);
  expect_true("remove Stand clears start", doc.removeState("Stand"));
  expect_true("start cleared", doc.topology().start_state.empty());
  expect_true("edges cleared", doc.topology().transitions.empty());
}

void test_blendspace_1d_and_2d_full_crud_and_cascades() {
  AnimationTreeCanvasDocument doc = openEmptyDoc();
  expect_true("add bs1d", doc.addBlendSpace1D("Loco"));
  expect_true("bad bs1d range", !doc.setBlendSpace1DRange("Loco", 2.0f, 1.0f));
  expect_true("set bs1d range", doc.setBlendSpace1DRange("Loco", 0.0f, 5.0f));
  expect_true("set bs1d scalar", doc.setBlendSpace1DScalar("Loco", 1.5f));
  expect_true("add bs1d pt", doc.addBlendSpace1DPoint("Loco", "walk", 1.0f));
  expect_true("upd bs1d pt", doc.updateBlendSpace1DPoint("Loco", 0, "run", 2.0f));
  expect_true("mv bs1d pt", doc.moveBlendSpace1DPoint("Loco", 0, 3.0f));
  expect_true("bs1d pt moved",
              doc.topology().blend_spaces_1d[0].points[0].scalar == 3.0f);
  expect_true("base bs1d", doc.setBaseBlendSpace1D("Loco"));
  expect_true("enter bs1d crumb",
              doc.enterSubGraph(AnimationTreeSubGraphKind::BlendSpace1D, "Loco"));
  expect_true("add state A", doc.addState("A", "blendSpace1D", "Loco"));
  expect_true("add state B", doc.addState("B", "clip", "b"));

  AnimationTreeTopologyData::TransitionDef edge;
  edge.from_state = "A";
  edge.to_state = "B";
  edge.source = "blendSpace1DScalar";
  edge.param_name = "Loco";
  edge.op = "gt";
  edge.float_operand = 1.0f;
  expect_true("add bs1d cond edge", doc.addTransition(edge));

  expect_true("rename bs1d", doc.renameBlendSpace1D("Loco", "Move1D"));
  expect_true("base renamed", doc.topology().base_blend_space_node == "Move1D");
  expect_true("state renamed",
              doc.topology().states[0].blend_space_node == "Move1D");
  expect_true("edge renamed",
              doc.topology().transitions[0].param_name == "Move1D");
  expect_true("crumb renamed", doc.currentBreadcrumb().node_name == "Move1D");

  expect_true("remove bs1d", doc.removeBlendSpace1D("Move1D"));
  expect_true("base cleared", doc.topology().base_blend_space_node.empty());
  expect_true("dependent bs1d state removed",
              doc.topology().states.size() == 1 &&
                  doc.topology().states[0].name == "B");
  expect_true("edge pruned", doc.topology().transitions.empty());
  expect_true("crumb popped to root",
              doc.currentBreadcrumb().kind ==
                  AnimationTreeSubGraphKind::RootPipeline);

  // BlendSpace2D
  expect_true("add bs2d", doc.addBlendSpace2D("Strafe"));
  expect_true("bad bs2d range",
              !doc.setBlendSpace2DRange("Strafe", 1.0f, 0.0f, -1.0f, 1.0f));
  expect_true("set bs2d range",
              doc.setBlendSpace2DRange("Strafe", -2.0f, 2.0f, -3.0f, 3.0f));
  expect_true("set bs2d param", doc.setBlendSpace2DParam("Strafe", 0.5f, -0.5f));
  expect_true("add bs2d pt",
              doc.addBlendSpace2DPoint("Strafe", "walk_f", 0.0f, 1.0f));
  expect_true("mv bs2d pt",
              doc.moveBlendSpace2DPoint("Strafe", 0, 0.2f, 0.8f));
  expect_true("rename bs2d", doc.renameBlendSpace2D("Strafe", "Strafe2D"));
  expect_true("rm bs2d pt", doc.removeBlendSpace2DPoint("Strafe2D", 0));
  expect_true("rm bs2d", doc.removeBlendSpace2D("Strafe2D"));
}

void test_parameter_table_crud_bool_float_int_trigger() {
  AnimationTreeCanvasDocument doc = openEmptyDoc();
  expect_true("state A", doc.addState("A", "clip", "a"));
  expect_true("state B", doc.addState("B", "clip", "b"));
  expect_true("bool", doc.declareTreeParamBool("b", true));
  expect_true("float", doc.declareTreeParamFloat("f", 1.5f));
  expect_true("int", doc.declareTreeParamInt("i", 3));
  expect_true("trigger", doc.declareTreeParamTrigger("t"));
  expect_true("set int def", doc.setTreeParamIntDefault("i", 7));
  expect_true("wrong kind rejected", !doc.setTreeParamFloatDefault("i", 1.0f));

  AnimationTreeTopologyData::TransitionDef edge;
  edge.from_state = "A";
  edge.to_state = "B";
  edge.source = "treeParam";
  edge.param_name = "i";
  edge.op = "eq";
  edge.float_operand = 7.0f;
  expect_true("add edge", doc.addTransition(edge));

  expect_true("rename param", doc.renameTreeParam("i", "idx"));
  expect_true("edge param renamed",
              doc.topology().transitions[0].param_name == "idx");
  expect_true("change type to bool", doc.setTreeParamType("idx", "bool"));
  expect_true("edge switched to bool pred",
              doc.topology().transitions[0].conditions[0].is_bool_predicate);
  expect_true("change type to int", doc.setTreeParamType("idx", "int"));
  expect_true("edge switched to int pred",
              doc.topology().transitions[0].conditions[0].is_int_predicate);
  expect_true("remove param prunes edge", doc.removeTreeParam("idx"));
  expect_true("edge pruned", doc.topology().transitions.empty());
}

void test_undo_redo_dirty_baseline_history_cap_and_drag_coalescing() {
  TempProject project;
  AnimationTreeAssetDescriptor desc;
  desc.guid = "aaaaaaaa-0000-0000-0000-000000000001";
  desc.source = "resources/AnimationTrees/undo.animtree.yaml";
  writeTextFile(
      project.root / "Assets" / "AnimationTrees" / "undo.animationtree.yaml",
      std::string(AssetYaml::serializeAnimationTreeAssetDescriptor(desc).c_str()));
  writeTextFile(
      project.root / "Resources" / "AnimationTrees" / "undo.animtree.yaml",
      std::string(AssetYaml::serializeAnimationTreeTopologyData(
                      AnimationTreeTopologyData{})
                      .c_str()));

  AnimationTreeCanvasDocument doc;
  expect_true("open",
              doc.openFromDescriptorPath(
                  project.file_system,
                  "assets/AnimationTrees/undo.animationtree.yaml"));
  expect_true("clean initially", !doc.isDirty());
  expect_true("add state A", doc.addState("A", "clip", "a"));
  expect_true("dirty after add", doc.isDirty());
  expect_true("undo to clean baseline", doc.undo());
  expect_true("clean again", !doc.isDirty());
  expect_true("redo", doc.redo());
  expect_true("dirty after redo", doc.isDirty());
  expect_true("save", doc.save(project.file_system));
  expect_true("clean after save", !doc.isDirty());

  // Drag coalescing: 10 moves -> 1 undo entry
  expect_true("beginDrag", doc.beginDrag("Drag A"));
  for (int i = 1; i <= 10; ++i) {
    doc.setNodePosition("A", static_cast<float>(i * 10),
                        static_cast<float>(i * 5));
  }
  expect_true("endDrag", doc.endDrag());
  expect_true("undo depth incremented by 1", doc.undoDepth() == 2);
  expect_true("undo drag", doc.undo());
  expect_true("back at saved clean state", !doc.isDirty());

  // No-op drag commits 0 entries
  expect_true("begin noop drag", doc.beginDrag("Noop"));
  expect_true("end noop drag returns false", !doc.endDrag());
  expect_true("depth unchanged", doc.undoDepth() == 1);

  // cancelDrag reverts position and dirty state
  expect_true("begin cancel drag", doc.beginDrag("Cancel"));
  doc.setNodePosition("A", 999.0f, 888.0f);
  expect_true("dirty during drag", doc.isDirty());
  doc.cancelDrag();
  expect_true("clean after cancel", !doc.isDirty());
  expect_near("pos reverted x", doc.topology().canvas_layout[0].x, 0.0f);

  // History cap at 100
  for (int i = 0; i < 120; ++i) {
    doc.setNodePosition("A", static_cast<float>(i), 0.0f);
  }
  expect_true("capped at 100",
              doc.undoDepth() == AnimationTreeCanvasDocument::k_max_undo_depth);
}

void test_breadcrumb_navigation_and_auto_reconciliation() {
  AnimationTreeCanvasDocument doc = openEmptyDoc();
  expect_true("starts at root", doc.breadcrumbs().size() == 1 &&
                                    doc.currentBreadcrumb().kind ==
                                        AnimationTreeSubGraphKind::RootPipeline);
  expect_true("add bs1d", doc.addBlendSpace1D("Loco"));
  expect_true("reject missing bs1d",
              !doc.enterSubGraph(AnimationTreeSubGraphKind::BlendSpace1D,
                                 "Missing"));
  expect_true("enter SM",
              doc.enterSubGraph(AnimationTreeSubGraphKind::StateMachine));
  expect_true("enter Loco under SM",
              doc.enterSubGraph(AnimationTreeSubGraphKind::BlendSpace1D, "Loco"));
  expect_true("depth 3", doc.breadcrumbs().size() == 3);
  expect_true("pop", doc.popBreadcrumb());
  expect_true("at SM", doc.currentBreadcrumb().kind ==
                           AnimationTreeSubGraphKind::StateMachine);
  expect_true("re-enter Loco",
              doc.enterSubGraph(AnimationTreeSubGraphKind::BlendSpace1D, "Loco"));
  // Undo removes Loco -> breadcrumb auto-pops to SM
  expect_true("undo add bs1d", doc.undo());
  expect_true("reconciled to SM", doc.currentBreadcrumb().kind ==
                                      AnimationTreeSubGraphKind::StateMachine);
  expect_true("jump to root", doc.jumpToBreadcrumb(0));
  expect_true("depth 1", doc.breadcrumbs().size() == 1);
  doc.close();
  expect_true("closed clears crumbs", doc.breadcrumbs().empty());
}

void test_save_load_yaml_round_trip_all_slice1_features() {
  TempProject project;
  AnimationTreeAssetDescriptor desc;
  desc.guid = "bbbbbbbb-0000-0000-0000-000000000002";
  desc.source = "resources/AnimationTrees/full.animtree.yaml";
  writeTextFile(
      project.root / "Assets" / "AnimationTrees" / "full.animationtree.yaml",
      std::string(AssetYaml::serializeAnimationTreeAssetDescriptor(desc).c_str()));
  writeTextFile(
      project.root / "Resources" / "AnimationTrees" / "full.animtree.yaml",
      std::string(AssetYaml::serializeAnimationTreeTopologyData(
                      AnimationTreeTopologyData{})
                      .c_str()));

  AnimationTreeCanvasDocument doc;
  expect_true("open",
              doc.openFromDescriptorPath(
                  project.file_system,
                  "assets/AnimationTrees/full.animationtree.yaml"));
  expect_true("bs1d", doc.addBlendSpace1D("Move"));
  expect_true("bs1d range", doc.setBlendSpace1DRange("Move", -1.0f, 4.0f));
  expect_true("s1", doc.addState("Idle", "clip", "idle"));
  expect_true("s2", doc.addState("Walk", "clip", "walk"));
  expect_true("start", doc.setStartState("Idle"));
  expect_true("int", doc.declareTreeParamInt("step", 2));
  expect_true("trig", doc.declareTreeParamTrigger("fire"));
  AnimationTreeTopologyData::TransitionDef edge;
  edge.from_state = "Idle";
  edge.to_state = "Walk";
  edge.fade_duration = 0.25f;
  edge.at_end = true;
  AnimationTreeTopologyData::TransitionConditionDef c1;
  c1.source = "treeParam";
  c1.param_name = "step";
  c1.is_int_predicate = true;
  c1.op = "ge";
  c1.int_operand = 2;
  AnimationTreeTopologyData::TransitionConditionDef c2;
  c2.source = "treeParam";
  c2.param_name = "fire";
  c2.is_bool_predicate = true;
  c2.bool_operand = true;
  edge.conditions.push_back(c1);
  edge.conditions.push_back(c2);
  expect_true("edge", doc.addTransition(edge));
  expect_true("save", doc.save(project.file_system));
  expect_true("clean", !doc.isDirty());

  AnimationTreeCanvasDocument reopened;
  expect_true("reopen",
              reopened.openFromDescriptorPath(
                  project.file_system,
                  "assets/AnimationTrees/full.animationtree.yaml"));
  expect_true("reopen clean", !reopened.isDirty());
  expect_true("reopen start", reopened.topology().start_state == "Idle");
  expect_true("reopen edge count", reopened.topology().transitions.size() == 1);
  expect_near("reopen fade", reopened.topology().transitions[0].fade_duration,
              0.25f);
  expect_true("reopen at_end", reopened.topology().transitions[0].at_end);
  expect_true("reopen 2 conds",
              reopened.topology().transitions[0].conditions.size() == 2);
}

void test_review_fixes_wip_blend2_positions_rename_dedup_params_and_ranges() {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();

  // 1. WIP Blend2 with empty clips round-trips through YAML save/load.
  TempProject project;
  AnimationTreeAssetDescriptor desc;
  desc.guid = "cccccccc-0000-0000-0000-000000000003";
  desc.source = "resources/AnimationTrees/wip.animtree.yaml";
  writeTextFile(
      project.root / "Assets" / "AnimationTrees" / "wip.animationtree.yaml",
      std::string(AssetYaml::serializeAnimationTreeAssetDescriptor(desc).c_str()));
  writeTextFile(
      project.root / "Resources" / "AnimationTrees" / "wip.animtree.yaml",
      std::string(AssetYaml::serializeAnimationTreeTopologyData(
                      AnimationTreeTopologyData{})
                      .c_str()));

  AnimationTreeCanvasDocument doc;
  expect_true("wip open",
              doc.openFromDescriptorPath(
                  project.file_system,
                  "assets/AnimationTrees/wip.animationtree.yaml"));
  expect_true("add wip blend2", doc.addBlend2("DraftBlend"));
  expect_true("set blend2 nan amount", doc.setBlend2Amount("DraftBlend", nan));
  expect_near("blend2 nan sanitized", doc.topology().blend2_nodes[0].amount,
              0.0f);
  expect_true("save wip blend2", doc.save(project.file_system));

  AnimationTreeCanvasDocument reopened;
  expect_true("reopen wip blend2",
              reopened.openFromDescriptorPath(
                  project.file_system,
                  "assets/AnimationTrees/wip.animationtree.yaml"));
  expect_true("wip blend2 present",
              reopened.topology().blend2_nodes.size() == 1 &&
                  reopened.topology().blend2_nodes[0].node_name == "DraftBlend" &&
                  reopened.topology().blend2_nodes[0].clip_a.empty() &&
                  reopened.topology().blend2_nodes[0].clip_b.empty());

  // 2. NaN / +Inf fade_duration sanitized in setTransitionFadeDuration.
  expect_true("state A", doc.addState("A", "clip", "a"));
  expect_true("state B", doc.addState("B", "clip", "b"));
  AnimationTreeTopologyData::TransitionDef edge;
  edge.from_state = "A";
  edge.to_state = "B";
  edge.at_end = true;
  edge.fade_duration = nan;
  expect_true("add edge nan fade", doc.addTransition(edge));
  expect_near("add edge fade sanitized",
              doc.topology().transitions[0].fade_duration, 0.0f);
  expect_true("set fade inf", doc.setTransitionFadeDuration(0, inf));
  expect_near("inf fade sanitized", doc.topology().transitions[0].fade_duration,
              0.0f);

  // 3. setOneShotClip / setAdd2Clip preserve existing canvas positions.
  expect_true("set oneshot", doc.setOneShotClip("jump"));
  expect_true("move oneshot", doc.setNodePosition("OneShot", 120.0f, 45.0f));
  expect_true("change oneshot clip", doc.setOneShotClip("roll"));
  bool found_oneshot = false;
  for (const auto& layout : doc.topology().canvas_layout) {
    if (layout.node_id == "OneShot") {
      found_oneshot = true;
      expect_near("oneshot x preserved", layout.x, 120.0f);
      expect_near("oneshot y preserved", layout.y, 45.0f);
    }
  }
  expect_true("oneshot layout found", found_oneshot);

  expect_true("set add2", doc.setAdd2Clip("aim"));
  expect_true("move add2", doc.setNodePosition("Add2", 240.0f, -30.0f));
  expect_true("change add2 clip", doc.setAdd2Clip("lean"));
  bool found_add2 = false;
  for (const auto& layout : doc.topology().canvas_layout) {
    if (layout.node_id == "Add2") {
      found_add2 = true;
      expect_near("add2 x preserved", layout.x, 240.0f);
      expect_near("add2 y preserved", layout.y, -30.0f);
    }
  }
  expect_true("add2 layout found", found_add2);

  // 4. renameNodePositionInternal deduplicates stale target layout entry.
  expect_true("move A", doc.setNodePosition("A", 77.0f, 88.0f));
  expect_true("seed stale A2", doc.setNodePosition("A2", 1.0f, 2.0f));
  expect_true("rename A->A2", doc.renameState("A", "A2"));
  int a2_layout_count = 0;
  for (const auto& layout : doc.topology().canvas_layout) {
    if (layout.node_id == "A2") {
      ++a2_layout_count;
      expect_near("renamed layout x", layout.x, 77.0f);
      expect_near("renamed layout y", layout.y, 88.0f);
    }
  }
  expect_true("no duplicate A2 layout", a2_layout_count == 1);

  // 5. declareTreeParam* cascades predicate flags on referencing conditions.
  expect_true("declare float p", doc.declareTreeParamFloat("p", 2.5f));
  AnimationTreeTopologyData::TransitionConditionDef cond;
  cond.source = "treeParam";
  cond.param_name = "p";
  cond.op = "gt";
  cond.float_operand = 1.0f;
  expect_true("add cond p", doc.addTransitionCondition(0, cond));
  expect_true("setTreeParamType same kind keeps default",
              doc.setTreeParamType("p", "float"));
  expect_near("float default preserved",
              doc.topology().tree_params[0].float_default, 2.5f);

  expect_true("redeclare p as bool", doc.declareTreeParamBool("p", true));
  expect_true("cascaded bool pred",
              doc.topology().transitions[0].conditions[0].is_bool_predicate &&
                  !doc.topology().transitions[0].conditions[0].is_int_predicate);
  expect_true("redeclare p as int", doc.declareTreeParamInt("p", 3));
  expect_true("cascaded int pred",
              !doc.topology().transitions[0].conditions[0].is_bool_predicate &&
                  doc.topology().transitions[0].conditions[0].is_int_predicate);
  expect_true("redeclare p as trigger", doc.declareTreeParamTrigger("p"));
  expect_true("cascaded trigger bool pred",
              doc.topology().transitions[0].conditions[0].is_bool_predicate &&
                  !doc.topology().transitions[0].conditions[0].is_int_predicate);
  expect_true("redeclare p as float", doc.declareTreeParamFloat("p", 0.5f));
  expect_true("cascaded float pred",
              !doc.topology().transitions[0].conditions[0].is_bool_predicate &&
                  !doc.topology().transitions[0].conditions[0].is_int_predicate);

  // 6. YAML BlendSpace1D/2D inverted/non-finite ranges rejected on parse.
  const eastl::string bad_bs1d =
      "version: 1\n"
      "blend_spaces_1d:\n"
      "  - node_name: Bad1D\n"
      "    scalar: 0\n"
      "    min_scalar: 5\n"
      "    max_scalar: 1\n"
      "    points: []\n";
  AnimationTreeTopologyData bad_parsed;
  expect_true("reject inverted bs1d range yaml",
              !AssetYaml::parseAnimationTreeTopologyData(bad_bs1d, bad_parsed));
  const eastl::string bad_bs2d =
      "version: 1\n"
      "blend_spaces_2d:\n"
      "  - node_name: Bad2D\n"
      "    x: 0\n"
      "    y: 0\n"
      "    min_x: -1\n"
      "    max_x: 1\n"
      "    min_y: 2\n"
      "    max_y: 2\n"
      "    points: []\n";
  expect_true("reject degenerate bs2d range yaml",
              !AssetYaml::parseAnimationTreeTopologyData(bad_bs2d, bad_parsed));
}

void test_removing_referenced_blend_nodes_keeps_topology_applicable() {
  auto make_clip = [](const char* name) {
    AnimationClipData clip;
    clip.name = name;
    clip.duration = 1.0f;
    return clip;
  };

  AnimationPlayer player;
  AnimationTree tree;
  tree.bindAnimationPlayer(&player);
  player.setClipGuid("idle", "00000000-0000-0000-0000-000000001001");
  player.injectClipData("00000000-0000-0000-0000-000000001001",
                        make_clip("idle"));
  player.setClipGuid("walk", "00000000-0000-0000-0000-000000001002");
  player.injectClipData("00000000-0000-0000-0000-000000001002",
                        make_clip("walk"));

  AnimationTreeCanvasDocument doc = openEmptyDoc();
  expect_true("add clip state", doc.addState("Idle", "clip", "idle"));

  // BlendSpace1D referenced by a start state with an at_end transition.
  expect_true("add bs1d", doc.addBlendSpace1D("Move1D"));
  expect_true("add bs1d point", doc.addBlendSpace1DPoint("Move1D", "walk", 0.0f));
  expect_true("add bs1d state", doc.addState("S1D", "blendSpace1D", "Move1D"));
  expect_true("set start S1D", doc.setStartState("S1D"));
  expect_true("layout S1D", doc.setNodePosition("S1D", 10.0f, 20.0f));
  AnimationTreeTopologyData::TransitionDef e1;
  e1.from_state = "S1D";
  e1.to_state = "Idle";
  e1.at_end = true;
  expect_true("add e1", doc.addTransition(e1));

  // BlendSpace2D referenced by a state with an incoming at_end transition.
  expect_true("add bs2d", doc.addBlendSpace2D("Strafe2D"));
  expect_true("add bs2d point",
              doc.addBlendSpace2DPoint("Strafe2D", "walk", 0.0f, 0.0f));
  expect_true("add bs2d state", doc.addState("S2D", "blendSpace2D", "Strafe2D"));
  expect_true("layout S2D", doc.setNodePosition("S2D", 30.0f, 40.0f));
  AnimationTreeTopologyData::TransitionDef e2;
  e2.from_state = "Idle";
  e2.to_state = "S2D";
  e2.at_end = true;
  expect_true("add e2", doc.addTransition(e2));

  // Blend2 referenced by a state with an outgoing at_end transition.
  expect_true("add b2", doc.addBlend2("UpperB2", "idle", "walk", 0.5f));
  expect_true("add b2 state", doc.addState("SB2", "blend2", "UpperB2"));
  expect_true("layout SB2", doc.setNodePosition("SB2", 50.0f, 60.0f));
  AnimationTreeTopologyData::TransitionDef e3;
  e3.from_state = "SB2";
  e3.to_state = "Idle";
  e3.at_end = true;
  expect_true("add e3", doc.addTransition(e3));

  expect_true("initial apply ok", tree.applyTopologyData(doc.topology()));

  // Delete BlendSpace1D and verify topology stays applicable.
  expect_true("rm bs1d", doc.removeBlendSpace1D("Move1D"));
  expect_true("start cleared after S1D removed",
              doc.topology().start_state.empty());
  expect_true("apply after bs1d removal",
              tree.applyTopologyData(doc.topology()));
  expect_true("undo bs1d removal", doc.undo());
  expect_true("S1D restored on undo",
              doc.topology().start_state == "S1D");
  expect_true("re-rm bs1d", doc.removeBlendSpace1D("Move1D"));

  // Delete BlendSpace2D and verify topology stays applicable.
  expect_true("rm bs2d", doc.removeBlendSpace2D("Strafe2D"));
  expect_true("apply after bs2d removal",
              tree.applyTopologyData(doc.topology()));

  // Delete Blend2 and verify topology stays applicable.
  expect_true("rm b2", doc.removeBlend2("UpperB2"));
  expect_true("only Idle remains",
              doc.topology().states.size() == 1 &&
                  doc.topology().states[0].name == "Idle");
  expect_true("all dependent edges removed",
              doc.topology().transitions.empty());
  expect_true("apply after b2 removal",
              tree.applyTopologyData(doc.topology()));
}

}  // namespace

int main() {
  test_pipeline_nodes_and_base_selection_crud();
  test_state_machine_states_start_state_and_transitions_crud();
  test_blendspace_1d_and_2d_full_crud_and_cascades();
  test_parameter_table_crud_bool_float_int_trigger();
  test_undo_redo_dirty_baseline_history_cap_and_drag_coalescing();
  test_breadcrumb_navigation_and_auto_reconciliation();
  test_save_load_yaml_round_trip_all_slice1_features();
  test_review_fixes_wip_blend2_positions_rename_dedup_params_and_ranges();
  test_removing_referenced_blend_nodes_keeps_topology_applicable();
  const int failures = g_failures;
  Blunder::g_runtime_global_context.m_logger_system.reset();
  if (failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("animation_tree_canvas_document_v2_test OK\n");
  return 0;
}
