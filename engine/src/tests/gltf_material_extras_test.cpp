#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset/gltf_material_extras.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/material_import_rules.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/texture2d_asset.h"
#include "runtime/resource/asset_manager/asset_manager.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <cgltf.h>
#include <glm/vec4.hpp>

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

void writeBytes(const fs::path& path, const unsigned char* bytes, size_t size) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(bytes),
            static_cast<std::streamsize>(size));
}

fs::path makeTempProject(const char* tag) {
  const fs::path root =
      fs::temp_directory_path() /
      (std::string("blunder_gltf_material_extras_") + tag + "_" +
       std::to_string(static_cast<unsigned long long>(
           std::chrono::steady_clock::now().time_since_epoch().count())));
  fs::create_directories(root / "Assets" / "Meshes");
  fs::create_directories(root / "Resources" / "Models");
  return root;
}

// 1x1 RGB PNG (red pixel).
constexpr unsigned char kMinimalPng[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
    0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
    0x08, 0x02, 0x00, 0x00, 0x00, 0x90, 0x77, 0x53, 0xDE, 0x00, 0x00, 0x00,
    0x0C, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0xF8, 0xCF, 0xC0, 0x00,
    0x00, 0x03, 0x01, 0x01, 0x00, 0xC9, 0xFE, 0x92, 0xEF, 0x00, 0x00, 0x00,
    0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};

constexpr char kTriangleAccessors[] = R"(
  "accessors": [
    { "bufferView": 0, "componentType": 5123, "count": 3, "type": "SCALAR" },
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

std::string makeFoliageGltf(const char* extras_json, bool include_mr_texture,
                            const char* metallic_factor_json) {
  std::string pbr = "{";
  pbr += "\"baseColorTexture\": { \"index\": 0 }";
  if (include_mr_texture) {
    pbr += ", \"metallicRoughnessTexture\": { \"index\": 1 }";
  }
  if (metallic_factor_json != nullptr && metallic_factor_json[0] != '\0') {
    pbr += ", ";
    pbr += metallic_factor_json;
  }
  pbr += "}";

  std::string images =
      R"("images": [ { "uri": "pine_leaves_albedo_01.png" })";
  if (include_mr_texture) {
    images += R"(, { "uri": "pine_leaves_roughness_01.png" })";
  }
  images += "]";

  std::string textures = R"("textures": [ { "source": 0 })";
  if (include_mr_texture) {
    textures += ", { \"source\": 1 }";
  }
  textures += "]";

  std::string extras;
  if (extras_json != nullptr && extras_json[0] != '\0') {
    extras = std::string(", \"extras\": ") + extras_json;
  }

  return std::string(R"({
  "asset": { "version": "2.0" },
  "scene": 0,
  "scenes": [{ "nodes": [0] }],
  "nodes": [{ "mesh": 0 }],
  "meshes": [{
    "primitives": [{
      "attributes": { "POSITION": 1 },
      "indices": 0,
      "material": 0
    }]
  }],
  "materials": [{
    "name": "pine_tree",
    "alphaMode": "BLEND",
    "pbrMetallicRoughness": )") +
         pbr + extras + R"(
  }],
  )" + images +
         ",\n  " + textures + ",\n" + kTriangleAccessors + "\n}\n";
}

eastl::shared_ptr<Blunder::MeshAsset> loadMeshFromProject(
    const fs::path& project, const char* descriptor) {
  using namespace Blunder;
  FileSystem file_system;
  FileSystemInitInfo fs_init;
  fs_init.project_root = project;
  file_system.initialize(fs_init);

  AssetManager manager;
  AssetManagerInitInfo am_init;
  am_init.file_system = &file_system;
  manager.initialize(am_init);

  eastl::shared_ptr<MeshAsset> mesh = manager.loadMesh(eastl::string(descriptor));
  manager.shutdown();
  file_system.shutdown();
  return mesh;
}

