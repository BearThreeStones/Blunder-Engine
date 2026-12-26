#include "runtime/core/log/log_system.h"
#include "runtime/core/math/coordinate_system.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/core/reflection/lifecycle.h"
#include "runtime/function/editor/animation_clip_anatomy.h"
#include "runtime/function/editor/animation_clip_binding_ops.h"
#include "runtime/function/editor/animation_clip_document.h"
#include "runtime/function/editor/animation_clip_editor_controller.h"
#include "runtime/function/editor/animation_clip_resolve.h"
#include "runtime/function/editor/animation_preview_controller.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset/asset_descriptor.h"
#include "runtime/resource/asset/asset_yaml.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/asset_registry/asset_registry.h"

#include "EASTL/shared_ptr.h"
#include "EASTL/utility.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <string>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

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
    std::fprintf(stderr, "FAIL %s: actual=%.6f expected=%.6f (eps=%.6f)\n",
                 label, static_cast<double>(actual),
                 static_cast<double>(expected), static_cast<double>(eps));
    ++g_failures;
  }
}

struct ScopedLogger {
  bool owned = false;
  ScopedLogger() {
    if (!Blunder::g_runtime_global_context.m_logger_system) {
      Blunder::g_runtime_global_context.m_logger_system =
          eastl::make_shared<Blunder::LogSystem>();
      owned = true;
    }
  }
  ~ScopedLogger() {
    if (owned) {
      Blunder::g_runtime_global_context.m_logger_system.reset();
    }
  }
};

struct TempProjectDirGuard {
  std::filesystem::path path;

  explicit TempProjectDirGuard(const char* tag) {
    static std::atomic<uint64_t> s_seq{0};
    const uint64_t seq = ++s_seq;
#ifdef _WIN32
    const unsigned long pid = static_cast<unsigned long>(_getpid());
#else
    const unsigned long pid = static_cast<unsigned long>(getpid());
#endif
    const auto ticks = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    const std::string dir_name = "blunder_anim_s3_" + std::string(tag) + "_" +
                                 std::to_string(pid) + "_" +
                                 std::to_string(ticks) + "_" +
                                 std::to_string(seq);
    std::error_code ec;
    path = std::filesystem::temp_directory_path() / dir_name;
    std::filesystem::remove_all(path, ec);
    std::filesystem::create_directories(path / "Assets" / "Animations", ec);
    std::filesystem::create_directories(
        path / "Resources" / "Animations" / "Hero", ec);
  }

  ~TempProjectDirGuard() {
    if (!path.empty()) {
      std::error_code ec;
      std::filesystem::remove_all(path, ec);
    }
  }

  TempProjectDirGuard(const TempProjectDirGuard&) = delete;
  TempProjectDirGuard& operator=(const TempProjectDirGuard&) = delete;
};

Blunder::AnimationClipData makeSampleEngineClip() {
  using namespace Blunder;
  AnimationClipData clip;
  clip.name = "Idle";
  clip.duration = 2.0f;
  clip.coordinate_space = AnimationClipCoordinateSpace::EngineZUp;

  AnimationTrack pos_track;
  pos_track.bone = "Hips";
  pos_track.channel = AnimationChannel::Translation;
  pos_track.interpolation = AnimationInterpolation::Linear;
  pos_track.keys.push_back(AnimationKeyframe{0.0f, {0.0f, 0.0f, 0.0f}});
  pos_track.keys.push_back(AnimationKeyframe{0.5f, {1.0f, 0.0f, 0.0f}});
  pos_track.keys.push_back(AnimationKeyframe{1.5f, {2.0f, 0.0f, 0.0f}});
  clip.tracks.push_back(pos_track);

  AnimationTrack rot_track;
  rot_track.bone = "Arm_L";
  rot_track.channel = AnimationChannel::Rotation;
  rot_track.interpolation = AnimationInterpolation::Linear;
  rot_track.keys.push_back(AnimationKeyframe{0.0f, {0.0f, 0.0f, 0.0f, 1.0f}});
  clip.tracks.push_back(rot_track);

  AnimationMethodKey ev0;
  ev0.name = "Footstep";
  ev0.time = 0.25f;
  ev0.args = {1.0f};
  clip.method_keys.push_back(ev0);

  AnimationMethodKey ev1;
  ev1.name = "Whoosh";
  ev1.time = 1.0f;
  ev1.args = {0.5f, 2.0f};
  clip.method_keys.push_back(ev1);

  return clip;
}

