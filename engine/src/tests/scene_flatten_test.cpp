#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/gltf_scene_importer.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/texture2d_asset.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/function/scene/scene_flatten.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/project/editor_session_restore.h"
#include "runtime/project/project_file.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/asset_registry/asset_registry.h"
#include "runtime/function/scene/scene_system.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include <glm/gtc/quaternion.hpp>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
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

fs::path makeTempRoot(const char* tag) {
  const fs::path root =
      fs::temp_directory_path() /
      (std::string("blunder_scene_flatten_") + tag + "_" +
       std::to_string(static_cast<unsigned long long>(
           std::chrono::steady_clock::now().time_since_epoch().count())));
  fs::create_directories(root);
  return root;
}

constexpr char kTriangleGltfBody[] = R"(
  "asset": { "version": "2.0" },
  "meshes": [{
    "primitives": [{
      "attributes": { "POSITION": 1 },
      "indices": 0
    }]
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
)";

std::string triangleGltf(const std::string& nodes_json, const std::string& scene_name) {
  return std::string("{\n") + kTriangleGltfBody +
         ",\n  \"scene\": 0,\n  \"scenes\": [{ \"name\": \"" + scene_name +
         "\", \"nodes\": [0] }],\n  \"nodes\": " + nodes_json + "\n}\n";
}

std::string triangleGltfNodes(const std::string& nodes_json,
                              const std::string& scene_name,
                              const std::string& node_indices) {
  return std::string("{\n") + kTriangleGltfBody +
         ",\n  \"scene\": 0,\n  \"scenes\": [{ \"name\": \"" + scene_name +
         "\", \"nodes\": " + node_indices + " }],\n  \"nodes\": " + nodes_json +
         "\n}\n";
}

const Blunder::SceneEntityDefinition* findEntity(const Blunder::Scene& scene,
                                                 const char* name) {
  for (const Blunder::SceneEntityDefinition& entity : scene.getEntities()) {
    if (entity.name == name) {
      return &entity;
    }
  }
  return nullptr;
}

size_t liveMeshRendererCount(const Blunder::SceneInstance& scene) {
  size_t count = 0;
  scene.forEachMeshRenderer(
      [&](Blunder::EntityId, const Blunder::MeshRendererComponent&) { ++count; });
  return count;
}

std::string assetIndexTwo(const char* id_a, const char* path_a, const char* id_b,
                          const char* path_b) {
  std::string json = "{\n  \"assets\": {\n";
  json += std::string("    \"") + id_a + "\": { \"name\": \"A\", \"filepath\": \"" +
          path_a + "\" }";
  if (id_b != nullptr) {
    json += std::string(",\n    \"") + id_b +
            "\": { \"name\": \"B\", \"filepath\": \"" + path_b + "\" }";
  }
  json += "\n  }\n}\n";
  return json;
}

void testBakerTwoInstancesUniqueNames() {
  using namespace Blunder;
  const fs::path root = makeTempRoot("two");
  writeTextFile(root / "assets" / "lib" / "box.gltf",
                triangleGltf("[{ \"name\": \"GEO-box\", \"mesh\": 0 }]", "box"));
  writeTextFile(root / "FlattenedWorld.gltf", triangleGltfNodes(
      R"([
        { "name": "Bush", "extras": { "instance_asset_id": "aaaaaaaaaaaaaaaa" },
          "translation": [1, 0, 0] },
        { "name": "Bush", "extras": { "instance_asset_id": "aaaaaaaaaaaaaaaa" },
          "translation": [2, 0, 0] },
        { "name": "Empty" }
      ])",
      "FlattenedWorld", "[0, 1, 2]"));
  writeTextFile(root / "asset_index.json",
                assetIndexTwo("aaaaaaaaaaaaaaaa", "assets/lib/box.gltf", nullptr,
                              nullptr));

  SceneFlattenOptions options;
  options.layout_gltf = root / "FlattenedWorld.gltf";
  options.asset_index_json = root / "asset_index.json";
  options.godot_root = root;
  Scene scene;
  const SceneFlattenStats stats = bakeSceneFlattenScene(options, scene);
  expect_true("1.1 bake ok", stats.success);
  expect_true("1.1 two layout", stats.layout_instances == 2);
  expect_true("1.1 Bush", findEntity(scene, "Bush") != nullptr);
  expect_true("1.1 Bush_1", findEntity(scene, "Bush_1") != nullptr);
  expect_true("1.1 Empty skipped", findEntity(scene, "Empty") == nullptr);
  expect_true("1.1 GEO-box not exploded under library",
              findEntity(scene, "GEO-box") == nullptr);
  expect_true("1.1 shared mesh guid on instances",
              findEntity(scene, "Bush") != nullptr &&
                  findEntity(scene, "Bush_1") != nullptr &&
                  findEntity(scene, "Bush")->mesh_virtual_path ==
                      findEntity(scene, "Bush_1")->mesh_virtual_path &&
                  !findEntity(scene, "Bush")->mesh_virtual_path.empty());
  eastl::string json;
  expect_true("1.1 serialize", SceneSerializer::serialize(scene, json));
  expect_true("1.1 no childScenes", json.find("childScenes") == eastl::string::npos);
  expect_true("1.1 no multiMesh", json.find("multiMesh") == eastl::string::npos &&
                                      json.find("MultiMesh") == eastl::string::npos);
  fs::remove_all(root);
}

void testSkipMissingId() {
  using namespace Blunder;
  const fs::path root = makeTempRoot("missing");
  writeTextFile(root / "assets" / "lib" / "box.gltf",
                triangleGltf("[{ \"name\": \"GEO-box\", \"mesh\": 0 }]", "box"));
  writeTextFile(root / "FlattenedWorld.gltf", triangleGltfNodes(
      R"([
        { "name": "Missing", "extras": { "instance_asset_id": "9c53197a476fa552" } },
        { "name": "Neighbor", "extras": { "instance_asset_id": "bbbbbbbbbbbbbbbb" } }
      ])",
      "FlattenedWorld", "[0, 1]"));
  writeTextFile(root / "asset_index.json",
                assetIndexTwo("bbbbbbbbbbbbbbbb", "assets/lib/box.gltf", nullptr,
                              nullptr));

  SceneFlattenOptions options;
  options.layout_gltf = root / "FlattenedWorld.gltf";
  options.asset_index_json = root / "asset_index.json";
  options.godot_root = root;
  Scene scene;
  const SceneFlattenStats stats = bakeSceneFlattenScene(options, scene);
  expect_true("1.2 bake ok", stats.success);
  expect_true("1.2 one layout", stats.layout_instances == 1);
  expect_true("1.2 skip missing id", stats.skipped_missing_id == 1);
  expect_true("1.2 neighbor kept", findEntity(scene, "Neighbor") != nullptr);
  expect_true("1.2 missing omitted", findEntity(scene, "Missing") == nullptr);
  fs::remove_all(root);
}