void writeFoliageProject(const fs::path& project, const std::string& gltf) {
  writeTextFile(project / "Resources" / "Models" / "pine.gltf", gltf);
  writeBytes(project / "Resources" / "Models" / "pine_leaves_albedo_01.png",
             kMinimalPng, sizeof(kMinimalPng));
  writeBytes(project / "Resources" / "Models" / "pine_leaves_roughness_01.png",
             kMinimalPng, sizeof(kMinimalPng));
  writeTextFile(project / "Assets" / "Meshes" / "pine.mesh.yaml",
                "type: Mesh\n"
                "guid: aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeee70\n"
                "source: resources/Models/pine.gltf\n"
                "import:\n  materials: true\n  animations: false\n"
                "  scale: 1\n");
}

void parserHonorsMaterialInfoMetallic() {
  using namespace Blunder;
  const char* json =
      "{\"material_info\":{\"metallic\":0.0,\"paper_color\":[0.65,0.69,0.57]}}";
  GltfMaterialExtras extras{};
  expect_true("parse material_info metallic",
              parseGltfMaterialExtrasJson(json, std::strlen(json), extras));
  expect_true("extras has metallic", extras.has_metallic);
  expect_true("extras metallic 0", extras.metallic < 0.01f);
  expect_true("extras paper_color", extras.has_paper_color);
  expect_true("extras paper_color rgb",
              std::fabs(extras.paper_color[0] - 0.65f) < 1e-4f &&
                  std::fabs(extras.paper_color[1] - 0.69f) < 1e-4f &&
                  std::fabs(extras.paper_color[2] - 0.57f) < 1e-4f);
  expect_true("paper_color not roughness", !extras.has_roughness);
}

void parserHonorsTopLevelMetallic() {
  using namespace Blunder;
  const char* json = "{\"metallic\":0,\"roughness\":0.8}";
  GltfMaterialExtras extras{};
  expect_true("parse top-level metallic",
              parseGltfMaterialExtrasJson(json, std::strlen(json), extras));
  expect_true("top metallic 0", extras.has_metallic && extras.metallic < 0.01f);
  expect_true("top roughness 0.8",
              extras.has_roughness && std::fabs(extras.roughness - 0.8f) < 1e-4f);
}

void parserIgnoresMetallicFactorKey() {
  using namespace Blunder;
  const char* json = "{\"metallicFactor\":1.0}";
  GltfMaterialExtras extras{};
  expect_true("metallicFactor is not extras metallic",
              !parseGltfMaterialExtrasJson(json, std::strlen(json), extras));
}

void resolvePolicy() {
  using namespace Blunder;
  GltfMaterialExtras extras{};
  extras.has_metallic = true;
  extras.metallic = 0.0f;
  expect_true(
      "extras 0 wins over default 1 and roughness atlas",
      resolveImportedMetallicFactor(1.0f, extras, "pine_leaves_roughness_01.png") <
          0.01f);

  GltfMaterialExtras metal{};
  metal.has_metallic = true;
  metal.metallic = 1.0f;
  expect_true("extras 1 keeps metal on roughness-named map",
              resolveImportedMetallicFactor(1.0f, metal,
                                            "pine_leaves_roughness_01.png") >
                  0.99f);

  GltfMaterialExtras none{};
  expect_true(
      "roughness-only uri forces dielectric when factor omitted",
      resolveImportedMetallicFactor(1.0f, none, "pine_leaves_roughness_01.png") <
          0.01f);
  expect_true(
      "packed metallic_roughness stays ORM",
      resolveImportedMetallicFactor(1.0f, none, "metallic_roughness.png") >
          0.99f);
  expect_true(
      "explicit factor 0 stays 0 without extras",
      resolveImportedMetallicFactor(0.0f, none, nullptr) < 0.01f);
  expect_true("roughness-only helper",
              metallicRoughnessUriIsRoughnessOnly(
                  "resources/test-scene/pine_leaves_roughness_01.png"));
  expect_true("packed orm helper false",
              !metallicRoughnessUriIsRoughnessOnly("packed_orm.png"));
  expect_true("roughness atlas helper ignores non-roughness",
              !metallicRoughnessUriIsRoughnessOnly("albedo_map.png"));
  expect_true("paper_rough is paper grain",
              textureUriIsPaperGrain(
                  "resources/Models/paper_rough_256.png"));
  expect_true("albedo is not paper grain",
              !textureUriIsPaperGrain("pine_leaves_albedo_01.png"));
}