void test_trs_keyframe_crud_and_value_edits() {
  using namespace Blunder;
  AnimationClipEditorController ctrl;
  ctrl.document().openInMemory("11111111-1111-1111-1111-111111111111",
                               "assets/Animations/Idle.anim.asset",
                               makeSampleEngineClip(),
                               AnimationClipOriginKind::InMemoryEditable);

  // Add Position key and edit Vec3.
  ctrl.setSnapEnabled(false);
  expect_true("add TRS key",
              ctrl.addTrsKeyframeAtTime("Hips", AnimationChannel::Translation,
                                        1.0f));
  expect_true("selection is TRS",
              ctrl.selection().kind == AnimationClipSelectionKind::TrsKeyframe);
  expect_true("added key sorted at index 2", ctrl.selection().key_index == 2);
  expect_true("edit position vec3", ctrl.editSelectedVec3(Vec3(3.0f, 4.0f, 5.0f)));
  const AnimationTrack* pos =
      ctrl.document().findTrack("Hips", AnimationChannel::Translation);
  expect_true("pos track exists", pos != nullptr);
  if (pos != nullptr) {
    expect_near("pos x", pos->keys[2].value[0], 3.0f);
    expect_near("pos y", pos->keys[2].value[1], 4.0f);
    expect_near("pos z", pos->keys[2].value[2], 5.0f);
  }

  // Toggle interpolation Constant <-> Linear only.
  expect_true("set Constant",
              ctrl.setSelectedTrackInterpolation(
                  AnimationInterpolation::Constant));
  expect_true("track is Constant",
              ctrl.document()
                      .findTrack("Hips", AnimationChannel::Translation)
                      ->interpolation == AnimationInterpolation::Constant);

  // Scale track creation & edit.
  expect_true("add Scale key",
              ctrl.addTrsKeyframeAtTime("Hips", AnimationChannel::Scale, 0.2f));
  expect_true("edit scale vec3", ctrl.editSelectedVec3(Vec3(1.5f, 2.0f, 0.5f)));
  const AnimationTrack* scl =
      ctrl.document().findTrack("Hips", AnimationChannel::Scale);
  expect_true("scale track exists", scl != nullptr);
  if (scl != nullptr) {
    expect_near("scale y", scl->keys[0].value[1], 2.0f);
  }

  // Rotation quaternion normalization & zero/NaN guards.
  expect_true("select rot key",
              ctrl.selectTrsKeyframe("Arm_L", AnimationChannel::Rotation, 0));
  expect_true("edit non-unit quat",
              ctrl.editSelectedRotationQuat(Quat(2.0f, 0.0f, 2.0f, 0.0f)));
  const AnimationTrack* rot =
      ctrl.document().findTrack("Arm_L", AnimationChannel::Rotation);
  expect_true("rot track exists", rot != nullptr);
  if (rot != nullptr) {
    const float qx = rot->keys[0].value[0];
    const float qy = rot->keys[0].value[1];
    const float qz = rot->keys[0].value[2];
    const float qw = rot->keys[0].value[3];
    const float len = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
    expect_near("quat normalized to unit length", len, 1.0f, 1.0e-4f);
  }

  // Zero-length quat falls back to identity.
  expect_true("edit zero quat",
              ctrl.editSelectedRotationQuat(Quat(0.0f, 0.0f, 0.0f, 0.0f)));
  if (rot != nullptr) {
    expect_near("zero quat fallback w", rot->keys[0].value[3], 1.0f, 1.0e-4f);
  }

  // NaN quat rejected.
  const float nan = std::numeric_limits<float>::quiet_NaN();
  expect_true("reject NaN quat",
              !ctrl.editSelectedRotationQuat(Quat(nan, 0.0f, 0.0f, 0.0f)));

  // Euler degrees round-trip and mode switch non-destructiveness.
  const Vec3 euler_in(15.0f, -25.0f, 40.0f);
  expect_true("edit euler degrees",
              ctrl.editSelectedRotationEulerDegrees(euler_in));
  const eastl::vector<float> saved_q = rot->keys[0].value;
  ctrl.setRotationEditMode(AnimationRotationEditMode::QuaternionXYZW);
  ctrl.setRotationEditMode(AnimationRotationEditMode::EulerDegrees);
  expect_true("mode switch preserves stored quat",
              rot->keys[0].value == saved_q);
  const Quat q_rt(saved_q[3], saved_q[0], saved_q[1], saved_q[2]);
  const Vec3 euler_out = SceneSerializer::rotationToEulerDegrees(q_rt);
  expect_near("euler x roundtrip", euler_out.x, euler_in.x, 0.1f);
  expect_near("euler y roundtrip", euler_out.y, euler_in.y, 0.1f);
  expect_near("euler z roundtrip", euler_out.z, euler_in.z, 0.1f);

  // Delete selected keyframe.
  expect_true("delete selected rot key", ctrl.deleteSelected());
  expect_true("selection cleared after delete",
              ctrl.selection().kind == AnimationClipSelectionKind::None);
  expect_true("rot track now empty", rot->keys.empty());
}

void test_time_clamping_sorting_and_duration_expansion() {
  using namespace Blunder;
  AnimationClipEditorController ctrl;
  ctrl.setSnapEnabled(false);
  ctrl.document().openInMemory("22222222-2222-2222-2222-222222222222",
                               "assets/Animations/Sort.anim.asset",
                               makeSampleEngineClip(),
                               AnimationClipOriginKind::InMemoryEditable);

  // Negative time clamps to 0.
  expect_true("select key 1",
              ctrl.selectTrsKeyframe("Hips", AnimationChannel::Translation, 1));
  expect_true("edit negative time", ctrl.editSelectedTime(-2.5f));
  const AnimationTrack* pos =
      ctrl.document().findTrack("Hips", AnimationChannel::Translation);
  expect_near("clamped negative time to 0", pos->keys[0].time, 0.0f);

  // Drag key 0 past 0.5 and 1.5 and past duration (2.0 -> 3.2).
  expect_true("begin drag key 0",
              ctrl.beginTrsKeyframeDrag("Hips", AnimationChannel::Translation, 0));
  expect_true("drag move to 1.0", ctrl.updateKeyDrag(1.0f));
  expect_true("drag index followed resort to 1",
              ctrl.selection().key_index == 1);
  expect_true("drag move to 3.2", ctrl.updateKeyDrag(3.2f));
  expect_true("drag index followed resort to 2",
              ctrl.selection().key_index == 2);
  expect_near("duration auto-expanded", ctrl.document().clip().duration, 3.2f);
  expect_true("cannot shrink duration below max key",
              ctrl.document().setDuration(1.0f));
  expect_near("duration clamped to max key", ctrl.document().clip().duration,
              3.2f);

  // Cancel drag restores original duration and order.
  ctrl.cancelKeyDrag();
  expect_near("cancel drag restored duration", ctrl.document().clip().duration,
              2.0f);
  expect_near("cancel drag restored key 0 time", pos->keys[0].time, 0.0f);
}