void testNestedLibraryAndMissingFile() {
  using namespace Blunder;
  const fs::path root = makeTempRoot("nested");
  writeTextFile(root / "assets" / "lib" / "leaf.gltf",
                triangleGltf("[{ \"name\": \"GEO-leaf\", \"mesh\": 0 }]", "leaf"));
  writeTextFile(
      root / "assets" / "lib" / "tree.gltf",
      triangleGltfNodes(
          R"([
            { "name": "GEO-tree", "mesh": 0 },
            { "name": "Needle", "extras": { "instance_asset_id": "cccccccccccccccc" },
              "translation": [0, 1, 0] }
          ])",
          "tree", "[0, 1]"));
  writeTextFile(root / "FlattenedWorld.gltf", triangleGltfNodes(
      R"([
        { "name": "Tree", "extras": { "instance_asset_id": "dddddddddddddddd" } },
        { "name": "Tree", "extras": { "instance_asset_id": "dddddddddddddddd" } },
        { "name": "Ghost", "extras": { "instance_asset_id": "eeeeeeeeeeeeeeee" } }
      ])",
      "FlattenedWorld", "[0, 1, 2]"));
  writeTextFile(
      root / "asset_index.json",
      "{\n  \"assets\": {\n"
      "    \"cccccccccccccccc\": { \"name\": \"leaf\", \"filepath\": \"assets/lib/leaf.gltf\" },\n"
      "    \"dddddddddddddddd\": { \"name\": \"tree\", \"filepath\": \"assets/lib/tree.gltf\" },\n"
      "    \"eeeeeeeeeeeeeeee\": { \"name\": \"ghost\", \"filepath\": \"assets/lib/missing.gltf\" }\n"
      "  }\n}\n");

  SceneFlattenOptions options;
  options.layout_gltf = root / "FlattenedWorld.gltf";
  options.asset_index_json = root / "asset_index.json";
  options.godot_root = root;
  Scene scene;
  const SceneFlattenStats stats = bakeSceneFlattenScene(options, scene);
  expect_true("1.3 bake ok", stats.success);
  expect_true("1.3 two layout", stats.layout_instances == 2);
  expect_true("1.3 two nested", stats.nested_instances == 2);
  expect_true("1.3 skip missing file", stats.skipped_missing_file == 1);
  const SceneEntityDefinition* needle = findEntity(scene, "Needle");
  const SceneEntityDefinition* needle_1 = findEntity(scene, "Needle_1");
  expect_true("1.3 needles exist", needle != nullptr && needle_1 != nullptr);
  expect_true("1.3 nested share guid on instances",
              needle != nullptr && needle_1 != nullptr &&
                  needle->mesh_virtual_path == needle_1->mesh_virtual_path &&
                  !needle->mesh_virtual_path.empty());
  const SceneEntityDefinition* tree = findEntity(scene, "Tree");
  expect_true("1.3 nested parent is layout",
              needle != nullptr && tree != nullptr && needle->parent_name == tree->name);
  expect_true("1.3 Tree instance has mesh",
              tree != nullptr && !tree->mesh_virtual_path.empty());
  expect_true("1.3 library GEO not exploded",
              findEntity(scene, "GEO-leaf") == nullptr &&
                  findEntity(scene, "GEO-tree") == nullptr);
  fs::remove_all(root);
}

std::string twoMeshPlateauLibraryGltf() {
  return std::string(R"({
  "asset": { "version": "2.0" },
  "meshes": [
    {
      "name": "Cube",
      "primitives": [{ "attributes": { "POSITION": 1 }, "indices": 0 }]
    },
    {
      "name": "Cube.007",
      "primitives": [{ "attributes": { "POSITION": 1 }, "indices": 0 }]
    }
  ],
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
  }],
  "scene": 0,
  "scenes": [{ "name": "LI-stone_plateau_001", "nodes": [0, 1] }],
  "nodes": [
    { "name": "GEO-stone_plateau_001", "mesh": 0 },
    { "name": "GEO-stone_plateau_snow_001", "mesh": 1, "translation": [0, 0.16, 0] }
  ]
}
)");
}

void testStonePlateauLibraryExpandsDeckGeo() {
  using namespace Blunder;
  const fs::path root = makeTempRoot("plateau");
  writeTextFile(root / "assets" / "lib" / "stone_plateaus" /
                    "LI-stone_plateau_001.gltf",
                twoMeshPlateauLibraryGltf());
  writeTextFile(root / "FlattenedWorld.gltf", triangleGltfNodes(
      R"([
        { "name": "LI-stone_plateau_001",
          "extras": { "instance_asset_id": "263f28f5235b5572" },
          "translation": [10, 0, 0] }
      ])",
      "FlattenedWorld", "[0]"));
  writeTextFile(root / "asset_index.json",
                assetIndexTwo("263f28f5235b5572",
                              "assets/lib/stone_plateaus/LI-stone_plateau_001.gltf",
                              nullptr, nullptr));

  SceneFlattenOptions options;
  options.layout_gltf = root / "FlattenedWorld.gltf";
  options.asset_index_json = root / "asset_index.json";
  options.godot_root = root;
  options.rules.multi_geo_library_tokens.push_back("stone_plateaus/");
  Scene scene;
  const SceneFlattenStats stats = bakeSceneFlattenScene(options, scene);
  expect_true("plateau bake ok", stats.success);
  const SceneEntityDefinition* instance = findEntity(scene, "LI-stone_plateau_001");
  const SceneEntityDefinition* body = findEntity(scene, "GEO-stone_plateau_001");
  const SceneEntityDefinition* deck =
      findEntity(scene, "GEO-stone_plateau_snow_001");
  expect_true("plateau instance grouping",
              instance != nullptr && instance->mesh_virtual_path.empty());
  expect_true("plateau body GEO restored",
              body != nullptr && !body->mesh_virtual_path.empty() &&
                  body->parent_name == "LI-stone_plateau_001");
  expect_true("plateau snow deck GEO restored",
              deck != nullptr && !deck->mesh_virtual_path.empty() &&
                  deck->parent_name == "LI-stone_plateau_001");
  expect_true("plateau body and deck are distinct meshes",
              body != nullptr && deck != nullptr &&
                  body->mesh_virtual_path != deck->mesh_virtual_path);
  expect_true("plateau deck keeps local up offset",
              deck != nullptr && std::fabs(deck->position.z - 0.16f) < 1e-4f);
  fs::remove_all(root);
}

std::string twoMeshWallLibraryGltf() {
  return std::string(R"({
  "asset": { "version": "2.0" },
  "meshes": [
    {
      "name": "Plane.004",
      "primitives": [{ "attributes": { "POSITION": 1 }, "indices": 0 }]
    },
    {
      "name": "Plane.016",
      "primitives": [
        { "attributes": { "POSITION": 1 }, "indices": 0 },
        { "attributes": { "POSITION": 1 }, "indices": 0 }
      ]
    }
  ],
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
  }],
  "scene": 0,
  "scenes": [{ "name": "LI-stone_wall_004", "nodes": [0, 1] }],
  "nodes": [
    { "name": "GEO-stone_wall_004", "mesh": 0 },
    { "name": "GEO-stone_wall_snow_004", "mesh": 1, "translation": [0.06, -0.05, 0] }
  ]
}
)");
}