void projectMaterialImportRulesEvaluation() {
  using namespace Blunder;
  const eastl::string yaml = R"(
rehydrate_empty_albedo_mesh_tokens:
  - "decal_set"
  - "water_set"

material_rules:
  - match_material_exact: "DUMMY-decal-dirt"
    albedo_texture: "resources/Models/decal_dirt_albedo.png"
    fallback_albedo_rgb: [0.55, 0.38, 0.28]
    alpha_mode: mask
    alpha_cutoff: 0.5
    paper_card: true
  - match_material_prefix: "DUMMY-overlay"
    albedo_texture: "resources/Models/overlay_albedo.png"
    fallback_albedo_rgb: [0.8277, 0.9355, 1.0]
    texture_albedo_rgb: [0.8277, 0.9355, 1.0]
    alpha_mode: mask
    alpha_cutoff: 0.5
    paper_card: true
  - match_material_exact: "edge_trim"
    double_sided: true
    paper_card: true
  - match_albedo_contains: "decal_dirt_albedo"
    paper_card: true
  - match_albedo_contains: "trim_albedo"
    double_sided: true
    paper_card: true
  - match_albedo_contains: "opaque_film"
    water_film: true
    promote_water_to_opaque: true
  - match_albedo_contains: "blend_film"
    water_film: true
    roughness_only_exempt: true
  - match_mr_contains: "blend_film"
    roughness_only_exempt: true
)";
  ProjectMaterialImportRules rules;
  expect_true("rules yaml loads", rules.loadFromYamlText(yaml));
  expect_true("rehydrate matches decal_set",
              rules.shouldRehydrateEmptyAlbedo(
                  "assets/Meshes/decal_set-m0p0.mesh.yaml"));
  expect_true("rehydrate matches water_set",
              rules.shouldRehydrateEmptyAlbedo(
                  "resources/Models/water_set.gltf"));
  expect_true("rehydrate skips generic prop",
              !rules.shouldRehydrateEmptyAlbedo(
                  "assets/Meshes/crate.mesh.yaml"));

  const MaterialImportRuleEval decal =
      rules.evaluate("DUMMY-decal-dirt", nullptr, nullptr);
  expect_true("decal fallback texture",
              decal.fallback_albedo_texture ==
                  "resources/Models/decal_dirt_albedo.png");
  expect_true("decal paper_card", decal.paper_card);
  expect_true("decal mask mode",
              decal.has_alpha_mode && decal.alpha_mode == cgltf_alpha_mode_mask);
  expect_true("decal fallback rgb",
              decal.has_fallback_albedo_rgb &&
                  decal.fallback_albedo_rgb.x > decal.fallback_albedo_rgb.y);

  const MaterialImportRuleEval overlay =
      rules.evaluate("DUMMY-overlay_01", nullptr, nullptr);
  expect_true("overlay prefix texture",
              overlay.fallback_albedo_texture ==
                  "resources/Models/overlay_albedo.png");
  expect_true("overlay texture rgb",
              overlay.has_texture_albedo_rgb &&
                  overlay.texture_albedo_rgb.z >= overlay.texture_albedo_rgb.y);

  const MaterialImportRuleEval trim =
      rules.evaluate("other", "resources/Models/trim_albedo.png", nullptr);
  expect_true("trim double sided", trim.has_double_sided && trim.double_sided);
  expect_true("trim paper card", trim.paper_card);

  const MaterialImportRuleEval opaque_film =
      rules.evaluate("ice", "resources/Models/opaque_film.png", nullptr);
  expect_true("opaque film flagged",
              opaque_film.water_film && opaque_film.promote_water_to_opaque);

  const MaterialImportRuleEval blend_film = rules.evaluate(
      "water", "resources/Models/blend_film.png",
      "resources/Models/blend_film-roughness.png");
  expect_true("blend film flagged",
              blend_film.water_film && !blend_film.promote_water_to_opaque);
  expect_true("blend film roughness exempt", blend_film.roughness_only_exempt);

  const MaterialImportRuleEval none =
      rules.evaluate("pine_tree", "pine_leaves_albedo_01.png", nullptr);
  expect_true("unmatched material stays default",
              !none.paper_card && !none.water_film &&
                  none.fallback_albedo_texture.empty());
}