void test_method_event_track_crud_drag_and_roundtrip() {
  using namespace Blunder;
  AnimationClipEditorController ctrl;
  ctrl.setSnapEnabled(false);
  ctrl.document().openInMemory("33333333-3333-3333-3333-333333333333",
                               "assets/Animations/Events.anim.asset",
                               makeSampleEngineClip(),
                               AnimationClipOriginKind::InMemoryEditable);

  // Empty name rejected on document API.
  expect_true("reject empty method name",
              !ctrl.document().addMethodKey("   ", 0.5f, {}));

  // Add event, edit name and args CSV.
  expect_true("add method event",
              ctrl.addMethodEventAtTime(0.6f, "Hit", nullptr, nullptr, nullptr));
  expect_true("selection is MethodEvent",
              ctrl.selection().kind == AnimationClipSelectionKind::MethodEvent);
  expect_true("added event sorted at index 1",
              ctrl.selection().key_index == 1);
  expect_true("rename method event", ctrl.editSelectedMethodName("Impact"));
  expect_true("edit method args valid csv",
              ctrl.editSelectedMethodArgsCsv("1.5, -2.0, 3.25, 4.0, 5.0"));
  expect_true("reject malformed csv",
              !ctrl.editSelectedMethodArgsCsv("1.0, nope"));

  const AnimationClipTimelineProjection proj = ctrl.buildProjection(nullptr);
  expect_true("projection warns when > 4 args",
              proj.inspector.method_args_over_cap);

  // Drag method event across ev1 (1.0 -> 1.8) and commit.
  expect_true("begin method drag", ctrl.beginMethodEventDrag(1));
  expect_true("drag method event to 1.8", ctrl.updateKeyDrag(1.8f));
  expect_true("method drag re-sorted to index 2",
              ctrl.selection().key_index == 2);
  expect_true("commit method drag", ctrl.commitKeyDrag());

  // Round-trip via native `.anim.asset` YAML.
  const eastl::string yaml = AssetYaml::serializeNativeAnimationClipAsset(
      ctrl.document().assetGuid(), ctrl.document().clip());
  eastl::string out_guid;
  AnimationClipData parsed;
  bool read_only = true;
  expect_true("parse native anim asset",
              AssetYaml::parseNativeAnimationClipAsset(yaml, out_guid, parsed,
                                                       &read_only));
  expect_true("native asset read_only false", !read_only);
  expect_true("native asset coordinate space Z-up",
              parsed.coordinate_space == AnimationClipCoordinateSpace::EngineZUp);
  expect_true("method key count preserved", parsed.method_keys.size() == 3);
  expect_true("last method key name preserved",
              parsed.method_keys[2].name == "Impact");
  expect_near("last method key time preserved", parsed.method_keys[2].time,
              1.8f);

  // Delete method event.
  expect_true("delete method event", ctrl.deleteSelected());
  expect_true("method key deleted",
              ctrl.document().clip().method_keys.size() == 2);
}

void test_coalesced_undo_redo_and_dirty_baseline() {
  using namespace Blunder;
  AnimationClipEditorController ctrl;
  ctrl.setSnapEnabled(false);
  ctrl.document().openInMemory("44444444-4444-4444-4444-444444444444",
                               "assets/Animations/Undo.anim.asset",
                               makeSampleEngineClip(),
                               AnimationClipOriginKind::InMemoryEditable);

  expect_true("clean on open", !ctrl.document().isDirty());
  expect_true("cannot undo initially", !ctrl.document().canUndo());

  // Multiple drag updates coalesce into 1 Undo step.
  expect_true("begin drag",
              ctrl.beginTrsKeyframeDrag("Hips", AnimationChannel::Translation, 1));
  expect_true("drag tick 1", ctrl.updateKeyDrag(0.6f));
  expect_true("drag tick 2", ctrl.updateKeyDrag(0.75f));
  expect_true("drag tick 3", ctrl.updateKeyDrag(0.9f));
  expect_true("dirty during drag", ctrl.document().isDirty());
  expect_true("commit drag", ctrl.commitKeyDrag());
  expect_true("single undo entry for drag", ctrl.document().undoDepth() == 1);

  // Cancelled drag pushes 0 entries.
  expect_true("begin drag cancel",
              ctrl.beginTrsKeyframeDrag("Hips", AnimationChannel::Translation, 1));
  expect_true("drag cancel tick", ctrl.updateKeyDrag(1.4f));
  ctrl.cancelKeyDrag();
  expect_true("cancel did not grow undo depth",
              ctrl.document().undoDepth() == 1);
  expect_near("cancel restored time",
              ctrl.document()
                  .findTrack("Hips", AnimationChannel::Translation)
                  ->keys[1]
                  .time,
              0.9f);

  // Undo back to baseline clears dirty.
  expect_true("undo drag", ctrl.undo());
  expect_true("clean after undo to baseline", !ctrl.document().isDirty());
  expect_true("can redo", ctrl.document().canRedo());
  expect_near("undo restored 0.5",
              ctrl.document()
                  .findTrack("Hips", AnimationChannel::Translation)
                  ->keys[1]
                  .time,
              0.5f);

  // New edit clears redo stack.
  expect_true("new edit",
              ctrl.addMethodEventAtTime(0.4f, "Ping", nullptr, nullptr, nullptr));
  expect_true("redo cleared after new edit", !ctrl.document().canRedo());
  expect_true("dirty after new edit", ctrl.document().isDirty());

  // Undo depth cap eviction.
  for (int i = 0; i < 120; ++i) {
    ctrl.document().setDuration(2.0f + static_cast<float>(i) * 0.01f);
  }
  expect_true("undo depth capped at 100",
              ctrl.document().undoDepth() ==
                  AnimationClipDocument::k_max_undo_depth);
}