void testStoneWallLibraryExpandsSnowGeo() {
  using namespace Blunder;
  const fs::path root = makeTempRoot("wallsnow");
  writeTextFile(root / "assets" / "lib" / "stone_walls" / "stone_walls" /
                    "LI-stone_wall_004.gltf",
                twoMeshWallLibraryGltf());
  writeTextFile(root / "FlattenedWorld.gltf", triangleGltfNodes(
      R"([
        { "name": "LI-stone_wall_004",
          "extras": { "instance_asset_id": "3b36775e9abdceeb" },
          "translation": [14, 0, 0] }
      ])",
      "FlattenedWorld", "[0]"));
  writeTextFile(root / "asset_index.json",
                assetIndexTwo("3b36775e9abdceeb",
                              "assets/lib/stone_walls/stone_walls/"
                              "LI-stone_wall_004.gltf",
                              nullptr, nullptr));

  SceneFlattenOptions options;
  options.layout_gltf = root / "FlattenedWorld.gltf";
  options.asset_index_json = root / "asset_index.json";
  options.godot_root = root;
  options.rules.multi_geo_library_tokens.push_back("stone_walls/");
  Scene scene;
  const SceneFlattenStats stats = bakeSceneFlattenScene(options, scene);
  expect_true("wall bake ok", stats.success);
  const SceneEntityDefinition* instance = findEntity(scene, "LI-stone_wall_004");
  const SceneEntityDefinition* body = findEntity(scene, "GEO-stone_wall_004");
  const SceneEntityDefinition* snow =
      findEntity(scene, "GEO-stone_wall_snow_004");
  const SceneEntityDefinition* snow_edge =
      findEntity(scene, "GEO-stone_wall_snow_004_1");
  expect_true("wall instance grouping",
              instance != nullptr && instance->mesh_virtual_path.empty());
  expect_true("wall body GEO restored",
              body != nullptr && !body->mesh_virtual_path.empty() &&
                  body->parent_name == "LI-stone_wall_004");
  expect_true("wall snow GEO restored",
              snow != nullptr && !snow->mesh_virtual_path.empty() &&
                  snow->parent_name == "LI-stone_wall_004");
  expect_true("wall snow edge primitive restored",
              snow_edge != nullptr && !snow_edge->mesh_virtual_path.empty() &&
                  snow_edge->parent_name == "LI-stone_wall_004");
  expect_true("wall body and snow are distinct meshes",
              body != nullptr && snow != nullptr &&
                  body->mesh_virtual_path != snow->mesh_virtual_path);
  expect_true("wall snow prims are distinct meshes",
              snow != nullptr && snow_edge != nullptr &&
                  snow->mesh_virtual_path != snow_edge->mesh_virtual_path);
  expect_true("wall snow keeps local offset",
              snow != nullptr && std::fabs(snow->position.x - 0.06f) < 1e-4f);
  fs::remove_all(root);
}

void testMetresAndNegativeScale() {
  using namespace Blunder;
  const fs::path root = makeTempRoot("trs");
  writeTextFile(root / "assets" / "lib" / "box.gltf",
                triangleGltf("[{ \"name\": \"GEO-box\", \"mesh\": 0 }]", "box"));
  writeTextFile(root / "FlattenedWorld.gltf", triangleGltfNodes(
      R"([
        { "name": "Far", "extras": { "instance_asset_id": "ffffffffffffffff" },
          "translation": [70, 0, 0], "scale": [-1, 1, 1] }
      ])",
      "FlattenedWorld", "[0]"));
  writeTextFile(root / "asset_index.json",
                assetIndexTwo("ffffffffffffffff", "assets/lib/box.gltf", nullptr,
                              nullptr));

  SceneFlattenOptions options;
  options.layout_gltf = root / "FlattenedWorld.gltf";
  options.asset_index_json = root / "asset_index.json";
  options.godot_root = root;
  Scene scene;
  const SceneFlattenStats stats = bakeSceneFlattenScene(options, scene);
  expect_true("1.4 bake ok", stats.success);
  const SceneEntityDefinition* far = findEntity(scene, "Far");
  expect_true("1.4 entity", far != nullptr);
  if (far != nullptr) {
    expect_true("1.4 metres not 0.008", std::fabs(far->position.x) > 1.0f);
    expect_true("1.4 translation ~70", std::fabs(far->position.x - 70.0f) < 0.01f);
    expect_true("1.4 negative scale kept", far->scale.x < 0.0f);
  }
  fs::remove_all(root);
}

void testBakerBakesColColliders() {
  using namespace Blunder;
  const fs::path root = makeTempRoot("colbake");
  writeTextFile(root / "assets" / "lib" / "box.gltf",
                triangleGltf("[{ \"name\": \"GEO-box\", \"mesh\": 0 }]", "box"));
  writeTextFile(root / "assets" / "sets" / "hub" / "ground.gltf",
                triangleGltfNodes(
                    R"([
                      { "name": "COL-ground", "mesh": 0 },
                      { "name": "COL-ice_detection", "mesh": 0, "translation": [0, 1, 0] },
                      { "name": "GEO-ground", "mesh": 0, "translation": [1, 0, 0] },
                      { "name": "GEO-water", "mesh": 0, "translation": [0, 0, 2] }
                    ])",
                    "ground", "[0, 1, 2, 3]"));
  writeTextFile(root / "FlattenedWorld.gltf", triangleGltfNodes(
      R"([
        { "name": "Ground", "extras": { "instance_asset_id": "1111111111111111" } },
        { "name": "COL-layout", "mesh": 0 },
        { "name": "Bush", "extras": { "instance_asset_id": "aaaaaaaaaaaaaaaa" } }
      ])",
      "FlattenedWorld", "[0, 1, 2]"));
  writeTextFile(
      root / "asset_index.json",
      "{\n  \"assets\": {\n"
      "    \"1111111111111111\": { \"name\": \"ground\", \"filepath\": "
      "\"assets/sets/hub/ground.gltf\" },\n"
      "    \"aaaaaaaaaaaaaaaa\": { \"name\": \"box\", \"filepath\": "
      "\"assets/lib/box.gltf\" }\n"
      "  }\n}\n");

  SceneFlattenOptions options;
  options.layout_gltf = root / "FlattenedWorld.gltf";
  options.asset_index_json = root / "asset_index.json";
  options.godot_root = root;
  options.rules.set_path_tokens.push_back("assets/sets/hub/");
  Scene scene;
  const SceneFlattenStats stats = bakeSceneFlattenScene(options, scene);
  expect_true("2.1 bake ok", stats.success);
  expect_true("2.1 one layout", stats.layout_instances == 1);
  expect_true("2.1 Ground grouping exists", findEntity(scene, "Ground") != nullptr);
  expect_true("2.1 Bush layout exists", findEntity(scene, "Bush") != nullptr);
  const SceneEntityDefinition* col_ground = findEntity(scene, "COL-ground");
  const SceneEntityDefinition* col_layout = findEntity(scene, "COL-layout");
  expect_true("2.1 COL-ground spawned", col_ground != nullptr);
  expect_true("2.1 COL-layout spawned", col_layout != nullptr);
  expect_true("2.1 COL-ground has collider",
              col_ground != nullptr && col_ground->has_collider);
  expect_true("2.1 COL-ground triangleMesh",
              col_ground != nullptr &&
                  col_ground->collider.shape == ColliderShapeKind::TriangleMesh);
  expect_true("2.1 COL-ground has triangles",
              col_ground != nullptr && !col_ground->collider.triangles.empty());
  expect_true("2.1 COL-ground no mesh",
              col_ground != nullptr && col_ground->mesh_virtual_path.empty());
  expect_true("2.1 detection COL skipped",
              findEntity(scene, "COL-ice_detection") == nullptr);
  expect_true("2.1 col collider count", stats.col_collider_entities >= 2);
  const SceneEntityDefinition* geo_ground = findEntity(scene, "GEO-ground");
  const SceneEntityDefinition* geo_water = findEntity(scene, "GEO-water");
  expect_true("2.1 GEO-ground spawned", geo_ground != nullptr);
  expect_true("2.1 GEO-water spawned", geo_water != nullptr);
  expect_true("2.1 two set GEO refs", stats.set_geo_mesh_refs == 2);
  expect_true("2.1 Ground grouping has no mesh",
              findEntity(scene, "Ground") != nullptr &&
                  findEntity(scene, "Ground")->mesh_virtual_path.empty());
  expect_true("2.1 GEO-ground has mesh",
              geo_ground != nullptr && !geo_ground->mesh_virtual_path.empty());
  expect_true("2.1 GEO-water has mesh",
              geo_water != nullptr && !geo_water->mesh_virtual_path.empty());
  expect_true("2.1 GEO share set mesh guid",
              geo_ground != nullptr && geo_water != nullptr &&
                  geo_ground->mesh_virtual_path == geo_water->mesh_virtual_path);
  expect_true("2.1 GEO-ground parent Ground",
              geo_ground != nullptr && geo_ground->parent_name == "Ground");
  if (geo_ground != nullptr) {
    expect_true("2.1 GEO-ground x metres",
                std::fabs(geo_ground->position.x - 1.0f) < 1e-4f);
  }
  if (geo_water != nullptr) {
    expect_true("2.1 GEO-water engine Y from glTF Z",
                std::fabs(geo_water->position.y + 2.0f) < 1e-4f);
  }
  bool any_inactive = false;
  for (const SceneEntityDefinition& entity : scene.getEntities()) {
    if (!entity.active) {
      any_inactive = true;
    }
  }
  expect_true("2.1 no active:false placeholders", !any_inactive);
  eastl::string json;
  expect_true("2.1 serialize", SceneSerializer::serialize(scene, json));
  expect_true("2.1 json has no active false",
              json.find("\"active\": false") == eastl::string::npos);
  expect_true("2.1 json has collider",
              json.find("\"collider\"") != eastl::string::npos);
  expect_true("2.1 json has triangleMesh",
              json.find("\"triangleMesh\"") != eastl::string::npos);
  fs::remove_all(root);
}