void maskPromotion() {
  using namespace Blunder;
  Asset::Meta tex_meta;
  tex_meta.virtual_path = "resources/test-scene/pine_leaves_albedo_01.png";
  auto albedo = eastl::make_shared<Texture2DAsset>(
      eastl::move(tex_meta), 1u, 1u, 4u, eastl::vector<uint8_t>{1, 1, 1, 1});
  Asset::Meta mat_meta;
  mat_meta.virtual_path = "pine";
  MaterialAsset card(eastl::move(mat_meta), glm::vec4(1.0f), AssetHandle{},
                     albedo, nullptr, nullptr, nullptr, glm::vec3(0.15f),
                     glm::vec3(1.0f), glm::vec3(0.04f), 32.0f, 1.0f, 1.0f,
                     cgltf_alpha_mode_blend, 0.5f, true, false);
  card.promoteOpaqueTexturedBlendToMask();
  expect_true("foliage BLEND+albedo becomes MASK",
              card.getAlphaMode() == cgltf_alpha_mode_mask);
}

void importExtrasMetallicZero() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempProject("extras");
  writeFoliageProject(
      project, makeFoliageGltf(
                   R"({"material_info":{"metallic":0.0,"paper_color":[0.65,0.69,0.57]}})",
                   true, nullptr));
  const eastl::shared_ptr<MeshAsset> mesh =
      loadMeshFromProject(project, "assets/Meshes/pine.mesh.yaml");
  expect_true("extras pine mesh loads", mesh != nullptr);
  const MaterialAsset* material =
      mesh != nullptr ? mesh->getMaterialAsset().get() : nullptr;
  expect_true("extras pine has material", material != nullptr);
  if (material != nullptr) {
    expect_true("extras pine metallic 0", material->getMetallicFactor() < 0.01f);
    expect_true("extras pine keeps roughness atlas",
                material->hasMetallicRoughnessTexture());
    expect_true("extras pine MASK cutout",
                material->getAlphaMode() == cgltf_alpha_mode_mask);
    expect_true("extras pine paper_color", material->hasPaperColor());
    expect_true("extras pine paper card", material->isPaperCard());
  }
  g_runtime_global_context.m_logger_system.reset();
  fs::remove_all(project);
}

void importRoughnessAtlasWithoutExtras() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempProject("rough");
  writeFoliageProject(project, makeFoliageGltf(nullptr, true, nullptr));
  const eastl::shared_ptr<MeshAsset> mesh =
      loadMeshFromProject(project, "assets/Meshes/pine.mesh.yaml");
  expect_true("roughness-atlas mesh loads", mesh != nullptr);
  const MaterialAsset* material =
      mesh != nullptr ? mesh->getMaterialAsset().get() : nullptr;
  expect_true("roughness-atlas material", material != nullptr);
  if (material != nullptr) {
    expect_true("roughness-atlas dielectric",
                material->getMetallicFactor() < 0.01f);
    expect_true("roughness-atlas paper card", material->isPaperCard());
  }
  g_runtime_global_context.m_logger_system.reset();
  fs::remove_all(project);
}