void test_snap_math() {
  using namespace Blunder;
  AnimationClipEditorController ctrl;
  ctrl.setSnapEnabled(true);
  ctrl.setSnapFps(30.0f);
  expect_near("snap 30fps", ctrl.snapTime(0.11f), 3.0f / 30.0f, 1.0e-5f);
  ctrl.setSnapFps(24.0f);
  expect_near("snap 24fps", ctrl.snapTime(0.51f), 12.0f / 24.0f, 1.0e-5f);
  ctrl.setSnapFps(60.0f);
  expect_near("snap 60fps", ctrl.snapTime(1.0f / 60.0f * 4.4f), 4.0f / 60.0f,
              1.0e-5f);
  expect_near("snap clamps negative", ctrl.snapTime(-1.0f), 0.0f, 1.0e-5f);
  expect_near("snap guards NaN",
              ctrl.snapTime(std::numeric_limits<float>::quiet_NaN()), 0.0f,
              1.0e-5f);
  ctrl.setSnapEnabled(false);
  expect_near("snap off passes through", ctrl.snapTime(0.1234f), 0.1234f,
              1.0e-5f);
}

void test_readonly_gltf_and_one_click_duplicate() {
  using namespace Blunder;
  TempProjectDirGuard temp_dir("dup");
  const std::filesystem::path& temp_root = temp_dir.path;

  FileSystemInitInfo fs_info{};
  fs_info.project_root = temp_root;
  fs_info.assets_subdir = "Assets";
  fs_info.resources_subdir = "Resources";
  auto fs = eastl::make_shared<FileSystem>();
  fs->initialize(fs_info);
  auto registry = eastl::make_shared<AssetRegistry>();
  registry->initialize(fs.get());
  auto manager = eastl::make_shared<AssetManager>();

  // Write a raw glTF Y-up clip intermediate under Resources/Animations/Hero/.
  AnimationClipData gltf_clip;
  gltf_clip.name = "Idle";
  gltf_clip.duration = 1.0f;
  gltf_clip.coordinate_space = AnimationClipCoordinateSpace::GltfYUp;
  AnimationTrack tr;
  tr.bone = "Hips";
  tr.channel = AnimationChannel::Translation;
  tr.interpolation = AnimationInterpolation::Linear;
  tr.keys.push_back(AnimationKeyframe{0.0f, {1.0f, 2.0f, 3.0f}});
  gltf_clip.tracks.push_back(tr);
  AnimationTrack rot_tr;
  rot_tr.bone = "Hips";
  rot_tr.channel = AnimationChannel::Rotation;
  rot_tr.interpolation = AnimationInterpolation::Linear;
  const Quat raw_q = glm::normalize(Quat(0.9238795f, 0.3826834f, 0.0f, 0.0f));
  rot_tr.keys.push_back(
      AnimationKeyframe{0.0f, {raw_q.x, raw_q.y, raw_q.z, raw_q.w}});
  gltf_clip.tracks.push_back(rot_tr);

  const std::filesystem::path inter_abs =
      fs->resolveResource("Animations/Hero/Idle.anim.yaml");
  fs->ensureParentDirectory(inter_abs);
  expect_true("write intermediate clip",
              fs->writeText(inter_abs,
                            AssetYaml::serializeAnimationClipData(gltf_clip)));

  // Legacy descriptor WITHOUT explicit read_only field (must still be detected
  // as read-only via `resources/Animations/` path heuristic).
  const eastl::string old_guid = "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa";
  AnimationClipAssetDescriptor desc;
  desc.guid = old_guid;
  desc.source = "resources/Animations/Hero/Idle.anim.yaml";
  const std::filesystem::path desc_abs =
      fs->resolveAsset("Animations/Idle.animation.yaml");
  fs->ensureParentDirectory(desc_abs);
  expect_true("write legacy descriptor",
              fs->writeText(desc_abs,
                            AssetYaml::serializeAnimationClipDescriptor(desc)));
  expect_true("register legacy clip",
              registry->registerAsset(old_guid,
                                      "assets/Animations/Idle.animation.yaml"));
  registry->save();

  // Temporarily install global context for resolveAnimationClipFromAssets.
  auto prev_fs = eastl::move(g_runtime_global_context.m_file_system);
  auto prev_reg = eastl::move(g_runtime_global_context.m_asset_registry);
  auto prev_mgr = eastl::move(g_runtime_global_context.m_asset_manager);
  g_runtime_global_context.m_file_system = eastl::move(fs);
  g_runtime_global_context.m_asset_registry = eastl::move(registry);
  g_runtime_global_context.m_asset_manager = eastl::move(manager);

  FileSystem& active_fs = *g_runtime_global_context.m_file_system;
  AssetRegistry& active_reg = *g_runtime_global_context.m_asset_registry;

  AnimationClipEditorController ctrl;
  expect_true("open legacy glTF clip",
              ctrl.document().openFromAssetGuid(active_fs, active_reg, old_guid));
  expect_true("detected as read-only glTF", ctrl.document().isReadOnly());
  expect_true("origin kind ImportedGltfReadOnly",
              ctrl.document().originKind() ==
                  AnimationClipOriginKind::ImportedGltfReadOnly);

  // Every mutating operation and save() must be blocked.
  expect_true("block add key on read-only",
              !ctrl.addTrsKeyframeAtTime("Hips", AnimationChannel::Translation,
                                         0.5f));
  expect_true("block add method on read-only",
              !ctrl.addMethodEventAtTime(0.5f, "Step"));
  expect_true("block drag begin on read-only",
              !ctrl.beginTrsKeyframeDrag("Hips", AnimationChannel::Translation,
                                         0));
  expect_true("block save on read-only", !ctrl.save(active_fs));
  expect_true("history stayed empty on read-only",
              ctrl.document().undoDepth() == 0);

  // Capture once-converted engine Z-up position and rotation.
  const eastl::vector<float> expected_pos =
      ctrl.document().findTrack("Hips", AnimationChannel::Translation)->keys[0].value;
  const eastl::vector<float> expected_rot =
      ctrl.document().findTrack("Hips", AnimationChannel::Rotation)->keys[0].value;
  const Vec3 expected_pos_check = transformPointGltfToEngine(Vec3(1.0f, 2.0f, 3.0f));
  expect_near("first load converted pos x", expected_pos[0], expected_pos_check.x);
  expect_near("first load converted pos y", expected_pos[1], expected_pos_check.y);
  expect_near("first load converted pos z", expected_pos[2], expected_pos_check.z);

  // Bind an AnimationPlayer and trigger one-click Duplicate.
  AnimationPlayer player;
  player.setClipGuid("Idle", old_guid);
  ctrl.setActiveClipName("Idle");
  eastl::vector<AnimationPlayer::ClipBinding> before_b;
  eastl::vector<AnimationPlayer::ClipBinding> after_b;
  expect_true("duplicate read-only clip",
              ctrl.duplicateReadOnlyClip(active_fs, active_reg, &player, nullptr,
                                         nullptr, &before_b, &after_b));

  const eastl::string new_guid = ctrl.document().assetGuid();
  const eastl::string new_path = ctrl.document().virtualPath();
  expect_true("new guid allocated", !new_guid.empty() && new_guid != old_guid);
  expect_true("new path is Idle_copy.anim.asset",
              new_path == "assets/Animations/Idle_copy.anim.asset");
  expect_true("doc now editable", !ctrl.document().isReadOnly());
  expect_true("player rebound to new guid",
              after_b.size() == 1 && after_b[0].guid == new_guid);
  expect_true("before binding preserved old guid",
              before_b.size() == 1 && before_b[0].guid == old_guid);

  // Reload through resolveAnimationClipFromAssets and verify NO double conversion.
  AnimationClipData reloaded;
  expect_true("resolve duplicated anim asset",
              resolveAnimationClipFromAssets(nullptr, new_guid, reloaded));
  expect_true("reloaded is Z-up",
              reloaded.coordinate_space == AnimationClipCoordinateSpace::EngineZUp);
  expect_near("no double convert pos x", reloaded.tracks[0].keys[0].value[0],
              expected_pos[0]);
  expect_near("no double convert pos y", reloaded.tracks[0].keys[0].value[1],
              expected_pos[1]);
  expect_near("no double convert pos z", reloaded.tracks[0].keys[0].value[2],
              expected_pos[2]);
  expect_near("no double convert rot x", reloaded.tracks[1].keys[0].value[0],
              expected_rot[0]);
  expect_near("no double convert rot y", reloaded.tracks[1].keys[0].value[1],
              expected_rot[1]);
  expect_near("no double convert rot z", reloaded.tracks[1].keys[0].value[2],
              expected_rot[2]);
  expect_near("no double convert rot w", reloaded.tracks[1].keys[0].value[3],
              expected_rot[3]);

  // Verify subsequent edits + Save succeed on the duplicate.
  expect_true("add key on duplicate",
              ctrl.addTrsKeyframeAtTime("Hips", AnimationChannel::Translation,
                                        0.75f, &player));
  expect_true("add method on duplicate",
              ctrl.addMethodEventAtTime(0.5f, "Footstep", &player));
  expect_true("duplicate dirty", ctrl.document().isDirty());
  expect_true("save duplicate", ctrl.save(active_fs));
  expect_true("clean after save", !ctrl.document().isDirty());

  // Second duplicate on same base produces `_copy_2.anim.asset`.
  eastl::string guid2;
  eastl::string path2;
  expect_true("second duplicate collision suffixing",
              ctrl.document().duplicateToEditableAsset(
                  active_fs, active_reg, "assets/Animations", guid2, path2));
  expect_true("second path is Idle_copy_2.anim.asset",
              path2 == "assets/Animations/Idle_copy_2.anim.asset");
  expect_true("second guid distinct", !guid2.empty() && guid2 != new_guid);

  // Restore globals (TempProjectDirGuard removes temp_root on scope exit).
  g_runtime_global_context.m_asset_registry->shutdown();
  g_runtime_global_context.m_file_system->shutdown();
  g_runtime_global_context.m_file_system = eastl::move(prev_fs);
  g_runtime_global_context.m_asset_registry = eastl::move(prev_reg);
  g_runtime_global_context.m_asset_manager = eastl::move(prev_mgr);
}

