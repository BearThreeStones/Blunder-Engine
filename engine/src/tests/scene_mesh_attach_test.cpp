#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/gltf_scene_importer.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/scene/skeleton_from_gltf.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset_manager/asset_manager.h"

#include <cgltf.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_eq_size(const char* label, size_t actual, size_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s (got %zu want %zu)\n", label, actual, expected);
    ++g_failures;
  }
}

void ensureLogger() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

void writeTextFile(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << text;
}

fs::path makeTempProject() {
  const fs::path root =
      fs::temp_directory_path() /
      ("blunder_scene_mesh_attach_test_" +
       std::to_string(static_cast<unsigned long long>(
           std::chrono::steady_clock::now().time_since_epoch().count())));
  fs::create_directories(root / "Assets" / "Meshes");
  fs::create_directories(root / "Assets" / "Scenes");
  fs::create_directories(root / "Resources" / "Models");
  return root;
}

// Two primitives on one mesh node — same shape as spawn_mesh_primitives_test.
constexpr char kDualPrimitiveGltf[] = R"({
  "asset": { "version": "2.0" },
  "materials": [
    { "pbrMetallicRoughness": { "baseColorFactor": [0.85, 0.12, 0.12, 1.0] } },
    { "pbrMetallicRoughness": { "baseColorFactor": [0.12, 0.12, 0.85, 1.0] } }
  ],
  "scene": 0,
  "scenes": [{ "nodes": [0] }],
  "nodes": [{ "name": "Cube", "mesh": 0 }],
  "meshes": [{
    "primitives": [
      {
        "attributes": { "POSITION": 1 },
        "indices": 0,
        "material": 0
      },
      {
        "attributes": { "POSITION": 1 },
        "indices": 0,
        "material": 1
      }
    ]
  }],
  "accessors": [
    {
      "bufferView": 0,
      "componentType": 5123,
      "count": 3,
      "type": "SCALAR"
    },
    {
      "bufferView": 1,
      "componentType": 5126,
      "count": 3,
      "type": "VEC3",
      "max": [1.0, 1.0, 0.0],
      "min": [0.0, 0.0, 0.0]
    }
  ],
  "bufferViews": [
    { "buffer": 0, "byteOffset": 0, "byteLength": 6 },
    { "buffer": 0, "byteOffset": 8, "byteLength": 36 }
  ],
  "buffers": [{
    "byteLength": 44,
    "uri": "data:application/octet-stream;base64,AAABAAIAAAAAAAAAAAAAAAAAAAAAAIA/AAAAAAAAAAAAAIA/AAAAAAAAAAAAAIA/"
  }]
}
)";

constexpr int k_shared_mesh_entity_count = 8;

size_t liveMeshRendererCount(const Blunder::SceneInstance& scene) {
  size_t count = 0;
  scene.forEachMeshRenderer(
      [&](Blunder::EntityId, const Blunder::MeshRendererComponent&) { ++count; });
  return count;
}

}  // namespace