void writeRuleTestRules(const fs::path& project) {
  writeTextFile(project / "material_import_rules.yaml",
                "rehydrate_empty_albedo_mesh_tokens:\n"
                "  - \"decal_set\"\n"
                "material_rules:\n"
                "  - match_material_exact: \"DUMMY-decal-dirt\"\n"
                "    albedo_texture: \"resources/Models/decal_dirt.png\"\n"
                "    fallback_albedo_rgb: [0.55, 0.38, 0.28]\n"
                "    alpha_mode: mask\n"
                "    alpha_cutoff: 0.5\n"
                "    paper_card: true\n"
                "  - match_material_prefix: \"DUMMY-overlay\"\n"
                "    albedo_texture: \"resources/Models/overlay.png\"\n"
                "    fallback_albedo_rgb: [0.8277, 0.9355, 1.0]\n"
                "    texture_albedo_rgb: [0.8277, 0.9355, 1.0]\n"
                "    alpha_mode: mask\n"
                "    alpha_cutoff: 0.5\n"
                "    paper_card: true\n"
                "  - match_material_exact: \"edge_trim\"\n"
                "    double_sided: true\n"
                "    paper_card: true\n"
                "  - match_albedo_contains: \"wall_trim_albedo\"\n"
                "    double_sided: true\n"
                "    paper_card: true\n"
                "  - match_albedo_contains: \"opaque_film\"\n"
                "    water_film: true\n"
                "    promote_water_to_opaque: true\n"
                "  - match_albedo_contains: \"blend_film\"\n"
                "    water_film: true\n"
                "    roughness_only_exempt: true\n"
                "  - match_mr_contains: \"blend_film\"\n"
                "    roughness_only_exempt: true\n");
}

void writeDummyDecalProject(const fs::path& project, const std::string& gltf,
                            bool write_albedo) {
  writeRuleTestRules(project);
  writeTextFile(project / "Resources" / "Models" / "decal_set.gltf", gltf);
  if (write_albedo) {
    writeBytes(project / "Resources" / "Models" / "decal_dirt.png",
               kMinimalPng, sizeof(kMinimalPng));
  }
  writeTextFile(project / "Assets" / "Meshes" / "decal_set-m0p0.mesh.yaml",
                "type: Mesh\n"
                "guid: aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeee91\n"
                "source: resources/Models/decal_set.gltf\n"
                "import:\n  materials: true\n  animations: false\n"
                "  scale: 1\n");
}

std::string makeDummyDecalGltf(const char* material_name) {
  return std::string(R"({
  "asset": { "version": "2.0" },
  "scene": 0,
  "scenes": [{ "nodes": [0] }],
  "nodes": [{ "mesh": 0 }],
  "meshes": [{
    "name": "GEO-decal",
    "primitives": [{
      "attributes": { "POSITION": 1 },
      "indices": 0,
      "material": 0
    }]
  }],
  "materials": [{
    "name": ")") + material_name + R"(",
    "doubleSided": true,
    "pbrMetallicRoughness": {
      "baseColorFactor": [0.8, 0.8, 0.8, 1],
      "metallicFactor": 0,
      "roughnessFactor": 0.4
    }
  }],
  )" + kTriangleAccessors + "\n}\n";
}

void importRuleBindsFallbackAlbedo() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempProject("rule_decal");
  writeDummyDecalProject(project, makeDummyDecalGltf("DUMMY-decal-dirt"), true);
  const eastl::shared_ptr<MeshAsset> mesh = loadMeshFromProject(
      project, "assets/Meshes/decal_set-m0p0.mesh.yaml");
  expect_true("rule decal mesh loads", mesh != nullptr);
  const MaterialAsset* material =
      mesh != nullptr ? mesh->getMaterialAsset().get() : nullptr;
  expect_true("rule decal has material", material != nullptr);
  if (material != nullptr) {
    expect_true("rule decal binds fallback albedo",
                material->hasBaseColorTexture());
    expect_true("rule decal paper card", material->isPaperCard());
    expect_true("rule decal MASK cutout",
                material->getAlphaMode() == cgltf_alpha_mode_mask);
    expect_true("rule decal white factor over texture",
                std::fabs(material->getBaseColorFactor().x - 1.0f) < 1e-4f &&
                    std::fabs(material->getBaseColorFactor().y - 1.0f) < 1e-4f &&
                    std::fabs(material->getBaseColorFactor().z - 1.0f) < 1e-4f);
    expect_true("rule decal dielectric",
                material->getMetallicFactor() < 0.01f);
    const eastl::shared_ptr<Texture2DAsset>& albedo =
        material->getBaseColorTextureAsset();
    expect_true(
        "rule decal albedo uri",
        albedo &&
            albedo->getVirtualPath().find("decal_dirt.png") !=
                eastl::string::npos);
  }
  g_runtime_global_context.m_logger_system.reset();
  fs::remove_all(project);
}