void testBakerBakesPrimitiveCollisionInfo() {
  using namespace Blunder;
  const fs::path root = makeTempRoot("colprim");

  // Solid tree with Cylinder (shape=3) + Sphere (shape=0)
  writeTextFile(
      root / "assets" / "lib" / "trees" / "pine_trees" / "LI-pine_test.gltf",
      triangleGltfNodes(
          R"([
            { "name": "GEO-pine_test", "mesh": 0 },
            { "name": "COL-pine_trunk",
              "translation": [0, 1.0, 0],
              "extras": { "collision_info": { "type": "PRIMITIVE", "shape": 3, "radius": 0.4, "height": 2.2, "size": [1, 1, 1] } } },
            { "name": "COL-pine_crown",
              "translation": [0, 3.0, 0],
              "extras": { "collision_info": { "type": "PRIMITIVE", "shape": 0, "radius": 0.9 } } }
          ])",
          "pine_test", "[0, 1, 2]"));

  // Solid fence plank with Box (shape=1) + willow root Capsule (shape=2)
  writeTextFile(
      root / "assets" / "lib" / "fence_parts" / "LI-fence_test.gltf",
      triangleGltfNodes(
          R"([
            { "name": "GEO-fence_test", "mesh": 0 },
            { "name": "COL-fence_box",
              "translation": [0, 0.5, 0],
              "extras": { "collision_info": { "type": "PRIMITIVE", "shape": 1, "size": [3.0, 0.2, 1.0] } } },
            { "name": "COL-fence_cap",
              "translation": [2.0, 0.6, 0],
              "extras": { "collision_info": { "type": "PRIMITIVE", "shape": 2, "radius": 0.3, "height": 1.4 } } }
          ])",
          "fence_test", "[0, 1, 2]"));

  // Walk-through grass Area (shrubs_and_grass/) with Box (shape=1)
  writeTextFile(
      root / "assets" / "lib" / "shrubs_and_grass" / "grass" / "LI-grass_test.gltf",
      triangleGltfNodes(
          R"([
            { "name": "GEO-grass_test", "mesh": 0 },
            { "name": "COL-grass_area",
              "translation": [0, 0.4, 0],
              "extras": { "collision_info": { "type": "PRIMITIVE", "shape": 1, "size": [0.6, 0.2, 0.8] } } }
          ])",
          "grass_test", "[0, 1]"));

  writeTextFile(
      root / "FlattenedWorld.gltf",
      triangleGltfNodes(
          R"([
            { "name": "Pine", "translation": [5, 0, 0], "scale": [2, 2, 2],
              "extras": { "instance_asset_id": "1111111111111111" } },
            { "name": "Fence", "translation": [-4, 0, 0],
              "extras": { "instance_asset_id": "2222222222222222" } },
            { "name": "Grass", "translation": [0, 0, 0],
              "extras": { "instance_asset_id": "3333333333333333" } }
          ])",
          "FlattenedWorld", "[0, 1, 2]"));

  writeTextFile(
      root / "asset_index.json",
      "{\n  \"assets\": {\n"
      "    \"1111111111111111\": { \"name\": \"pine\", \"filepath\": \"assets/lib/trees/pine_trees/LI-pine_test.gltf\" },\n"
      "    \"2222222222222222\": { \"name\": \"fence\", \"filepath\": \"assets/lib/fence_parts/LI-fence_test.gltf\" },\n"
      "    \"3333333333333333\": { \"name\": \"grass\", \"filepath\": \"assets/lib/shrubs_and_grass/grass/LI-grass_test.gltf\" }\n"
      "  }\n}\n");

  SceneFlattenOptions options;
  options.layout_gltf = root / "FlattenedWorld.gltf";
  options.asset_index_json = root / "asset_index.json";
  options.godot_root = root;
  options.rules.area_only_collider_tokens.push_back("shrubs_and_grass/");
  options.rules.gameplay_group_rules.push_back(
      {"shrubs_and_grass/grass/", {"ToppleFoliage", "CollisionGrass"}});
  Scene scene;
  const SceneFlattenStats stats = bakeSceneFlattenScene(options, scene);
  expect_true("prim bake ok", stats.success);
  expect_true("prim total colliders == 5", stats.col_collider_entities == 5);
  expect_true("prim box count == 2", stats.col_box_entities == 2);
  expect_true("prim sphere count == 1", stats.col_sphere_entities == 1);
  expect_true("prim capsule count == 1", stats.col_capsule_entities == 1);
  expect_true("prim cylinder count == 1", stats.col_cylinder_entities == 1);
  expect_true("prim trimesh count == 0", stats.col_trimesh_entities == 0);
  expect_true("prim static count == 4", stats.col_static_entities == 4);
  expect_true("prim area count == 1", stats.col_area_entities == 1);
  expect_true("prim topple foliage tagged", stats.topple_foliage_entities == 1);

  const SceneEntityDefinition* trunk = findEntity(scene, "COL-pine_trunk");
  expect_true("prim trunk is static cylinder",
              trunk != nullptr && trunk->has_collider &&
                  trunk->collider.shape == ColliderShapeKind::Cylinder &&
                  trunk->collider.body_kind == ColliderBodyKind::Static &&
                  trunk->collider.layer == 1u);

  const SceneEntityDefinition* fence_box = findEntity(scene, "COL-fence_box");
  expect_true("prim fence box half extents Z-up",
              fence_box != nullptr && fence_box->has_collider &&
                  fence_box->collider.shape == ColliderShapeKind::Box &&
                  std::fabs(fence_box->collider.box_half_extents.x - 1.5f) < 1e-4f &&
                  std::fabs(fence_box->collider.box_half_extents.y - 0.1f) < 1e-4f &&
                  std::fabs(fence_box->collider.box_half_extents.z - 0.5f) < 1e-4f);

  const SceneEntityDefinition* grass_area = findEntity(scene, "COL-grass_area");
  expect_true("prim grass is layer-16 area",
              grass_area != nullptr && grass_area->has_collider &&
                  grass_area->collider.shape == ColliderShapeKind::Box &&
                  grass_area->collider.body_kind == ColliderBodyKind::Area &&
                  grass_area->collider.layer == 16u);

  // Live PhysicsManager test: scaled pine trunk blocks raycast at scaled radius (0.4*2=0.8),
  // grass area is skipped when collide_with_areas=false and hit when collide_with_areas=true.
  SceneInstance instance;
  instance.instantiate(scene);
  PhysicsManager physics;
  physics.rebuild(instance);

  PhysicsSceneHit hit{};
  const bool hit_grass_solid = physics.raycast(
      instance, Vec3(0.0f, -2.0f, 0.4f), Vec3(0.0f, 1.0f, 0.0f), 4.0f, 0xFFFFFFFFu,
      false, hit);
  expect_true("prim grass area does not block solid ray", !hit_grass_solid);

  const bool hit_grass_area = physics.raycast(
      instance, Vec3(0.0f, -2.0f, 0.4f), Vec3(0.0f, 1.0f, 0.0f), 4.0f, 16u,
      true, hit);
  expect_true("prim grass area detected by area query", hit_grass_area && hit.is_area);

  // Pine is at x=5, scale=2 -> trunk center (5, 0, 2.0), scaled radius=0.8 -> edge at x=4.2
  const bool hit_scaled_trunk = physics.raycast(
      instance, Vec3(2.0f, 0.0f, 2.0f), Vec3(1.0f, 0.0f, 0.0f), 5.0f, 1u,
      false, hit);
  expect_true("prim scaled pine trunk blocks solid ray",
              hit_scaled_trunk && hit.distance > 2.0f && hit.distance < 2.4f);

  // Fence box at x=-4, half_extents=(1.5, 0.1, 0.5) -> hit from y=-2 at distance ~1.9
  const bool hit_fence = physics.raycast(
      instance, Vec3(-4.0f, -2.0f, 0.5f), Vec3(0.0f, 1.0f, 0.0f), 4.0f, 1u,
      false, hit);
  expect_true("prim fence box blocks solid ray",
              hit_fence && hit.distance > 1.8f && hit.distance < 2.0f);

  physics.unbind(&instance);
  fs::remove_all(root);
}