int main() {
  using namespace Blunder;
  ensureLogger();

  const fs::path project = makeTempProject();
  const char* kGuid = "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeee42";
  const char* kDescriptorPath = "assets/Meshes/cube.mesh.yaml";

  writeTextFile(project / "Resources" / "Models" / "cube.gltf",
                kDualPrimitiveGltf);
  writeTextFile(project / "Assets" / "Meshes" / "cube.mesh.yaml",
                std::string("type: Mesh\n") + "guid: " + kGuid + "\n" +
                    "source: resources/Models/cube.gltf\n" +
                    "import:\n  materials: true\n  animations: false\n"
                    "  scale: 1\n");

  std::string scene_json = "{\n  \"type\": \"Scene\",\n"
                           "  \"guid\": \"bbbbbbbb-cccc-4ddd-8eee-ffffffffffff\",\n"
                           "  \"entities\": [\n";
  for (int i = 0; i < k_shared_mesh_entity_count; ++i) {
    if (i != 0) {
      scene_json += ",\n";
    }
    scene_json += "    { \"name\": \"Box";
    scene_json += std::to_string(i);
    scene_json += "\", \"position\": [0, 0, 0], \"rotation\": [0, 0, 0], "
                  "\"rotationMode\": \"euler_degrees\", \"mesh\": \"";
    scene_json += kDescriptorPath;
    scene_json += "\" }";
  }
  scene_json += "\n  ]\n}\n";
  writeTextFile(project / "Assets" / "Scenes" / "shared_mesh.scene.asset",
                scene_json);

  FileSystem file_system;
  FileSystemInitInfo fs_init;
  fs_init.project_root = project;
  file_system.initialize(fs_init);

  AssetManager manager;
  AssetManagerInitInfo am_init;
  am_init.file_system = &file_system;
  manager.initialize(am_init);

  SceneSystem scene_system;
  scene_system.initialize(SceneSystemInitInfo{&manager});

  const auto started = std::chrono::steady_clock::now();
  const eastl::shared_ptr<SceneInstance> instance =
      scene_system.loadScene(eastl::string("assets/Scenes/shared_mesh.scene.asset"));
  const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now() - started)
                              .count();

  expect_true("loadScene returns instance", instance != nullptr);
  if (instance) {
    expect_eq_size("named mesh entities exist",
                   static_cast<size_t>(k_shared_mesh_entity_count),
                   [&] {
                     size_t named = 0;
                     for (int i = 0; i < k_shared_mesh_entity_count; ++i) {
                       const eastl::string name =
                           eastl::string("Box") + eastl::string(std::to_string(i).c_str());
                       if (isValid(instance->findEntityByName(name))) {
                         ++named;
                       }
                     }
                     return named;
                   }());
    expect_true("each mesh.yaml entity has a MeshRenderer",
                liveMeshRendererCount(*instance) ==
                    static_cast<size_t>(k_shared_mesh_entity_count));
    const EntityId box0 = instance->findEntityByName("Box0");
    const EntityId box1 = instance->findEntityByName("Box1");
    expect_true("shared Mesh Asset pointer",
                isValid(box0) && isValid(box1) &&
                    instance->getMeshRenderer(box0) &&
                    instance->getMeshRenderer(box1) &&
                    instance->getMeshRenderer(box0)->mesh ==
                        instance->getMeshRenderer(box1)->mesh);
  }
  expect_eq_size("mesh.yaml bind skips glTF graph import",
                 manager.gltfDocumentOpenCount(), 0u);
  expect_true("shared-mesh scene open stays under 500 ms", elapsed_ms < 500);

  writeTextFile(project / "Assets" / "Scenes" / "reused_children.scene.asset",
                "{\n  \"type\": \"Scene\",\n"
                "  \"guid\": \"cccccccc-dddd-4eee-8fff-000000000001\",\n"
                "  \"entities\": [\n"
                "    { \"name\": \"Box0\", \"position\": [0, 0, 0], "
                "\"rotation\": [0, 0, 0], \"rotationMode\": \"euler_degrees\", "
                "\"mesh\": \"assets/Meshes/cube.mesh.yaml\" },\n"
                "    { \"name\": \"Cube\", \"position\": [0, 0, 0], "
                "\"rotation\": [0, 0, 0], \"rotationMode\": \"euler_degrees\", "
                "\"parent\": \"Box0\" },\n"
                "    { \"name\": \"Cube_prim0\", \"position\": [0, 0, 0], "
                "\"rotation\": [0, 0, 0], \"rotationMode\": \"euler_degrees\", "
                "\"parent\": \"Cube\" },\n"
                "    { \"name\": \"Cube_prim1\", \"position\": [0, 0, 0], "
                "\"rotation\": [0, 0, 0], \"rotationMode\": \"euler_degrees\", "
                "\"parent\": \"Cube\" }\n"
                "  ]\n}\n");

  SceneSystem reused_system;
  reused_system.initialize(SceneSystemInitInfo{&manager});
  const eastl::shared_ptr<SceneInstance> reused = reused_system.loadScene(
      eastl::string("assets/Scenes/reused_children.scene.asset"));
  expect_true("reused-children loadScene returns instance", reused != nullptr);
  if (reused) {
    expect_eq_size("saved glTF children are not duplicated on reopen",
                   reused->getEntityCount(), 4u);
    const EntityId prim0 = reused->findEntityByName("Cube_prim0");
    expect_true("saved primitive entity kept", isValid(prim0));
    const EntityId box0 = reused->findEntityByName("Box0");
    expect_true("mesh.yaml entity received MeshRenderer",
                isValid(box0) && reused->getMeshRenderer(box0) != nullptr &&
                    reused->getMeshRenderer(box0)->mesh);
  }

  // Generic regression: decomposeCgltfNodeLocal handles zero scale without NaN
  // and preserves negative-determinant reflection sign.
  {
    cgltf_node zero_node{};
    zero_node.has_scale = 1;
    zero_node.scale[0] = 0.0f;
    zero_node.scale[1] = 0.0f;
    zero_node.scale[2] = 0.0f;
    Vec3 z_pos{};
    Quat z_rot{};
    Vec3 z_scale{};
    decomposeCgltfNodeLocal(&zero_node, z_pos, z_rot, z_scale);
    const bool z_finite =
        std::isfinite(z_rot.x) && std::isfinite(z_rot.y) &&
        std::isfinite(z_rot.z) && std::isfinite(z_rot.w);
    expect_true("decomposeCgltfNodeLocal zero scale produces finite rotation",
                z_finite && std::fabs(z_rot.w - 1.0f) < 1e-5f &&
                    std::fabs(z_rot.x) < 1e-5f && std::fabs(z_rot.y) < 1e-5f &&
                    std::fabs(z_rot.z) < 1e-5f);

    cgltf_node neg_node{};
    neg_node.has_scale = 1;
    neg_node.scale[0] = -1.0f;
    neg_node.scale[1] = -1.0f;
    neg_node.scale[2] = -1.0f;
    Vec3 n_pos{};
    Quat n_rot{};
    Vec3 n_scale{};
    decomposeCgltfNodeLocal(&neg_node, n_pos, n_rot, n_scale);
    const bool n_finite =
        std::isfinite(n_rot.x) && std::isfinite(n_rot.y) &&
        std::isfinite(n_rot.z) && std::isfinite(n_rot.w);
    const Mat4 n_recomposed =
        glm::mat4_cast(n_rot) * glm::scale(Mat4(1.0f), n_scale);
    const float n_det = glm::determinant(Mat3(n_recomposed));
    expect_true("decomposeCgltfNodeLocal negative scale preserves det < 0",
                n_finite && n_det < -0.99f &&
                    std::fabs(n_det + 1.0f) < 1e-4f);
    expect_true("decomposeCgltfNodeLocal negative scale diag matches -1",
                std::fabs(n_recomposed[0][0] + 1.0f) < 1e-4f &&
                    std::fabs(n_recomposed[1][1] + 1.0f) < 1e-4f &&
                    std::fabs(n_recomposed[2][2] + 1.0f) < 1e-4f);
  }

  // Generic regression: setEntityParent rejects cycles and importUnderEntity
  // reparents a stale reused descendant under its updated glTF parent.
  {
    constexpr char kReparentGltf[] = R"({
      "asset": { "version": "2.0" },
      "scene": 0,
      "scenes": [{ "nodes": [0] }],
      "nodes": [
        { "name": "RigRoot", "children": [1] },
        { "name": "NegBone", "scale": [-1, -1, -1], "children": [2] },
        { "name": "ChildNode", "scale": [10, 10, 10], "mesh": 0 }
      ],
      "meshes": [{
        "primitives": [{
          "attributes": { "POSITION": 1 },
          "indices": 0
        }]
      }],
      "accessors": [
        { "bufferView": 0, "componentType": 5123, "count": 3, "type": "SCALAR" },
        { "bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC3",
          "max": [1.0, 1.0, 0.0], "min": [0.0, 0.0, 0.0] }
      ],
      "bufferViews": [
        { "buffer": 0, "byteOffset": 0, "byteLength": 6 },
        { "buffer": 0, "byteOffset": 8, "byteLength": 36 }
      ],
      "buffers": [{
        "byteLength": 44,
        "uri": "data:application/octet-stream;base64,AAABAAIAAAAAAAAAAAAAAAAAAAAAAIA/AAAAAAAAAAAAAIA/AAAAAAAAAAAAAIA/"
      }]
    })";
    writeTextFile(project / "Resources" / "Models" / "reparent_test.gltf",
                  kReparentGltf);

    SceneInstance reparent_scene;
    const EntityId attach_root = reparent_scene.createEntity(
        "Host", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    const EntityId stale_rig = reparent_scene.createEntity(
        "RigRoot", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f), attach_root);
    const EntityId stale_bone = reparent_scene.createEntity(
        "NegBone", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f), stale_rig);
    // Simulate stale serialized hierarchy: ChildNode parented directly under RigRoot.
    const EntityId stale_child = reparent_scene.createEntity(
        "ChildNode", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f), stale_rig);
    const EntityId stale_prim = reparent_scene.createEntity(
        "ChildNode_prim0", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f), stale_rig);

    expect_true("setEntityParent rejects self-parenting",
                !reparent_scene.setEntityParent(stale_rig, stale_rig));
    expect_true("setEntityParent rejects ancestor cycle",
                !reparent_scene.setEntityParent(stale_rig, stale_bone));

    const uint64_t gen_before = reparent_scene.sceneGeneration();
    const GltfSceneImporter::ImportResult reparent_result =
        GltfSceneImporter::importUnderEntity(
            &manager, eastl::string("resources/Models/reparent_test.gltf"),
            reparent_scene, attach_root);
    expect_true("reparent importUnderEntity succeeded",
                reparent_result.success);
    expect_eq_size("reparent import reuses existing entities",
                   reparent_scene.getEntityCount(), 5u);
    const Entity* child_after = reparent_scene.getEntity(stale_child);
    expect_true("reused descendant reparented to NegBone",
                child_after != nullptr &&
                    child_after->getParentId() == stale_bone);
    const Entity* prim_after = reparent_scene.getEntity(stale_prim);
    expect_true("reused primitive reparented to ChildNode",
                prim_after != nullptr &&
                    prim_after->getParentId() == stale_child);
    expect_true("reparent bumped scene generation",
                reparent_scene.sceneGeneration() > gen_before);

    const Mat4 child_world = reparent_scene.getWorldMatrix(stale_child);
    const float world_det = glm::determinant(Mat3(child_world));
    expect_true("neg-scale parent * 10x child yields finite det=-1000",
                std::isfinite(world_det) &&
                    std::fabs(world_det + 1000.0f) < 1e-2f);
  }

  reused_system.shutdown();
  scene_system.shutdown();
  manager.shutdown();
  file_system.shutdown();
  g_runtime_global_context.m_logger_system.reset();
  fs::remove_all(project);

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::fprintf(stdout, "scene_mesh_attach_test: all passed\n");
  return 0;
}