void importRuleFallbackRgbWhenTextureMissing() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempProject("rule_decal_factor");
  writeDummyDecalProject(project, makeDummyDecalGltf("DUMMY-decal-dirt"), false);
  const eastl::shared_ptr<MeshAsset> mesh = loadMeshFromProject(
      project, "assets/Meshes/decal_set-m0p0.mesh.yaml");
  expect_true("fallback rule mesh loads", mesh != nullptr);
  const MaterialAsset* material =
      mesh != nullptr ? mesh->getMaterialAsset().get() : nullptr;
  expect_true("fallback rule material", material != nullptr);
  if (material != nullptr) {
    expect_true("fallback has no albedo file",
                !material->hasBaseColorTexture());
    expect_true("fallback paper card", material->isPaperCard());
    const glm::vec4& factor = material->getBaseColorFactor();
    expect_true("fallback dirt not dummy gray",
                factor.x < 0.7f && factor.x > factor.y && factor.y > factor.z);
    expect_true("fallback not black", factor.z > 0.1f);
  }
  g_runtime_global_context.m_logger_system.reset();
  fs::remove_all(project);
}

void importRulePrefixAppliesTextureTint() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempProject("rule_overlay");
  writeRuleTestRules(project);
  writeTextFile(project / "Resources" / "Models" / "overlay_set.gltf",
                makeDummyDecalGltf("DUMMY-overlay_01"));
  writeBytes(project / "Resources" / "Models" / "overlay.png",
             kMinimalPng, sizeof(kMinimalPng));
  writeTextFile(project / "Assets" / "Meshes" / "overlay_set.mesh.yaml",
                "type: Mesh\n"
                "guid: aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeee92\n"
                "source: resources/Models/overlay_set.gltf\n"
                "import:\n  materials: true\n  animations: false\n"
                "  scale: 1\n");
  const eastl::shared_ptr<MeshAsset> mesh =
      loadMeshFromProject(project, "assets/Meshes/overlay_set.mesh.yaml");
  expect_true("rule overlay mesh loads", mesh != nullptr);
  const MaterialAsset* material =
      mesh != nullptr ? mesh->getMaterialAsset().get() : nullptr;
  expect_true("rule overlay has material", material != nullptr);
  if (material != nullptr) {
    expect_true("rule overlay binds albedo", material->hasBaseColorTexture());
    expect_true("rule overlay paper card", material->isPaperCard());
    expect_true("rule overlay MASK cutout",
                material->getAlphaMode() == cgltf_alpha_mode_mask);
    const glm::vec4& factor = material->getBaseColorFactor();
    expect_true("rule overlay texture albedo RGB",
                std::fabs(factor.x - 0.8277f) < 1e-3f &&
                    std::fabs(factor.y - 0.9355f) < 1e-3f &&
                    std::fabs(factor.z - 1.0f) < 1e-3f);
  }
  g_runtime_global_context.m_logger_system.reset();
  fs::remove_all(project);
}