void testColBakeAttachesOnImport() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempRoot("import");
  fs::create_directories(project / "Assets" / "Meshes");
  fs::create_directories(project / "Resources" / "Models");

  writeTextFile(project / "Resources" / "Models" / "set.gltf",
                triangleGltfNodes(
                    R"([
                      { "name": "COL-ground", "mesh": 0 },
                      { "name": "COL-snow_detection", "mesh": 0 },
                      { "name": "GEO-ground", "mesh": 0, "translation": [1, 0, 0] }
                    ])",
                    "set", "[0, 1, 2]"));
  writeTextFile(project / "Assets" / "Meshes" / "set.mesh.yaml",
                "type: Mesh\n"
                "guid: aaaaaaaa-bbbb-4ccc-8ddd-111111111111\n"
                "source: resources/Models/set.gltf\n"
                "import:\n  materials: true\n  animations: false\n  scale: 1\n");

  writeTextFile(project / "Resources" / "Models" / "extras.gltf",
                triangleGltfNodes(
                    R"([
                      { "name": "GEO-box", "mesh": 0 },
                      { "name": "LI-bush",
                        "extras": { "instance_asset_id": "9c53197a476fa552" } }
                    ])",
                    "extras", "[0, 1]"));
  writeTextFile(project / "Assets" / "Meshes" / "extras.mesh.yaml",
                "type: Mesh\n"
                "guid: aaaaaaaa-bbbb-4ccc-8ddd-222222222222\n"
                "source: resources/Models/extras.gltf\n"
                "import:\n  materials: true\n  animations: false\n  scale: 1\n");

  FileSystem file_system;
  FileSystemInitInfo fs_init;
  fs_init.project_root = project;
  file_system.initialize(fs_init);
  AssetManager manager;
  AssetManagerInitInfo am_init;
  am_init.file_system = &file_system;
  manager.initialize(am_init);

  SceneInstance col_scene;
  const EntityId col_parent =
      col_scene.createEntity("Set", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const GltfSceneImporter::ImportResult col_result =
      GltfSceneImporter::importUnderEntity(
          &manager, eastl::string("assets/Meshes/set.mesh.yaml"), col_scene,
          col_parent);
  expect_true("2.1 attach GEO", col_result.success);
  expect_true("2.1 GEO entity spawned",
              isValid(col_scene.findEntityByName("GEO-ground")));
  const EntityId geo_prim = col_scene.findEntityByName("GEO-ground_prim0");
  expect_true("2.1 GEO primitive has MeshRenderer",
              isValid(geo_prim) && col_scene.getMeshRenderer(geo_prim) != nullptr);
  const EntityId col_ground = col_scene.findEntityByName("COL-ground");
  expect_true("2.1 COL entity spawned", isValid(col_ground));
  expect_true("2.1 COL has collider",
              isValid(col_ground) && col_scene.getCollider(col_ground) != nullptr);
  expect_true("2.1 COL no MeshRenderer",
              isValid(col_ground) && col_scene.getMeshRenderer(col_ground) == nullptr);
  expect_true("2.1 detection COL skipped",
              !isValid(col_scene.findEntityByName("COL-snow_detection")));
  expect_true("2.1 at least one renderer", liveMeshRendererCount(col_scene) >= 1u);

  SceneInstance extras_scene;
  const EntityId extras_parent = extras_scene.createEntity(
      "Root", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const GltfSceneImporter::ImportResult extras_result =
      GltfSceneImporter::importUnderEntity(
          &manager, eastl::string("assets/Meshes/extras.mesh.yaml"), extras_scene,
          extras_parent);
  expect_true("2.2 import extras does not fail", extras_result.success);
  expect_true("2.2 GEO kept", isValid(extras_scene.findEntityByName("GEO-box")));
  expect_true("2.2 instance extras not spawned",
              !isValid(extras_scene.findEntityByName("LI-bush")));

  manager.shutdown();
  file_system.shutdown();
  fs::remove_all(project);
}

void testAttachMeshAssetsBindWithoutGraphImport() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempRoot("attachguid");
  fs::create_directories(project / "Assets" / "Meshes");
  fs::create_directories(project / "Resources" / "Models");

  writeTextFile(project / "Resources" / "Models" / "box.gltf",
                triangleGltf("[{ \"name\": \"GEO-box\", \"mesh\": 0 }]", "box"));
  writeTextFile(project / "Assets" / "Meshes" / "box.mesh.yaml",
                "type: Mesh\n"
                "guid: aaaaaaaa-bbbb-4ccc-8ddd-333333333333\n"
                "source: resources/Models/box.gltf\n"
                "import:\n  materials: true\n  animations: false\n  scale: 1\n");

  FileSystem file_system;
  FileSystemInitInfo fs_init;
  fs_init.project_root = project;
  file_system.initialize(fs_init);
  AssetManager manager;
  AssetManagerInitInfo am_init;
  am_init.file_system = &file_system;
  manager.initialize(am_init);

  Scene scene;
  SceneEntityDefinition bush;
  bush.name = "Bush";
  bush.position = Vec3(1.0f, 0.0f, 0.0f);
  bush.mesh_virtual_path = "assets/Meshes/box.mesh.yaml";
  SceneEntityDefinition bush_1;
  bush_1.name = "Bush_1";
  bush_1.position = Vec3(2.0f, 0.0f, 0.0f);
  bush_1.mesh_virtual_path = "assets/Meshes/box.mesh.yaml";
  scene.getEntities().push_back(eastl::move(bush));
  scene.getEntities().push_back(eastl::move(bush_1));

  SceneInstance instance;
  instance.instantiate(scene);
  GltfSceneImporter::attachEntityMeshes(&manager, instance, scene);

  expect_true("4.2 entity count stays two", instance.getEntityCount() == 2u);
  expect_true("4.2 no glTF child explosion",
              !isValid(instance.findEntityByName("GEO-box")) &&
                  !isValid(instance.findEntityByName("GEO-box_prim0")));
  const EntityId a = instance.findEntityByName("Bush");
  const EntityId b = instance.findEntityByName("Bush_1");
  expect_true("4.2 Bush MeshRenderer",
              isValid(a) && instance.getMeshRenderer(a) != nullptr &&
                  instance.getMeshRenderer(a)->mesh);
  expect_true("4.2 Bush_1 MeshRenderer",
              isValid(b) && instance.getMeshRenderer(b) != nullptr &&
                  instance.getMeshRenderer(b)->mesh);
  expect_true("4.2 shared Mesh Asset pointer",
              isValid(a) && isValid(b) &&
                  instance.getMeshRenderer(a)->mesh ==
                      instance.getMeshRenderer(b)->mesh);
  expect_true("4.2 two live renderers", liveMeshRendererCount(instance) == 2u);

  manager.shutdown();
  file_system.shutdown();
  fs::remove_all(project);
}