void test_transactions_and_save_baseline_edges() {
  using namespace Blunder;
  TempProjectDirGuard temp_dir("tx");
  FileSystemInitInfo fs_info{};
  fs_info.project_root = temp_dir.path;
  fs_info.assets_subdir = "Assets";
  fs_info.resources_subdir = "Resources";
  FileSystem fs;
  fs.initialize(fs_info);

  AnimationClipDocument doc;
  const eastl::string guid = "55555555-5555-5555-5555-555555555555";
  const eastl::string vpath = "assets/Animations/TxTest.anim.asset";
  doc.openInMemory(guid, vpath, makeSampleEngineClip(),
                   AnimationClipOriginKind::NativeEditable);

  // Nested transactions coalesce into a single history entry.
  doc.beginTransaction("Outer");
  doc.beginTransaction("Inner");
  expect_true("beginDrag blocked inside transaction",
              !doc.isDragging());
  doc.beginDrag("Nested Drag");
  expect_true("beginDrag still inactive inside transaction",
              !doc.isDragging());
  expect_true("mutate inside nested tx", doc.setDuration(3.0f));
  expect_true("inner endTransaction does not commit", !doc.endTransaction());
  expect_true("undo depth still 0 before outer commit", doc.undoDepth() == 0);
  expect_true("dirty while transaction mutated", doc.isDirty());
  expect_true("outer endTransaction commits", doc.endTransaction());
  expect_true("single undo entry for nested tx", doc.undoDepth() == 1);
  expect_near("duration after outer commit", doc.clip().duration, 3.0f);

  // Nested cancelTransaction reverts and clears depth without pushing history.
  doc.beginTransaction("CancelOuter");
  doc.beginTransaction("CancelInner");
  expect_true("mutate inside cancelled tx", doc.setDuration(5.0f));
  doc.cancelTransaction();
  expect_true("cancel restored duration", std::fabs(doc.clip().duration - 3.0f) < 1.0e-4f);
  expect_true("cancel did not grow undo depth", doc.undoDepth() == 1);
  expect_true("extra endTransaction is no-op after cancel", !doc.endTransaction());

  // undo() while a transaction is open cancels the transaction cleanly.
  doc.beginTransaction("OpenBeforeUndo");
  expect_true("mutate before undo", doc.setDuration(4.0f));
  expect_true("undo cancels open tx and undoes Outer", doc.undo());
  expect_near("duration reverted to original 2.0", doc.clip().duration, 2.0f);
  expect_true("undo depth is 0", doc.undoDepth() == 0);
  expect_true("subsequent endTransaction is no-op", !doc.endTransaction());

  // redo() while a transaction is open cancels the transaction cleanly.
  doc.beginTransaction("OpenBeforeRedo");
  expect_true("mutate before redo", doc.setDuration(6.0f));
  expect_true("redo cancels open tx and redoes Outer", doc.redo());
  expect_near("duration restored to 3.0 after redo", doc.clip().duration, 3.0f);
  expect_true("undo depth is 1 after redo", doc.undoDepth() == 1);

  // save() flushes an open transaction so document is immediately clean.
  doc.beginTransaction("OpenBeforeSave");
  expect_true("mutate before save", doc.setDuration(3.5f));
  expect_true("save flushes open transaction", doc.save(fs));
  expect_true("clean immediately after save", !doc.isDirty());
  expect_true("undo depth incremented by flushed tx", doc.undoDepth() == 2);

  // Save-baseline transitions: save -> clean -> undo -> dirty -> redo -> clean
  // -> undo + new edit -> permanently dirty.
  expect_true("undo from saved baseline marks dirty", doc.undo());
  expect_true("dirty after undo from save", doc.isDirty());
  expect_true("redo back to saved baseline clears dirty", doc.redo());
  expect_true("clean after redo to save", !doc.isDirty());
  expect_true("undo before diverging edit", doc.undo());
  expect_true("diverging edit invalidates save baseline", doc.setDuration(4.25f));
  expect_true("dirty after diverging edit", doc.isDirty());
  expect_true("undo diverging edit still dirty", doc.undo());
  expect_true("permanently dirty after baseline invalidated (undo)",
              doc.isDirty());
  expect_true("redo diverging edit still dirty", doc.redo());
  expect_true("permanently dirty after baseline invalidated (redo)",
              doc.isDirty());

  fs.shutdown();
}