void importRuleWaterFilmOverridesPaperExtras() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempProject("rule_water_film");
  writeRuleTestRules(project);
  const std::string gltf = std::string(R"({
  "asset": { "version": "2.0" },
  "scene": 0,
  "scenes": [{ "nodes": [0] }],
  "nodes": [{ "mesh": 0 }],
  "meshes": [{
    "primitives": [{
      "attributes": { "POSITION": 1 },
      "indices": 0,
      "material": 0
    }]
  }],
  "materials": [{
    "name": "water_surface",
    "alphaMode": "BLEND",
    "doubleSided": true,
    "extras": {
      "material_info": {
        "paper_color": [1.0, 1.0, 1.0]
      }
    },
    "pbrMetallicRoughness": {
      "baseColorFactor": [1, 1, 1, 0.35],
      "metallicFactor": 1.0,
      "baseColorTexture": { "index": 0 },
      "metallicRoughnessTexture": { "index": 1 }
    }
  }],
  "textures": [{ "source": 0 }, { "source": 1 }],
  "images": [{ "uri": "blend_film.png" }, { "uri": "blend_film-roughness.png" }],
  )") + kTriangleAccessors + "\n}\n";
  writeTextFile(project / "Resources" / "Models" / "water_film.gltf", gltf);
  writeBytes(project / "Resources" / "Models" / "blend_film.png",
             kMinimalPng, sizeof(kMinimalPng));
  writeBytes(project / "Resources" / "Models" / "blend_film-roughness.png",
             kMinimalPng, sizeof(kMinimalPng));
  writeTextFile(project / "Assets" / "Meshes" / "water_film.mesh.yaml",
                "type: Mesh\n"
                "guid: aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeee96\n"
                "source: resources/Models/water_film.gltf\n"
                "import:\n  materials: true\n  animations: false\n"
                "  scale: 1\n");
  const eastl::shared_ptr<MeshAsset> mesh =
      loadMeshFromProject(project, "assets/Meshes/water_film.mesh.yaml");
  expect_true("water film mesh loads", mesh != nullptr);
  const MaterialAsset* material =
      mesh != nullptr ? mesh->getMaterialAsset().get() : nullptr;
  expect_true("water film material exists", material != nullptr);
  if (material != nullptr) {
    expect_true("water film flagged", material->isWaterFilm());
    expect_true("water film clears paper_card", !material->isPaperCard());
    expect_true("water film stays BLEND",
                material->getAlphaMode() == cgltf_alpha_mode_blend);
    expect_true("water film dielectric",
                material->getMetallicFactor() < 0.01f);
  }
  g_runtime_global_context.m_logger_system.reset();
  fs::remove_all(project);
}

void importRuleDoubleSidedPaperTrim() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempProject("rule_trim");
  writeRuleTestRules(project);
  const std::string gltf = std::string(R"({
  "asset": { "version": "2.0" },
  "scene": 0,
  "scenes": [{ "nodes": [0] }],
  "nodes": [{ "mesh": 0 }],
  "meshes": [{
    "primitives": [{
      "attributes": { "POSITION": 1 },
      "indices": 0,
      "material": 0
    }]
  }],
  "materials": [{
    "name": "trim_mat",
    "alphaMode": "BLEND",
    "pbrMetallicRoughness": {
      "baseColorFactor": [1, 1, 1, 1],
      "metallicFactor": 0,
      "baseColorTexture": { "index": 0 }
    }
  }],
  "textures": [{ "source": 0 }],
  "images": [{ "uri": "wall_trim_albedo.png" }],
  )") + kTriangleAccessors + "\n}\n";
  writeTextFile(project / "Resources" / "Models" / "trim.gltf", gltf);
  writeBytes(project / "Resources" / "Models" / "wall_trim_albedo.png",
             kMinimalPng, sizeof(kMinimalPng));
  writeTextFile(project / "Assets" / "Meshes" / "trim.mesh.yaml",
                "type: Mesh\n"
                "guid: aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeee97\n"
                "source: resources/Models/trim.gltf\n"
                "import:\n  materials: true\n  animations: false\n"
                "  scale: 1\n");
  const eastl::shared_ptr<MeshAsset> mesh =
      loadMeshFromProject(project, "assets/Meshes/trim.mesh.yaml");
  expect_true("trim mesh loads", mesh != nullptr);
  const MaterialAsset* material =
      mesh != nullptr ? mesh->getMaterialAsset().get() : nullptr;
  expect_true("trim has material", material != nullptr);
  if (material != nullptr) {
    expect_true("trim paper card", material->isPaperCard());
    expect_true("trim double-sided", material->isDoubleSided());
    expect_true("trim MASK cutout",
                material->getAlphaMode() == cgltf_alpha_mode_mask);
  }
  g_runtime_global_context.m_logger_system.reset();
  fs::remove_all(project);
}

void importExplicitMetallicFactorZero() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempProject("factor");
  writeFoliageProject(project,
                      makeFoliageGltf(nullptr, false, "\"metallicFactor\": 0.0"));
  const eastl::shared_ptr<MeshAsset> mesh =
      loadMeshFromProject(project, "assets/Meshes/pine.mesh.yaml");
  expect_true("factor mesh loads", mesh != nullptr);
  const MaterialAsset* material =
      mesh != nullptr ? mesh->getMaterialAsset().get() : nullptr;
  expect_true("factor material", material != nullptr);
  if (material != nullptr) {
    expect_true("authored metallicFactor 0",
                material->getMetallicFactor() < 0.01f);
  }
  g_runtime_global_context.m_logger_system.reset();
  fs::remove_all(project);
}