void testStartupSceneOpenPath() {
  using namespace Blunder;
  expect_true(
      "4.1 startup_scene after env empty",
      resolveWindowedLiveScenePath("", "", "", "", "assets/Scenes/pick_test.scene.asset",
                                   "assets/Scenes/startup.scene.asset") ==
          "assets/Scenes/startup.scene.asset");
  expect_true("4.1 pick_test when startup_scene absent",
              resolveWindowedLiveScenePath("", "", "", "",
                                           "assets/Scenes/pick_test.scene.asset",
                                           "") == "assets/Scenes/pick_test.scene.asset");
  expect_true(
      "4.1 cli still wins",
      resolveWindowedLiveScenePath("assets/Scenes/cli.scene.asset", "", "", "",
                                   "assets/Scenes/pick_test.scene.asset",
                                   "assets/Scenes/startup.scene.asset") ==
          "assets/Scenes/cli.scene.asset");

  const fs::path project = makeTempRoot("open");
  fs::create_directories(project / "Assets" / "Scenes");
  FileSystem missing;
  FileSystemInitInfo missing_init;
  missing_init.project_root = project;
  missing.initialize(missing_init);
  expect_true("4.1 missing project.blunder returns empty",
              projectStartupScenePathIfExists(missing).empty());
  ProjectInfo info;
  info.root = project;
  info.name = "FlattenOpenTest";
  info.startup_scene = "assets/Scenes/startup.scene.asset";
  expect_true("4.1 write project.blunder", writeProjectInfo(info));
  expect_true("4.1 missing scene file returns empty",
              projectStartupScenePathIfExists(missing).empty());
  writeTextFile(project / "Assets" / "Scenes" / "startup.scene.asset", "{}\n");
  expect_true("4.1 existing file returns configured virtual path",
              projectStartupScenePathIfExists(missing) ==
                  "assets/Scenes/startup.scene.asset");
  missing.shutdown();
  fs::remove_all(project);
}