void test_sync_active_clip_and_unreadable_guid_fallback() {
  using namespace Blunder;
  TempProjectDirGuard temp_dir("sync");

  FileSystemInitInfo fs_info{};
  fs_info.project_root = temp_dir.path;
  fs_info.assets_subdir = "Assets";
  fs_info.resources_subdir = "Resources";
  FileSystem fs;
  fs.initialize(fs_info);
  AssetRegistry registry;
  registry.initialize(&fs);

  const eastl::string good_guid = "66666666-6666-6666-6666-666666666666";
  const eastl::string good_path = "assets/Animations/Good.anim.asset";
  const eastl::string good_yaml =
      AssetYaml::serializeNativeAnimationClipAsset(good_guid,
                                                   makeSampleEngineClip());
  const std::filesystem::path good_abs =
      fs.resolveAsset("Animations/Good.anim.asset");
  fs.ensureParentDirectory(good_abs);
  expect_true("write good anim asset", fs.writeText(good_abs, good_yaml));
  expect_true("register good anim asset",
              registry.registerAsset(good_guid, good_path));

  const eastl::string bad_guid = "77777777-7777-7777-7777-777777777777";
  // Registered path does not exist on disk -> openFromAssetGuid fails.
  expect_true("register unreadable anim asset",
              registry.registerAsset(bad_guid,
                                     "assets/Animations/Missing.anim.asset"));

  Object obj;
  AnimationPlayer* player = obj.ensureAnimationPlayer();
  AnimationTree* tree = obj.ensureAnimationTree();
  player->setClipGuid("Good", good_guid);
  player->setClipGuid("Bad", bad_guid);
  tree->setSampleClipName("Good");

  AnimationPreviewController preview;
  preview.bindObject(&obj, "Good");
  AnimationClipEditorController ctrl;

  expect_true("sync opens valid clip",
              ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("doc open on good guid",
              ctrl.document().isOpen() &&
                  ctrl.document().assetGuid() == good_guid);

  // Switch to unreadable guid: closes previous doc and latches failure.
  preview.setPreviewClip("Bad");
  expect_true("sync returns false on unreadable guid",
              !ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("previous doc closed on load failure", !ctrl.document().isOpen());
  const uint64_t rev_after_fail = ctrl.controllerRevision();
  expect_true("retry tick returns false while latched",
              !ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("no revision churn while failed guid latched",
              ctrl.controllerRevision() == rev_after_fail);

  // Switching back to valid guid clears latch and re-opens cleanly.
  preview.setPreviewClip("Good");
  expect_true("sync re-opens good clip after failure",
              ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("doc re-opened on good guid",
              ctrl.document().isOpen() &&
                  ctrl.document().assetGuid() == good_guid);

  registry.shutdown();
  fs.shutdown();
}

void test_sync_preserves_dirty_edits_on_clip_switch() {
  using namespace Blunder;
  TempProjectDirGuard temp_dir("sync_dirty");

  FileSystemInitInfo fs_info{};
  fs_info.project_root = temp_dir.path;
  fs_info.assets_subdir = "Assets";
  fs_info.resources_subdir = "Resources";
  FileSystem fs;
  fs.initialize(fs_info);
  AssetRegistry registry;
  registry.initialize(&fs);

  const eastl::string guid_a = "66666666-6666-6666-6666-66666666666a";
  const eastl::string path_a = "assets/Animations/ClipA.anim.asset";
  const std::filesystem::path abs_a =
      fs.resolveAsset("Animations/ClipA.anim.asset");
  fs.ensureParentDirectory(abs_a);
  expect_true("write clip A",
              fs.writeText(abs_a, AssetYaml::serializeNativeAnimationClipAsset(
                                      guid_a, makeSampleEngineClip())));
  expect_true("register clip A", registry.registerAsset(guid_a, path_a));

  const eastl::string guid_b = "66666666-6666-6666-6666-66666666666b";
  const eastl::string path_b = "assets/Animations/ClipB.anim.asset";
  AnimationClipData clip_b = makeSampleEngineClip();
  clip_b.name = "ClipB";
  clip_b.duration = 4.0f;
  const std::filesystem::path abs_b =
      fs.resolveAsset("Animations/ClipB.anim.asset");
  fs.ensureParentDirectory(abs_b);
  expect_true("write clip B",
              fs.writeText(abs_b, AssetYaml::serializeNativeAnimationClipAsset(
                                      guid_b, clip_b)));
  expect_true("register clip B", registry.registerAsset(guid_b, path_b));

  const eastl::string bad_guid = "77777777-7777-7777-7777-77777777777b";
  expect_true("register unreadable clip",
              registry.registerAsset(bad_guid,
                                     "assets/Animations/MissingB.anim.asset"));

  Object obj;
  AnimationPlayer* player = obj.ensureAnimationPlayer();
  AnimationTree* tree = obj.ensureAnimationTree();
  player->setClipGuid("ClipA", guid_a);
  player->setClipGuid("ClipB", guid_b);
  player->setClipGuid("Bad", bad_guid);
  tree->setSampleClipName("ClipA");

  AnimationPreviewController preview;
  preview.bindObject(&obj, "ClipA");
  AnimationClipEditorController ctrl;

  expect_true("sync opens clip A",
              ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("edit clip A duration", ctrl.document().setDuration(3.25f));
  expect_true("add method event on clip A",
              ctrl.addMethodEventAtTime(0.75f, "AutoSaveSwitch"));
  expect_true("clip A is dirty before switch", ctrl.document().isDirty());

  // 1) Switch to valid clip B: dirty edits on clip A are auto-saved to disk.
  preview.setPreviewClip("ClipB");
  expect_true("sync switches from dirty clip A to clip B",
              ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("doc now open on clip B",
              ctrl.document().isOpen() && ctrl.document().assetGuid() == guid_b);
  expect_true("status message empty after auto-save switch",
              ctrl.statusMessage().empty());

  AnimationClipDocument check_a;
  expect_true("re-open clip A from disk after switch",
              check_a.openFromAssetGuid(fs, registry, guid_a));
  expect_near("clip A duration persisted on switch",
              check_a.clip().duration, 3.25f);
  expect_true("clip A method event persisted on switch",
              check_a.clip().method_keys.size() == 3 &&
                  check_a.clip().method_keys[1].name == "AutoSaveSwitch");

  // 2) Edit clip B, then switch to unreadable GUID: edits are persisted
  // before closing so no data is silently lost.
  expect_true("edit clip B duration", ctrl.document().setDuration(5.5f));
  expect_true("add method event on clip B",
              ctrl.addMethodEventAtTime(1.25f, "AutoSaveBeforeBad"));
  expect_true("clip B is dirty before bad switch", ctrl.document().isDirty());

  preview.setPreviewClip("Bad");
  expect_true("sync returns false on unreadable guid after saving clip B",
              !ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("doc closed only after saving clip B", !ctrl.document().isOpen());

  AnimationClipDocument check_b;
  expect_true("re-open clip B from disk after unreadable switch",
              check_b.openFromAssetGuid(fs, registry, guid_b));
  expect_near("clip B duration persisted on unreadable switch",
              check_b.clip().duration, 5.5f);
  expect_true("clip B method event persisted on unreadable switch",
              check_b.clip().method_keys.size() == 3 &&
                  check_b.clip().method_keys[2].name == "AutoSaveBeforeBad");

  // 3) Switching away (to valid, unreadable, or empty GUID) when auto-save
  // fails MUST keep the dirty document, edits, and undo history intact.
  const eastl::string unsaveable_guid = "88888888-8888-8888-8888-88888888888c";
  AnimationClipEditorController unsaved_ctrl;
  unsaved_ctrl.setActiveClipName("Unsaveable");
  unsaved_ctrl.document().openInMemory(
      unsaveable_guid, "assets/Animations/Unsaveable.yaml",
      makeSampleEngineClip(), AnimationClipOriginKind::InMemoryEditable);
  expect_true("edit unsaveable doc duration",
              unsaved_ctrl.document().setDuration(6.25f));
  expect_true("unsaveable doc is dirty", unsaved_ctrl.document().isDirty());

  preview.setPreviewClip("ClipA");
  expect_true("switch to ClipA blocked when save fails",
              !unsaved_ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("dirty unsaveable doc stays open after failed switch",
              unsaved_ctrl.document().isOpen() &&
                  unsaved_ctrl.document().assetGuid() == unsaveable_guid &&
                  unsaved_ctrl.document().isDirty());
  expect_near("dirty unsaveable edit preserved after failed switch",
              unsaved_ctrl.document().clip().duration, 6.25f);
  expect_true("undo history preserved after failed switch",
              unsaved_ctrl.document().undoDepth() == 1);
  expect_true("active clip name preserved after failed switch",
              unsaved_ctrl.activeClipName() == "Unsaveable");
  expect_true("status message set when auto-save fails",
              !unsaved_ctrl.statusMessage().empty());

  const uint64_t rev_after_save_fail = unsaved_ctrl.controllerRevision();
  expect_true("repeated failed switch does not churn revision",
              !unsaved_ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("revision unchanged on repeated save failure",
              unsaved_ctrl.controllerRevision() == rev_after_save_fail);

  preview.setPreviewClip("Bad");
  expect_true("switch to unreadable guid blocked when save fails",
              !unsaved_ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("dirty unsaveable doc not closed on unreadable switch",
              unsaved_ctrl.document().isOpen() &&
                  unsaved_ctrl.document().assetGuid() == unsaveable_guid &&
                  unsaved_ctrl.document().isDirty());

  player->setClipGuid("Bad", "");
  expect_true("empty clip guid close blocked when save fails",
              !unsaved_ctrl.syncActiveClipFromRuntime(&preview, &fs, &registry));
  expect_true("dirty unsaveable doc not closed on empty clip guid",
              unsaved_ctrl.document().isOpen() &&
                  unsaved_ctrl.document().assetGuid() == unsaveable_guid &&
                  unsaved_ctrl.document().isDirty());

  expect_true("unbound preview close blocked when save fails",
              !unsaved_ctrl.syncActiveClipFromRuntime(nullptr, &fs, &registry));
  expect_true("dirty unsaveable doc not closed when preview unbound",
              unsaved_ctrl.document().isOpen() &&
                  unsaved_ctrl.document().assetGuid() == unsaveable_guid &&
                  unsaved_ctrl.document().isDirty());

  registry.shutdown();
  fs.shutdown();
}

void test_player_inject_clip_data_refreshes_standalone_state() {
  using namespace Blunder;
  const eastl::string guid = "88888888-8888-8888-8888-888888888888";
  AnimationClipData clip_long = makeSampleEngineClip();
  clip_long.duration = 2.0f;

  AnimationPlayer player;
  player.setClipGuid("Idle", guid);
  player.injectClipData(guid, clip_long);
  expect_true("play standalone clip", player.play("Idle"));
  player.seekPlayback(1.5f);
  expect_near("initial clip length", player.getClipLength(), 2.0f);
  expect_near("initial seek position", player.getPlaybackPosition(), 1.5f);

  AnimationClipData clip_short = makeSampleEngineClip();
  clip_short.duration = 1.0f;
  player.injectClipData(guid, clip_short);
  expect_near("injected clip refreshes length", player.getClipLength(), 1.0f);
  expect_near("injected clip clamps playback position",
              player.getPlaybackPosition(), 1.0f);
}

void test_projection_and_precision_guards() {
  using namespace Blunder;
  // High-precision method args CSV formatting (no 3-sig-fig truncation).
  const eastl::string csv = formatMethodArgsCsv({100.5f, 0.1234f});
  expect_true("formatMethodArgsCsv preserves 100.5",
              csv.find("100.5") != eastl::string::npos);
  expect_true("formatMethodArgsCsv preserves 0.1234",
              csv.find("0.1234") != eastl::string::npos);

  // Corrupted zero quaternion in clip does not produce NaN Euler degrees.
  AnimationClipData bad_rot_clip = makeSampleEngineClip();
  bad_rot_clip.tracks[1].keys[0].value = {0.0f, 0.0f, 0.0f, 0.0f};
  AnimationClipEditorController ctrl;
  ctrl.document().openInMemory("99999999-9999-9999-9999-999999999999",
                               "assets/Animations/BadQuat.anim.asset",
                               bad_rot_clip,
                               AnimationClipOriginKind::InMemoryEditable);
  expect_true("select zero quat key",
              ctrl.selectTrsKeyframe("Arm_L", AnimationChannel::Rotation, 0));
  const AnimationClipTimelineProjection proj = ctrl.buildProjection(nullptr);
  expect_true("euler x finite for zero quat",
              std::isfinite(proj.inspector.euler_degrees.x));
  expect_true("euler y finite for zero quat",
              std::isfinite(proj.inspector.euler_degrees.y));
  expect_true("euler z finite for zero quat",
              std::isfinite(proj.inspector.euler_degrees.z));
  expect_near("euler x zero fallback", proj.inspector.euler_degrees.x, 0.0f);
  expect_near("euler y zero fallback", proj.inspector.euler_degrees.y, 0.0f);
  expect_near("euler z zero fallback", proj.inspector.euler_degrees.z, 0.0f);
}

void test_projection_and_anatomy_contract() {
  using namespace Blunder;
  const AnimationClipData clip = makeSampleEngineClip();
  const AnimationClipAnatomy anatomy = buildClipAnatomy(clip);
  expect_true("buildClipAnatomy keeps 2 bone groups (ignores method_keys)",
              anatomy.groups.size() == 2);

  expect_true("endsWithAnimationClipDescriptor accepts .anim.asset",
              endsWithAnimationClipDescriptor("assets/Animations/Idle.anim.asset"));
  expect_true("stem strips .anim.asset",
              animationClipStemFromDescriptorPath(
                  "assets/Animations/Idle_copy.anim.asset") == "Idle_copy");
}

}  // namespace

int main() {
  ScopedLogger logger;
  test_trs_keyframe_crud_and_value_edits();
  test_time_clamping_sorting_and_duration_expansion();
  test_method_event_track_crud_drag_and_roundtrip();
  test_coalesced_undo_redo_and_dirty_baseline();
  test_snap_math();
  test_readonly_gltf_and_one_click_duplicate();
  test_transactions_and_save_baseline_edges();
  test_sync_active_clip_and_unreadable_guid_fallback();
  test_sync_preserves_dirty_edits_on_clip_switch();
  test_player_inject_clip_data_refreshes_standalone_state();
  test_projection_and_precision_guards();
  test_projection_and_anatomy_contract();
  if (g_failures > 0) {
    std::fprintf(stderr, "animation_clip_editor_test: %d failure(s)\n",
                 g_failures);
    return 1;
  }
  std::printf("animation_clip_editor_test: all tests passed\n");
  return 0;
}