void parserHonorsMaterialInfoAlbedoColorAndPartialMetallic() {
  using namespace Blunder;
  const char* json =
      R"({"material_info":{"albedo_color":[0.158,0.158,0.158,1.0],"metallic":0.41453,"roughness":0.84615,"paper_color":[1.0,1.0,1.0,1.0]}})";
  GltfMaterialExtras extras{};
  expect_true("extras parsed albedo_color",
              parseGltfMaterialExtrasJson(json, std::strlen(json), extras));
  expect_true("extras has_albedo_color", extras.has_albedo_color);
  expect_true("extras albedo_color r",
              std::fabs(extras.albedo_color[0] - 0.158f) < 1e-4f);
  expect_true("extras albedo_color a",
              std::fabs(extras.albedo_color[3] - 1.0f) < 1e-4f);
  expect_true("extras preserves partial metallic",
              extras.has_metallic &&
                  std::fabs(extras.metallic - 0.41453f) < 1e-4f);
}

void importNoPbrAppliesExtrasAlbedoColorLinear() {
  using namespace Blunder;
  ensureLogger();
  const fs::path project = makeTempProject("no_pbr_albedo");
  const std::string gltf = std::string(R"({
  "asset": {"version": "2.0"},
  "scene": 0,
  "scenes": [{"nodes": [0]}],
  "nodes": [{"mesh": 0}],
  "meshes": [{"primitives": [{"attributes": {"POSITION": 1}, "indices": 0, "material": 0}]}],
  "materials": [{
    "name": "metal_handle",
    "extras": {
      "material_info": {
        "albedo_color": [0.158, 0.158, 0.158, 1.0],
        "paper_color": [1.0, 1.0, 1.0, 1.0],
        "metallic": 0.0,
        "roughness": 0.5
      }
    }
  }],
)") + kTriangleAccessors + "\n}\n";
  writeFoliageProject(project, gltf);
  const eastl::shared_ptr<MeshAsset> mesh =
      loadMeshFromProject(project, "assets/Meshes/pine.mesh.yaml");
  expect_true("no-pbr mesh loads", mesh != nullptr);
  const MaterialAsset* material =
      mesh != nullptr ? mesh->getMaterialAsset().get() : nullptr;
  expect_true("no-pbr material", material != nullptr);
  if (material != nullptr) {
    const glm::vec4 factor = material->getBaseColorFactor();
    // sRGB 0.158 -> linear ~0.0212
    expect_true("no-pbr baseColorFactor converted to linear",
                factor.r > 0.015f && factor.r < 0.03f &&
                    factor.g > 0.015f && factor.g < 0.03f &&
                    factor.b > 0.015f && factor.b < 0.03f &&
                    std::fabs(factor.a - 1.0f) < 1e-3f);
  }
  g_runtime_global_context.m_logger_system.reset();
  fs::remove_all(project);
}

}  // namespace

int main() {
  parserHonorsMaterialInfoMetallic();
  parserHonorsTopLevelMetallic();
  parserIgnoresMetallicFactorKey();
  parserHonorsMaterialInfoAlbedoColorAndPartialMetallic();
  resolvePolicy();
  projectMaterialImportRulesEvaluation();
  maskPromotion();
  importExtrasMetallicZero();
  importRoughnessAtlasWithoutExtras();
  importExplicitMetallicFactorZero();
  importNoPbrAppliesExtrasAlbedoColorLinear();
  importRuleBindsFallbackAlbedo();
  importRuleFallbackRgbWhenTextureMissing();
  importRulePrefixAppliesTextureTint();
  importRuleWaterFilmOverridesPaperExtras();
  importRuleDoubleSidedPaperTrim();
  if (g_failures != 0) {
    std::fprintf(stderr, "%d gltf_material_extras_test failure(s)\n", g_failures);
    return 1;
  }
  std::printf("gltf_material_extras_test: all passed\n");
  return 0;
}