void testExternalLargeSceneOpenTiming() {
  using namespace Blunder;
  ensureLogger();

  const char* env = std::getenv("BLUNDER_LARGE_SCENE_PROJECT_ROOT");
  if (env == nullptr || env[0] == '\0') {
    std::fprintf(
        stdout,
        "SKIP external large scene timing (set BLUNDER_LARGE_SCENE_PROJECT_ROOT)\n");
    return;
  }
  const fs::path project_root(env);
  eastl::string scene_virtual_path;
  if (const char* scene_env = std::getenv("BLUNDER_LARGE_SCENE_PATH");
      scene_env != nullptr && scene_env[0] != '\0') {
    scene_virtual_path = scene_env;
  } else {
    ProjectInfo info;
    if (readProjectFile(project_root, info)) {
      scene_virtual_path = info.startup_scene;
    }
  }
  if (scene_virtual_path.empty()) {
    std::fprintf(stdout,
                 "skip external large scene timing (no BLUNDER_LARGE_SCENE_PATH "
                 "or project.blunder startup_scene)\n");
    return;
  }

  FileSystem file_system;
  FileSystemInitInfo fs_init;
  fs_init.project_root = project_root;
  file_system.initialize(fs_init);

  eastl::string rel_scene = scene_virtual_path;
  if (rel_scene.size() >= 7 &&
      (rel_scene.substr(0, 7) == "assets/" ||
       rel_scene.substr(0, 7) == "Assets/")) {
    rel_scene = rel_scene.substr(7);
  }
  const fs::path scene_file =
      file_system.resolveAsset(fs::path(rel_scene.c_str()));
  if (!fs::exists(scene_file)) {
    std::fprintf(stdout, "skip external large scene timing (missing %s)\n",
                 scene_file.string().c_str());
    file_system.shutdown();
    return;
  }

  auto registry = eastl::make_shared<AssetRegistry>();
  registry->initialize(&file_system);
  g_runtime_global_context.m_asset_registry = registry;

  AssetManager manager;
  AssetManagerInitInfo am_init;
  am_init.file_system = &file_system;
  manager.initialize(am_init);

  SceneSystem scenes;
  scenes.initialize(SceneSystemInitInfo{&manager});

  const auto begin = std::chrono::steady_clock::now();
  const eastl::shared_ptr<SceneInstance> instance =
      scenes.loadScene(scene_virtual_path);
  const double open_ms = std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - begin)
                             .count();
  std::fprintf(stdout,
               "External large scene open: %.1f ms entities=%zu renderers=%zu "
               "gltf_opens=%zu\n",
               open_ms, instance ? instance->getEntityCount() : 0u,
               instance ? liveMeshRendererCount(*instance) : 0u,
               manager.gltfDocumentOpenCount());

  size_t col_total = 0;
  size_t col_box = 0;
  size_t col_sphere = 0;
  size_t col_capsule = 0;
  size_t col_cylinder = 0;
  size_t col_trimesh = 0;
  size_t col_static = 0;
  size_t col_area = 0;
  if (instance) {
    instance->forEachCollider([&](EntityId, const ColliderComponent& col) {
      ++col_total;
      switch (col.shape) {
        case ColliderShapeKind::Box:
          ++col_box;
          break;
        case ColliderShapeKind::Sphere:
          ++col_sphere;
          break;
        case ColliderShapeKind::Capsule:
          ++col_capsule;
          break;
        case ColliderShapeKind::Cylinder:
          ++col_cylinder;
          break;
        case ColliderShapeKind::TriangleMesh:
          ++col_trimesh;
          break;
      }
      if (col.body_kind == ColliderBodyKind::Area) {
        ++col_area;
      } else {
        ++col_static;
      }
    });
  }
  std::fprintf(
      stdout,
      "External large scene colliders: total=%zu (box=%zu sphere=%zu capsule=%zu "
      "cylinder=%zu trimesh=%zu static=%zu area=%zu)\n",
      col_total, col_box, col_sphere, col_capsule, col_cylinder, col_trimesh,
      col_static, col_area);

  if (instance && col_total >= 1000u) {
    expect_true("large scene primitive boxes baked", col_box >= 2400u);
    expect_true("large scene primitive cylinders+capsules baked",
                (col_cylinder + col_capsule) >= 4100u);
    expect_true("large scene static trimeshes preserved", col_trimesh >= 139u);
    expect_true("large scene static colliders > 3000", col_static >= 3000u);
    expect_true("large scene area colliders > 3000", col_area >= 3000u);

    PhysicsManager physics;
    const auto phys_begin = std::chrono::steady_clock::now();
    physics.rebuild(*instance);
    const double rebuild_ms = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - phys_begin)
                                  .count();

    const auto tick_begin = std::chrono::steady_clock::now();
    physics.tick(1.0f / 60.0f, true, false);
    const double tick_ms = std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - tick_begin)
                               .count();

    EntityId probe_entity = k_invalid_entity_id;
    instance->forEachCharacterController(
        [&](EntityId eid, const CharacterControllerComponent&) {
          if (!isValid(probe_entity)) {
            probe_entity = eid;
          }
        });
    Vec3 probe_pos(0.0f, 0.0f, 1.0f);
    if (isValid(probe_entity)) {
      probe_pos = Vec3(instance->getWorldMatrix(probe_entity)[3]);
    }
    PhysicsSceneHit ground_hit{};
    const bool hit_ground = physics.raycast(
        *instance, probe_pos + Vec3(0.0f, 0.0f, 3.0f), Vec3(0.0f, 0.0f, -1.0f),
        10.0f, 1u, false, ground_hit);
    expect_true("large scene ground raycast hits under probe", hit_ground);

    bool hit_obstacle = false;
    instance->forEachCollider([&](EntityId eid, const ColliderComponent& col) {
      if (hit_obstacle ||
          (col.shape != ColliderShapeKind::Cylinder &&
           col.shape != ColliderShapeKind::Capsule) ||
          col.body_kind != ColliderBodyKind::Static) {
        return;
      }
      const Vec3 center = Vec3(instance->getWorldMatrix(eid)[3]);
      PhysicsSceneHit obs_hit{};
      if (physics.raycast(*instance, center + Vec3(-4.0f, 0.0f, 0.0f),
                          Vec3(1.0f, 0.0f, 0.0f), 8.0f, 1u, false, obs_hit)) {
        hit_obstacle = true;
      }
    });
    expect_true("large scene static cylinder/capsule obstacle blocks solid raycast",
                hit_obstacle);

    const auto sweep_begin = std::chrono::steady_clock::now();
    for (int i = 0; i < 60; ++i) {
      PhysicsSceneHit sweep_hit{};
      (void)physics.shapecast(*instance, PhysicsSweepShape::Sphere,
                              probe_pos + Vec3(0.0f, 0.0f, 0.5f),
                              glm::identity<Quat>(), Vec3(0.0f), 0.35f, 0.0f,
                              0.0f, Vec3(1.0f, 0.0f, 0.0f), 0.5f, 1u, false,
                              sweep_hit);
    }
    const double sweep60_ms = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - sweep_begin)
                                  .count();
    std::fprintf(
        stdout,
        "External large scene physics: rebuild=%.1fms tick=%.2fms 60x_shapecast=%.2fms "
        "ground_hit=%d(dist=%.2f) obstacle_hit=%d\n",
        rebuild_ms, tick_ms, sweep60_ms, hit_ground ? 1 : 0,
        ground_hit.distance, hit_obstacle ? 1 : 0);
    expect_true("large scene 60Hz physics tick under 50ms", tick_ms < 50.0);
    expect_true("large scene 60x shapecast under 250ms", sweep60_ms < 250.0);
    physics.unbind(instance.get());
  }

  expect_true("large scene loadScene returned", instance != nullptr);
  expect_true("large scene entity count",
              instance && instance->getEntityCount() >= 10000u);
  expect_true("large scene mesh bind not glTF reimport",
              instance && liveMeshRendererCount(*instance) >= 10000u);
  expect_true("large scene attach not per-instance glTF import",
              manager.gltfDocumentOpenCount() <= 400u);
  expect_true("large scene open under 10s", open_ms < 10000.0);

  size_t textured_renderers = 0;
  eastl::vector<eastl::string> sample_mesh_paths;
  if (instance) {
    instance->forEachMeshRenderer(
        [&](EntityId, const MeshRendererComponent& renderer) {
          const eastl::shared_ptr<MaterialAsset> material =
              renderer.material
                  ? renderer.material
                  : (renderer.mesh ? renderer.mesh->getMaterialAsset() : nullptr);
          if (material && material->hasBaseColorTexture()) {
            ++textured_renderers;
            if (sample_mesh_paths.size() < 3u && renderer.mesh) {
              const eastl::string& vp = renderer.mesh->getVirtualPath();
              if (!vp.empty()) {
                bool dup = false;
                for (const eastl::string& existing : sample_mesh_paths) {
                  if (existing == vp) {
                    dup = true;
                    break;
                  }
                }
                if (!dup) {
                  sample_mesh_paths.push_back(vp);
                }
              }
            }
          }
        });
  }
  std::fprintf(stdout, "External large scene textured renderers: %zu / %zu\n",
               textured_renderers,
               instance ? liveMeshRendererCount(*instance) : 0u);
  expect_true("large scene meshes have albedo after attach",
              instance &&
                  textured_renderers * 10u >
                      liveMeshRendererCount(*instance) * 9u);

  for (size_t i = 0; i < sample_mesh_paths.size(); ++i) {
    const eastl::shared_ptr<MeshAsset> mesh =
        manager.loadMesh(sample_mesh_paths[i]);
    const bool ok = mesh && mesh->getMaterialAsset() &&
                    mesh->getMaterialAsset()->hasBaseColorTexture();
    expect_true("sample mesh albedo", ok);
  }

  if (!sample_mesh_paths.empty()) {
    const size_t opens_after_bind = manager.gltfDocumentOpenCount();
    manager.invalidateMeshCache(sample_mesh_paths[0]);
    const eastl::shared_ptr<MeshAsset> reloaded =
        manager.loadMesh(sample_mesh_paths[0]);
    expect_true("sample mesh sidecar reload has albedo",
                reloaded && reloaded->getMaterialAsset() &&
                    reloaded->getMaterialAsset()->hasBaseColorTexture());
    expect_true("sample mesh sidecar reload skips glTF",
                manager.gltfDocumentOpenCount() == opens_after_bind);
  }

  const size_t hydrated = manager.tickDeferredGltfMaterials(~0u);
  std::fprintf(stdout,
               "External large scene deferred materials leftover=%zu hydrated=%zu\n",
               manager.pendingGltfMaterialCount(), hydrated);
  expect_true("large scene hydrates during attach, not 2/frame",
              manager.pendingGltfMaterialCount() == 0u);
  expect_true("large scene deferred drain empty", hydrated == 0u);

  scenes.shutdown();
  manager.shutdown();
  g_runtime_global_context.m_asset_registry.reset();
  registry->shutdown();
  file_system.shutdown();
}

void testPromotePondIceFilmToOpaque() {
  using namespace Blunder;
  Asset::Meta tex_meta;
  tex_meta.virtual_path =
      "resources/flattened/assets/textures/ice_surface_squiggles-albedo.png";
  auto tex = eastl::make_shared<Texture2DAsset>(
      eastl::move(tex_meta), 1u, 1u, 4u, eastl::vector<uint8_t>{0, 0, 0, 0});
  Asset::Meta mat_meta;
  mat_meta.virtual_path = "pond_water_surface";
  auto ice = eastl::make_shared<MaterialAsset>(
      eastl::move(mat_meta), glm::vec4(1.0f, 1.0f, 1.0f, 0.2f), AssetHandle{},
      tex, nullptr, nullptr, nullptr, glm::vec3(0.15f), glm::vec3(1.0f),
      glm::vec3(0.9f), 8.0f, 0.9f, 1.0f, cgltf_alpha_mode_blend, 0.5f, true,
      false);
  expect_true("ice film starts transparent", ice->usesForwardTransparentPass());
  ice->applyWaterSurfaceFilmRules(true);
  expect_true("ice film becomes opaque", !ice->usesForwardTransparentPass());
  expect_true("ice film alpha 1", ice->getBaseColorFactor().a >= 0.999f);
  expect_true("ice film dielectric", ice->getMetallicFactor() < 0.01f);

  Asset::Meta bubble_tex_meta;
  bubble_tex_meta.virtual_path =
      "resources/Models/underwater_bubbles.png";
  auto bubble_tex = eastl::make_shared<Texture2DAsset>(
      eastl::move(bubble_tex_meta), 1u, 1u, 4u,
      eastl::vector<uint8_t>{0, 0, 0, 0});
  Asset::Meta bubble_meta;
  bubble_meta.virtual_path = "underwater_bubbles";
  auto bubbles = eastl::make_shared<MaterialAsset>(
      eastl::move(bubble_meta), glm::vec4(0.68f, 0.77f, 1.0f, 0.2f),
      AssetHandle{}, bubble_tex, nullptr, nullptr, nullptr, glm::vec3(0.15f),
      glm::vec3(1.0f), glm::vec3(0.4f), 32.0f, 0.0f, 0.9f,
      cgltf_alpha_mode_blend, 0.5f, true, false);
  bubbles->applyWaterSurfaceFilmRules(false);
  expect_true("non-promoted film stays transparent",
              bubbles->usesForwardTransparentPass());
}

void testMissingIdAliasAndGameplayGroups() {
  using namespace Blunder;
  const fs::path root = makeTempRoot("alias_groups");
  writeTextFile(
      root / "assets" / "lib" / "shrubs_and_grass" / "bushlets_blue_delicate" /
          "LI-bushlet_blue_delicate_005.gltf",
      triangleGltfNodes(
          R"([
            { "name": "GEO-bushlet", "mesh": 0 },
            { "name": "COL-bushlet",
              "extras": { "collision_info": { "type": "PRIMITIVE", "shape": 1, "size": [0.6, 0.6, 0.5] } } }
          ])",
          "bushlet005", "[0, 1]"));
  writeTextFile(
      root / "assets" / "lib" / "bushes" / "bushes_small" / "LI-bush_small_001.gltf",
      triangleGltf("[{ \"name\": \"GEO-bush\", \"mesh\": 0 }]", "bush001"));
  writeTextFile(
      root / "FlattenedWorld.gltf",
      triangleGltfNodes(
          R"([
            { "name": "LI-bushlet_blue_delicate_006",
              "extras": { "instance_asset_id": "9c53197a476fa552" } },
            { "name": "LI-bush_small_001",
              "extras": { "instance_asset_id": "1234567890abcdef" } }
          ])",
          "FlattenedWorld", "[0, 1]"));
  writeTextFile(
      root / "asset_index.json",
      "{\n  \"assets\": {\n"
      "    \"fae26a3047162dca\": { \"name\": \"LI-bushlet_blue_delicate_005\", \"filepath\": \"assets/lib/shrubs_and_grass/bushlets_blue_delicate/LI-bushlet_blue_delicate_005.gltf\" },\n"
      "    \"1234567890abcdef\": { \"name\": \"LI-bush_small_001\", \"filepath\": \"assets/lib/bushes/bushes_small/LI-bush_small_001.gltf\" }\n"
      "  }\n}\n");

  SceneFlattenOptions options;
  options.layout_gltf = root / "FlattenedWorld.gltf";
  options.asset_index_json = root / "asset_index.json";
  options.godot_root = root;
  options.rules.area_only_collider_tokens.push_back("shrubs_and_grass/");
  options.rules.missing_asset_id_aliases.push_back(
      {"9c53197a476fa552", "fae26a3047162dca"});
  options.rules.gameplay_group_rules.push_back(
      {"assets/lib/bushes/", {"WiggleBush"}});
  options.rules.gameplay_group_rules.push_back(
      {"shrubs_and_grass/", {"ToppleFoliage", "TrippingHazard"}});
  Scene scene;
  const SceneFlattenStats stats = bakeSceneFlattenScene(options, scene);
  expect_true("alias bake ok", stats.success);
  expect_true("alias count == 1", stats.aliased_missing_id == 1);
  expect_true("alias skipped == 0", stats.skipped_missing_id == 0);
  expect_true("alias topple foliage == 1", stats.topple_foliage_entities == 1);
  expect_true("alias wiggle bush == 1", stats.wiggle_bush_entities == 1);

  const SceneEntityDefinition* delicate = findEntity(scene, "LI-bushlet_blue_delicate_006");
  const SceneEntityDefinition* bush = findEntity(scene, "LI-bush_small_001");
  bool has_topple = false;
  if (delicate != nullptr) {
    for (const eastl::string& g : delicate->groups) {
      if (g == "ToppleFoliage") {
        has_topple = true;
      }
    }
  }
  bool has_wiggle = false;
  if (bush != nullptr) {
    for (const eastl::string& g : bush->groups) {
      if (g == "WiggleBush") {
        has_wiggle = true;
      }
    }
  }
  expect_true("aliased delicate bushlet emitted with ToppleFoliage",
              delicate != nullptr && !delicate->mesh_virtual_path.empty() && has_topple);
  expect_true("bush emitted with WiggleBush", bush != nullptr && has_wiggle);
  fs::remove_all(root);
}

}  // namespace

int main() {
  using namespace Blunder;
  ensureLogger();
  testBakerTwoInstancesUniqueNames();
  testSkipMissingId();
  testMissingIdAliasAndGameplayGroups();
  testNestedLibraryAndMissingFile();
  testStonePlateauLibraryExpandsDeckGeo();
  testStoneWallLibraryExpandsSnowGeo();
  testMetresAndNegativeScale();
  testBakerBakesColColliders();
  testBakerBakesPrimitiveCollisionInfo();
  testColBakeAttachesOnImport();
  testAttachMeshAssetsBindWithoutGraphImport();
  testStartupSceneOpenPath();
  testExternalLargeSceneOpenTiming();
  testPromotePondIceFilmToOpaque();
  g_runtime_global_context.m_logger_system.reset();
  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::fprintf(stdout, "scene_flatten_test: all passed\n");
  return 0;
}
