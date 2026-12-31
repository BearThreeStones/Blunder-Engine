#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/deferred/deferred_render_path.h"
#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/forward/forward_render_path.h"
#include "runtime/function/render/offscreen_render_target.h"
#include "runtime/function/render/sdfgi/sdfgi_cascade_math.h"
#include "runtime/function/render/sdfgi/sdfgi_cascade_pass.h"
#include "runtime/function/render/shadow/mesh_shadow_system.h"
#include "runtime/function/render/slang/shader_resource_layout.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_pipeline.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/render/vulkan/vulkan_texture.h"
#include "runtime/function/render/vulkan_backend/vulkan_command_list.h"
#include "runtime/function/render/vulkan_backend/vulkan_graphics_pipeline.h"
#include "runtime/function/render/vulkan_backend/vulkan_offscreen_target.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/texture2d_asset.h"

#include <cgltf.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include <glm/gtc/matrix_transform.hpp>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_near(const char* label, float actual, float expected,
                 float eps = 1e-3f) {
  if (std::fabs(actual - expected) > eps) {
    std::fprintf(stderr, "FAIL %s (got %.5f want %.5f tol %.5f)\n", label,
                 static_cast<double>(actual), static_cast<double>(expected),
                 static_cast<double>(eps));
    ++g_failures;
  }
}

void ensureLogger() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

/// Builds a closed outward-winding box centered at origin with half-extents `he`.
eastl::shared_ptr<Blunder::MeshAsset> makeBoxMesh(
    const char* virtual_path, glm::vec3 half_extents,
    eastl::shared_ptr<Blunder::MaterialAsset> material,
    bool skinned = false) {
  using namespace Blunder;
  eastl::vector<MeshVertex> verts;
  eastl::vector<uint32_t> indices;

  auto add_face = [&](glm::vec3 n, glm::vec3 p0, glm::vec3 p1, glm::vec3 p2,
                      glm::vec3 p3) {
    const uint32_t base = static_cast<uint32_t>(verts.size());
    auto push = [&](glm::vec3 pos, glm::vec2 uv) {
      MeshVertex v{};
      v.position = pos;
      v.normal = n;
      v.uv = uv;
      v.color = glm::vec4(1.0f);
      verts.push_back(v);
    };
    push(p0, glm::vec2(0.0f, 0.0f));
    push(p1, glm::vec2(1.0f, 0.0f));
    push(p2, glm::vec2(1.0f, 1.0f));
    push(p3, glm::vec2(0.0f, 1.0f));
    indices.push_back(base + 0);
    indices.push_back(base + 1);
    indices.push_back(base + 2);
    indices.push_back(base + 0);
    indices.push_back(base + 2);
    indices.push_back(base + 3);
  };

  const float hx = half_extents.x;
  const float hy = half_extents.y;
  const float hz = half_extents.z;
  // +X
  add_face({1, 0, 0}, {hx, -hy, -hz}, {hx, hy, -hz}, {hx, hy, hz},
           {hx, -hy, hz});
  // -X
  add_face({-1, 0, 0}, {-hx, hy, -hz}, {-hx, -hy, -hz}, {-hx, -hy, hz},
           {-hx, hy, hz});
  // +Y
  add_face({0, 1, 0}, {hx, hy, -hz}, {-hx, hy, -hz}, {-hx, hy, hz},
           {hx, hy, hz});
  // -Y
  add_face({0, -1, 0}, {-hx, -hy, -hz}, {hx, -hy, -hz}, {hx, -hy, hz},
           {-hx, -hy, hz});
  // +Z
  add_face({0, 0, 1}, {-hx, -hy, hz}, {hx, -hy, hz}, {hx, hy, hz},
           {-hx, hy, hz});
  // -Z
  add_face({0, 0, -1}, {-hx, hy, -hz}, {hx, hy, -hz}, {hx, -hy, -hz},
           {-hx, -hy, -hz});

  Asset::Meta meta{};
  meta.virtual_path = virtual_path;

  MeshSkinData skin{};
  if (skinned) {
    skin.joint_to_bone.push_back(0);
    skin.influences.resize(verts.size(), MeshSkinInfluence{});
  }

  return eastl::make_shared<MeshAsset>(eastl::move(meta), eastl::move(verts),
                                       eastl::move(indices), AssetHandle{},
                                       eastl::move(material), eastl::move(skin));
}

eastl::shared_ptr<Blunder::MeshAsset> makeUnitBoxMesh(
    const char* virtual_path, float half_extent,
    eastl::shared_ptr<Blunder::MaterialAsset> material,
    bool skinned = false) {
  return makeBoxMesh(virtual_path, glm::vec3(half_extent),
                     eastl::move(material), skinned);
}

eastl::shared_ptr<Blunder::MaterialAsset> makeMaterial(
    const char* virtual_path, glm::vec4 base_color,
    cgltf_alpha_mode alpha_mode = cgltf_alpha_mode_opaque,
    eastl::shared_ptr<Blunder::Texture2DAsset> albedo_tex = nullptr) {
  using namespace Blunder;
  Asset::Meta meta{};
  meta.virtual_path = virtual_path;
  return eastl::make_shared<MaterialAsset>(
      eastl::move(meta), base_color, AssetHandle{}, eastl::move(albedo_tex),
      nullptr, nullptr, nullptr, glm::vec3(0.15f), glm::vec3(1.0f),
      glm::vec3(0.4f), 32.0f, 0.0f, 0.8f, alpha_mode, 0.5f, false, false);
}

void testCascadeGeometry() {
  using namespace Blunder;
  expect_true("4 cascade levels", k_sdfgi_cascade_count == 4u);
  expect_true("64^3 resolution", k_sdfgi_cascade_resolution == 64u);

  const glm::vec3 cam(1.37f, -2.61f, 0.89f);
  const SdfgiCascadeSet set = computeSdfgiCascades(cam, 0.25f);
  for (uint32_t i = 0; i < k_sdfgi_cascade_count; ++i) {
    const float expected_cell = 0.25f * static_cast<float>(1u << i);
    expect_near("cascade cell doubles", set.levels[i].cell_size, expected_cell);
    expect_near("cascade extent 64*cell", set.levels[i].extent,
                expected_cell * 64.0f);
    expect_true("cascade resolution 64", set.levels[i].resolution == 64u);
    expect_true("camera inside own cascade",
                sdfgiPointInsideCascade(set.levels[i], cam));
    // World-aligned snapping: center is an integer multiple of cell_size.
    const glm::vec3 snapped = set.levels[i].center / set.levels[i].cell_size;
    expect_near("snapped center x", snapped.x, std::round(snapped.x), 1e-4f);
    expect_near("snapped center y", snapped.y, std::round(snapped.y), 1e-4f);
    expect_near("snapped center z", snapped.z, std::round(snapped.z), 1e-4f);
  }

  // Near denser, far sparser.
  expect_true("near denser than far",
              set.levels[0].cell_size < set.levels[1].cell_size &&
                  set.levels[1].cell_size < set.levels[2].cell_size &&
                  set.levels[2].cell_size < set.levels[3].cell_size);
  expect_true("near smaller extent than far",
              set.levels[0].extent < set.levels[3].extent);

  // Cascade selection picks finest enclosing level.
  expect_true("point near camera selects cascade 0",
              sdfgiSelectCascadeForPoint(set, cam + glm::vec3(2.0f, 0.0f, 0.0f)) == 0);
  expect_true("point at 12m selects cascade 1",
              sdfgiSelectCascadeForPoint(set, cam + glm::vec3(12.0f, 0.0f, 0.0f)) == 1);
  expect_true("point at 25m selects cascade 2",
              sdfgiSelectCascadeForPoint(set, cam + glm::vec3(25.0f, 0.0f, 0.0f)) == 2);
  expect_true("point at 50m selects cascade 3",
              sdfgiSelectCascadeForPoint(set, cam + glm::vec3(50.0f, 0.0f, 0.0f)) == 3);
  expect_true("point at 500m outside all cascades",
              sdfgiSelectCascadeForPoint(set, cam + glm::vec3(500.0f, 0.0f, 0.0f)) == -1);

  // EnvironmentComponent::sdfgi_min_cell_size progression check (env scale).
  const SdfgiCascadeSet env_scale = computeSdfgiCascades(glm::vec3(0.0f), 0.14648438f);
  expect_near("env_scale cascade 0 extent ~9.375m", env_scale.levels[0].extent, 9.375f, 1e-2f);
  expect_near("env_scale cascade 3 extent ~75.0m", env_scale.levels[3].extent, 75.0f, 1e-2f);

  // Voxel center <-> UVW round-trip.
  const glm::vec3 vc = sdfgiVoxelWorldCenter(set.levels[0], 10, 20, 30);
  const glm::vec3 uvw = sdfgiWorldToUvw(set.levels[0], vc);
  const glm::vec3 rt = sdfgiUvwToWorld(set.levels[0], uvw);
  expect_near("world<->uvw x", rt.x, vc.x);
  expect_near("world<->uvw y", rt.y, vc.y);
  expect_near("world<->uvw z", rt.z, vc.z);

  // Step 3 probe grid constants & world alignment (16^3 probes, 1 per 4x4x4 block).
  expect_true("probe resolution is 16", k_sdfgi_probe_resolution == 16u);
  expect_true("probe count is 16^3 (4096)", k_sdfgi_probe_count == 4096u);
  expect_true("4 voxels per probe", k_sdfgi_probe_voxels_per_probe == 4u);
  for (uint32_t i = 0; i < k_sdfgi_cascade_count; ++i) {
    const SdfgiCascadeLevel& lvl = set.levels[i];
    expect_near("probe cell is 4x voxel cell", sdfgiProbeCellSize(lvl),
                lvl.cell_size * 4.0f, 1e-5f);
    const glm::vec3 pc = sdfgiProbeWorldCenter(lvl, 3, 5, 7);
    const glm::vec3 v_min = sdfgiVoxelWorldCenter(lvl, 12, 20, 28);
    const glm::vec3 v_max = sdfgiVoxelWorldCenter(lvl, 15, 23, 31);
    const glm::vec3 block_center = 0.5f * (v_min + v_max);
    expect_near("probe center matches 4x4x4 block center x", pc.x, block_center.x, 1e-4f);
    expect_near("probe center matches 4x4x4 block center y", pc.y, block_center.y, 1e-4f);
    expect_near("probe center matches 4x4x4 block center z", pc.z, block_center.z, 1e-4f);
  }

  // Slice UV -> UVW mapping for all 3 axes.
  const glm::vec3 uvw_z = sdfgiSliceUvToUvw(SdfgiSliceAxis::z, 0.5f, glm::vec2(0.25f, 0.75f));
  expect_near("z slice uvw.z", uvw_z.z, 0.5f);
  expect_near("z slice uvw.x", uvw_z.x, 0.25f);
  const glm::vec3 uvw_x = sdfgiSliceUvToUvw(SdfgiSliceAxis::x, 0.3f, glm::vec2(0.25f, 0.75f));
  expect_near("x slice uvw.x", uvw_x.x, 0.3f);
  const glm::vec3 uvw_y = sdfgiSliceUvToUvw(SdfgiSliceAxis::y, 0.7f, glm::vec2(0.25f, 0.75f));
  expect_near("y slice uvw.y", uvw_y.y, 0.7f);
}

void buildMixedTestScene(Blunder::SceneInstance& scene,
                         glm::vec3 solid_albedo) {
  using namespace Blunder;
  const glm::quat id_rot(1.0f, 0.0f, 0.0f, 0.0f);
  const glm::vec3 one(1.0f);

  // 1. Static opaque solid box at origin (2x2x2 m) -> MUST BE INCLUDED.
  {
    auto mat = makeMaterial("assets/Materials/stone_wall.mat",
                            glm::vec4(solid_albedo, 1.0f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/stone_block.mesh.yaml", 1.0f, mat);
    EntityId e = scene.createEntity("StaticStoneBlock", glm::vec3(0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 2. Thin paper card (markPaperCard) at (4, 0, 0) -> MUST BE EXCLUDED.
  {
    auto mat = makeMaterial("assets/Materials/paper_sheet.mat",
                            glm::vec4(0.95f, 0.95f, 0.9f, 1.0f));
    mat->markPaperCard();
    auto mesh = makeUnitBoxMesh("assets/Meshes/paper_decal.mesh.yaml", 1.0f, mat);
    EntityId e = scene.createEntity("PaperSheetCard", glm::vec3(4.0f, 0.0f, 0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 3. Paper color card (setPaperColor) -> MUST BE EXCLUDED.
  {
    auto mat = makeMaterial("assets/Materials/paper_trim.mat", glm::vec4(1.0f));
    mat->setPaperColor(glm::vec3(0.9f, 0.92f, 0.95f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/paper_sheet.mesh.yaml", 1.0f, mat);
    EntityId e = scene.createEntity("PaperColorCard", glm::vec3(0.0f, 4.0f, 0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 4. Vegetation bush via WiggleBush group on parent entity -> MUST BE EXCLUDED.
  {
    auto mat = makeMaterial("assets/Materials/bush_mat.mat",
                            glm::vec4(0.15f, 0.6f, 0.2f, 1.0f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/generic_prop.mesh.yaml", 1.0f, mat);
    EntityId parent =
        scene.createEntity("LI-bush_001", glm::vec3(-4.0f, 0.0f, 0.0f), id_rot, one);
    scene.addGroup(parent, "WiggleBush");
    EntityId child =
        scene.createEntity("node_prim0", glm::vec3(0.0f), id_rot, one, parent);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(child, mr);
  }

  // 5. Vegetation grass via ToppleFoliage group -> MUST BE EXCLUDED.
  {
    auto mat = makeMaterial("assets/Materials/grass_mat.mat",
                            glm::vec4(0.2f, 0.7f, 0.2f, 1.0f));
    auto mesh = makeUnitBoxMesh("assets/lib/shrubs_and_grass/grass/grass_01.mesh.yaml",
                                0.5f, mat);
    EntityId e = scene.createEntity("GrassTuft", glm::vec3(0.0f, -4.0f, 0.0f), id_rot, one);
    scene.addGroup(e, "ToppleFoliage");
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 6. Alpha-mask foliage card -> MUST BE EXCLUDED.
  {
    auto mat = makeMaterial("assets/Materials/pine_card.mat", glm::vec4(1.0f),
                            cgltf_alpha_mode_mask);
    auto mesh = makeUnitBoxMesh("assets/Meshes/card_mesh.mesh.yaml", 0.5f, mat);
    EntityId e = scene.createEntity("AlphaMaskCard", glm::vec3(3.0f, 3.0f, 0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    mr.alpha_mode = cgltf_alpha_mode_mask;
    scene.setMeshRenderer(e, mr);
  }

  // 7. Blend transparent glass -> MUST BE EXCLUDED.
  {
    auto mat = makeMaterial("assets/Materials/glass.mat",
                            glm::vec4(0.7f, 0.85f, 1.0f, 0.35f),
                            cgltf_alpha_mode_blend);
    auto mesh = makeUnitBoxMesh("assets/Meshes/window.mesh.yaml", 0.5f, mat);
    EntityId e = scene.createEntity("GlassPane", glm::vec3(-3.0f, 3.0f, 0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    mr.alpha_mode = cgltf_alpha_mode_blend;
    scene.setMeshRenderer(e, mr);
  }

  // 8. Water surface film -> MUST BE EXCLUDED.
  {
    Asset::Meta tmeta{};
    tmeta.virtual_path = "assets/Textures/water_film.png";
    eastl::vector<uint8_t> px = {64, 128, 200, 255};
    auto tex = eastl::make_shared<Texture2DAsset>(eastl::move(tmeta), 1, 1, 4,
                                                  eastl::move(px));
    auto mat = makeMaterial("assets/Materials/water.mat", glm::vec4(1.0f),
                            cgltf_alpha_mode_opaque, tex);
    mat->setWaterFilm(true);
    auto mesh = makeUnitBoxMesh("assets/Meshes/water_film.mesh.yaml", 1.0f, mat);
    EntityId e = scene.createEntity("WaterFilm", glm::vec3(0.0f, 0.0f, -4.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 9. Skinned mesh -> MUST BE EXCLUDED.
  {
    auto mat = makeMaterial("assets/Materials/char.mat", glm::vec4(0.6f, 0.4f, 0.2f, 1.0f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/dog.mesh.yaml", 0.5f, mat, true);
    EntityId e = scene.createEntity("SkinnedDog", glm::vec3(2.0f, -2.0f, 0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 10. Dynamic character controller entity -> MUST BE EXCLUDED.
  {
    auto mat = makeMaterial("assets/Materials/cct.mat", glm::vec4(0.5f, 0.5f, 0.5f, 1.0f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/player_proxy.mesh.yaml", 0.5f, mat);
    EntityId e = scene.createEntity("DynamicPlayer", glm::vec3(-2.0f, -2.0f, 0.0f), id_rot, one);
    scene.setCharacterController(e, CharacterControllerComponent{});
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 11. Inactive entity -> MUST BE EXCLUDED.
  {
    auto mat = makeMaterial("assets/Materials/hidden.mat", glm::vec4(0.4f, 0.4f, 0.4f, 1.0f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/hidden_block.mesh.yaml", 0.5f, mat);
    EntityId e = scene.createEntity("InactiveBlock", glm::vec3(0.0f, 0.0f, 4.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
    scene.setObjectActive(e, false);
  }

  scene.ensureWorldMatrices();
}

void testClassificationAndCpuSdf() {
  using namespace Blunder;
  const glm::vec3 solid_albedo(0.8f, 0.25f, 0.15f);
  SceneInstance scene;
  buildMixedTestScene(scene, solid_albedo);

  eastl::vector<SdfgiTriangleGpu> tris;
  SdfgiGatherStats stats{};
  gatherSdfgiStaticOpaqueTriangles(scene, tris, &stats);

  expect_true("only 1 static opaque mesh included", stats.included_meshes == 1u);
  expect_true("12 triangles from 1 static cube", stats.included_triangles == 12u);
  expect_true("excluded 2 paper sheets", stats.excluded_paper_sheet == 2u);
  expect_true("excluded 2 vegetation meshes", stats.excluded_vegetation == 2u);
  expect_true("excluded 2 non-opaque (mask + blend)", stats.excluded_non_opaque == 2u);
  expect_true("excluded 1 water film", stats.excluded_water_film == 1u);
  expect_true("excluded 1 skinned", stats.excluded_skinned == 1u);
  expect_true("excluded 1 dynamic", stats.excluded_dynamic == 1u);
  expect_true("excluded 1 inactive", stats.excluded_inactive == 1u);

  // CPU reference SDF + albedo check on the 2x2x2 cube centered at origin.
  const glm::vec4 inside =
      sdfgiEvaluateVoxelCpu(glm::vec3(0.0f, 0.0f, 0.0f), tris.data(), tris.size(), 50.0f);
  expect_near("cpu sdf center inside (-1.0)", inside.a, -1.0f, 1e-3f);
  expect_near("cpu albedo r", inside.r, solid_albedo.r, 1e-3f);
  expect_near("cpu albedo g", inside.g, solid_albedo.g, 1e-3f);
  expect_near("cpu albedo b", inside.b, solid_albedo.b, 1e-3f);

  const glm::vec4 surface =
      sdfgiEvaluateVoxelCpu(glm::vec3(1.0f, 0.0f, 0.0f), tris.data(), tris.size(), 50.0f);
  expect_near("cpu sdf surface (0.0)", surface.a, 0.0f, 1e-3f);

  const glm::vec4 outside =
      sdfgiEvaluateVoxelCpu(glm::vec3(2.5f, 0.0f, 0.0f), tris.data(), tris.size(), 50.0f);
  expect_near("cpu sdf outside (+1.5)", outside.a, 1.5f, 1e-3f);
}

void testShaderLayouts(Blunder::SlangCompiler& compiler) {
  using namespace Blunder;
  uint32_t expected[k_max_expected_descriptor_bindings]{};
  uint32_t sets[k_max_expected_descriptor_bindings]{};
  ShaderDescriptorKind kinds[k_max_expected_descriptor_bindings]{};
  uint32_t count = 0;

  {
    auto res = compiler.compileComputeProgram("engine/shaders/sdfgi_cascade_clear.slang");
    expect_true("clear shader SPIR-V non-empty", !res.compute.spirv_code.empty());
    fillSdfgiCascadeClearExpectedBindings(expected, sets, &count, kinds);
    expect_true("clear shader layout matches",
                shaderResourceBindingsMatch(res.layout, expected, count, sets, kinds));
  }
  {
    auto res = compiler.compileComputeProgram("engine/shaders/sdfgi_cascade_voxelize.slang");
    expect_true("voxelize shader SPIR-V non-empty", !res.compute.spirv_code.empty());
    fillSdfgiCascadeVoxelizeExpectedBindings(expected, sets, &count, kinds);
    expect_true("voxelize shader layout matches",
                shaderResourceBindingsMatch(res.layout, expected, count, sets, kinds));
  }
  {
    auto res = compiler.compileComputeProgram("engine/shaders/sdfgi_cascade_jfa.slang");
    expect_true("jfa shader SPIR-V non-empty", !res.compute.spirv_code.empty());
    fillSdfgiCascadeJfaExpectedBindings(expected, sets, &count, kinds);
    expect_true("jfa shader layout matches",
                shaderResourceBindingsMatch(res.layout, expected, count, sets, kinds));
  }
  {
    auto res = compiler.compileComputeProgram("engine/shaders/sdfgi_cascade_finalize.slang");
    expect_true("finalize shader SPIR-V non-empty", !res.compute.spirv_code.empty());
    fillSdfgiCascadeFinalizeExpectedBindings(expected, sets, &count, kinds);
    expect_true("finalize shader layout matches",
                shaderResourceBindingsMatch(res.layout, expected, count, sets, kinds));
  }
  {
    auto res = compiler.compileComputeProgram("engine/shaders/sdfgi_cascade_inject.slang");
    expect_true("inject shader SPIR-V non-empty", !res.compute.spirv_code.empty());
    fillSdfgiCascadeInjectExpectedBindings(expected, sets, &count, kinds);
    expect_true("inject shader layout matches",
                shaderResourceBindingsMatch(res.layout, expected, count, sets, kinds));
  }
  {
    auto res = compiler.compileComputeProgram("engine/shaders/sdfgi_cascade_probes.slang");
    expect_true("probes shader SPIR-V non-empty", !res.compute.spirv_code.empty());
    fillSdfgiCascadeProbesExpectedBindings(expected, sets, &count, kinds);
    expect_true("probes shader layout matches",
                shaderResourceBindingsMatch(res.layout, expected, count, sets, kinds));
  }
  {
    auto res = compiler.compileGraphicsProgram("engine/shaders/sdfgi_cascade_slice_debug.slang");
    expect_true("slice debug VS non-empty", !res.vertex.spirv_code.empty());
    expect_true("slice debug FS non-empty", !res.fragment.spirv_code.empty());
    fillSdfgiCascadeSliceDebugExpectedBindings(expected, sets, &count, kinds);
    expect_true("slice debug layout matches",
                shaderResourceBindingsMatch(res.layout, expected, count, sets, kinds));
  }
  {
    auto res = compiler.compileGraphicsProgram("engine/shaders/deferred_lighting.slang");
    expect_true("deferred lighting VS non-empty after Step 4 probe hook",
                !res.vertex.spirv_code.empty());
    expect_true("deferred lighting FS non-empty after Step 4 probe hook",
                !res.fragment.spirv_code.empty());
    fillDeferredLightingExpectedBindings(expected, sets, &count, kinds);
    expect_true("deferred lighting layout matches (bindings 0-21)",
                shaderResourceBindingsMatch(res.layout, expected, count, sets, kinds));
  }
}

void testLightInjectInputsBuilder() {
  using namespace Blunder;
  SceneInstance scene;
  const glm::quat id_rot(1.0f, 0.0f, 0.0f, 0.0f);
  EntityId sun_e = scene.createEntity("SunLight", glm::vec3(0.0f), id_rot,
                                      glm::vec3(1.0f));
  LightComponent lc{};
  lc.enabled = true;
  lc.type = LightType::directional;
  lc.contribution = LightContribution::illuminateAndShadows;
  lc.color = glm::vec3(1.0f, 0.9f, 0.8f);
  lc.intensity = 2.5f;
  scene.setLight(sun_e, lc);
  scene.ensureWorldMatrices();

  EnvironmentComponent env =
      defaultWorldEnvironment("Resources/Textures/lut_world_01.png");
  const SdfgiLightInjectInputs from_scene =
      buildSdfgiLightInjectInputs(&scene, &env, true);
  expect_true("scene sun enabled", from_scene.sun_enabled);
  expect_near("scene sun dir unit len", glm::length(from_scene.sun_direction),
              1.0f, 1e-4f);
  // Identity rotation directional emits along -Z -> sun direction toward +Z.
  expect_near("scene sun dir z (+1)", from_scene.sun_direction.z, 1.0f, 1e-3f);
  expect_near("scene sun color.r", from_scene.sun_color.r, 2.5f, 1e-3f);
  expect_near("scene sun color.g", from_scene.sun_color.g, 2.25f, 1e-3f);
  expect_true("scene sky enabled when world_look on", from_scene.sky_enabled);
  expect_near("scene sky energy", from_scene.sky_energy, env.sky_energy, 1e-4f);

  const glm::vec3 fb_dir(0.0f, 1.0f, 1.0f);
  const glm::vec3 fb_col(1.2f, 1.0f, 0.8f);
  const SdfgiLightInjectInputs fallback =
      buildSdfgiLightInjectInputs(nullptr, &env, false, &fb_dir, &fb_col);
  expect_true("fallback sun enabled", fallback.sun_enabled);
  expect_true("sky disabled when world_look off", !fallback.sky_enabled);
  expect_near("fallback sun dir len", glm::length(fallback.sun_direction), 1.0f,
              1e-4f);
  expect_near("fallback sun color.r", fallback.sun_color.r, 1.2f, 1e-4f);

  // Negative directional light preserves signed radiance from fillEvaluatedLight.
  SceneInstance neg_scene;
  EntityId neg_sun_e = neg_scene.createEntity("NegSunLight", glm::vec3(0.0f),
                                              id_rot, glm::vec3(1.0f));
  LightComponent neg_lc = lc;
  neg_lc.negative = true;
  neg_scene.setLight(neg_sun_e, neg_lc);
  neg_scene.ensureWorldMatrices();
  const SdfgiLightInjectInputs neg_from_scene =
      buildSdfgiLightInjectInputs(&neg_scene, &env, true);
  expect_true("negative scene sun enabled", neg_from_scene.sun_enabled);
  expect_near("negative scene sun color.r", neg_from_scene.sun_color.r, -2.5f,
              1e-3f);
  expect_near("negative scene sun color.g", neg_from_scene.sun_color.g, -2.25f,
              1e-3f);
  expect_near("negative scene sun color.b", neg_from_scene.sun_color.b, -2.0f,
              1e-3f);

  // Negative fallback sun color also stays signed.
  const glm::vec3 neg_fb_col(-1.2f, -1.0f, -0.8f);
  const SdfgiLightInjectInputs neg_fallback =
      buildSdfgiLightInjectInputs(nullptr, &env, false, &fb_dir, &neg_fb_col);
  expect_true("negative fallback sun enabled", neg_fallback.sun_enabled);
  expect_near("negative fallback sun color.r", neg_fallback.sun_color.r, -1.2f,
              1e-4f);
  expect_near("negative fallback sun color.g", neg_fallback.sun_color.g, -1.0f,
              1e-4f);
  expect_near("negative fallback sun color.b", neg_fallback.sun_color.b, -0.8f,
              1e-4f);
}

void buildOcclusionTestScene(Blunder::SceneInstance& scene,
                             glm::vec3 floor_albedo) {
  using namespace Blunder;
  const glm::quat id_rot(1.0f, 0.0f, 0.0f, 0.0f);
  const glm::vec3 one(1.0f);

  // 1. Static opaque floor slab: x,y in [-5, 5], z in [-2, 0] (top at z = 0).
  {
    auto mat = makeMaterial("assets/Materials/floor_stone.mat",
                            glm::vec4(floor_albedo, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/floor_slab.mesh.yaml",
                            glm::vec3(5.0f, 5.0f, 1.0f), mat);
    EntityId e = scene.createEntity("StaticFloor", glm::vec3(0.0f, 0.0f, -1.0f),
                                    id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 2. Near static opaque overhead roof inside Cascade 0:
  //    x,y in [-1.5, 1.5], z in [2.0, 3.0]. Casts +Z sun shadow onto floor
  //    center (0.125, 0.125, 0.0) while leaving x = +3.625 unoccluded.
  {
    auto mat = makeMaterial("assets/Materials/roof_stone.mat",
                            glm::vec4(0.6f, 0.6f, 0.6f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/roof_slab.mesh.yaml",
                            glm::vec3(1.5f, 1.5f, 0.5f), mat);
    EntityId e = scene.createEntity("NearRoofBlocker",
                                    glm::vec3(0.0f, 0.0f, 2.5f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 3. Distant static opaque roof OUTSIDE Cascade 0 ([-8,8]) and INSIDE
  //    Cascade 1 ([-16,16]): x in [-5.375, -2.375], y in [-1.5, 1.5],
  //    z in [10.0, 12.0]. Tests cross-cascade SDF sphere-march occlusion!
  {
    auto mat = makeMaterial("assets/Materials/high_roof.mat",
                            glm::vec4(0.5f, 0.5f, 0.5f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/high_roof.mesh.yaml",
                            glm::vec3(1.5f, 1.5f, 1.0f), mat);
    EntityId e = scene.createEntity("Cascade1HighBlocker",
                                    glm::vec3(-3.875f, 0.0f, 11.0f), id_rot,
                                    one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 4. Dynamic character hovering directly over the unoccluded floor spot
  //    (x = +3.625, y = 0, z = 2.5): MUST stay out of the SDF and MUST NOT
  //    block the sun on the floor below!
  {
    auto mat = makeMaterial("assets/Materials/dynamic_char.mat",
                            glm::vec4(0.9f, 0.2f, 0.2f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/char_proxy.mesh.yaml",
                            glm::vec3(1.0f, 1.0f, 0.5f), mat);
    EntityId e = scene.createEntity("HoveringDynamicChar",
                                    glm::vec3(3.625f, 0.0f, 2.5f), id_rot, one);
    scene.setCharacterController(e, CharacterControllerComponent{});
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  scene.ensureWorldMatrices();
}

void testGpuLightInjectionAndOcclusion(Blunder::SlangCompiler& compiler) {
  using namespace Blunder;

  VulkanContext ctx;
  VulkanContextCreateInfo ctx_info{};
  ctx_info.window_system = nullptr;
  ctx_info.enable_validation = false;
  ctx_info.slang_build_tag = compiler.buildTag();
  ctx.initialize(ctx_info);

  VulkanSync sync;
  sync.initialize(&ctx, VulkanSync::k_max_frames_in_flight);
  ctx.bindSync(&sync);

  VulkanAllocator allocator;
  allocator.initialize(&ctx);

  SdfgiCascadePass pass;
  pass.initialize(&ctx, &allocator, &compiler);

  const glm::vec3 floor_albedo(0.8f, 0.4f, 0.2f);
  SceneInstance scene;
  buildOcclusionTestScene(scene, floor_albedo);
  pass.syncSceneGeometry(&scene);

  const glm::vec3 cam_pos(0.0f, 0.0f, 0.0f);
  auto idx = [](uint32_t x, uint32_t y, uint32_t z) -> size_t {
    return static_cast<size_t>(x) +
           static_cast<size_t>(y) * k_sdfgi_cascade_resolution +
           static_cast<size_t>(z) * k_sdfgi_cascade_resolution *
               k_sdfgi_cascade_resolution;
  };

  // --- Sub-test A: Sun-only direct light + SDF-march occlusion ---
  // sun_color = PI => expected unoccluded Lambertian outgoing radiance = albedo.
  constexpr float kPi = 3.14159265f;
  SdfgiLightInjectInputs sun_only{};
  sun_only.sun_enabled = true;
  sun_only.sun_direction = glm::vec3(0.0f, 0.0f, 1.0f);
  sun_only.sun_color = glm::vec3(kPi, kPi, kPi);
  sun_only.sky_enabled = false;

  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, cam_pos, 0.25f);
    pass.recordLightInjection(cmd, sun_only, true);
    ctx.endImmediateCommands(cmd);
  }

  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    expect_true("radiance cascade ready", pass.radianceReady(c));
    expect_true("radiance image valid", pass.radianceImage(c) != VK_NULL_HANDLE);
    expect_true("radiance view valid",
                pass.radianceImageView(c) != VK_NULL_HANDLE);
  }

  eastl::vector<glm::vec4> rad_sun;
  expect_true("readback cascade 0 sun-only radiance",
              pass.readbackRadianceVolume(0, rad_sun));
  expect_true("radiance volume has 64^3 voxels",
              rad_sun.size() == k_sdfgi_cascade_voxel_count);

  // Unoccluded floor surface voxel (46, 32, 32) -> world (+3.625, +0.125, +0.125),
  // directly beneath the EXCLUDED dynamic character -> MUST be fully sun-lit!
  const glm::vec4 lit_floor_sun = rad_sun[idx(46, 32, 32)];
  expect_near("sun-only unoccluded floor coverage == 1", lit_floor_sun.a, 1.0f,
              0.01f);
  expect_near("sun-only unoccluded floor radiance.r == albedo.r",
              lit_floor_sun.r, floor_albedo.r, 0.04f);
  expect_near("sun-only unoccluded floor radiance.g == albedo.g",
              lit_floor_sun.g, floor_albedo.g, 0.04f);
  expect_near("sun-only unoccluded floor radiance.b == albedo.b",
              lit_floor_sun.b, floor_albedo.b, 0.04f);

  // Near-occluded floor surface voxel (32, 32, 32) -> world (+0.125, +0.125, +0.125)
  // directly beneath NearRoofBlocker -> MUST be shadowed (0 sun)!
  const glm::vec4 near_occ_sun = rad_sun[idx(32, 32, 32)];
  expect_near("sun-only near-occluded floor coverage == 1", near_occ_sun.a,
              1.0f, 0.01f);
  expect_near("sun-only near-occluded floor radiance.r == 0", near_occ_sun.r,
              0.0f, 0.02f);
  expect_near("sun-only near-occluded floor radiance.g == 0", near_occ_sun.g,
              0.0f, 0.02f);
  expect_near("sun-only near-occluded floor radiance.b == 0", near_occ_sun.b,
              0.0f, 0.02f);

  // Cross-cascade occluded floor voxel (16, 32, 32) -> world (-3.875, +0.125, +0.125)
  // directly beneath Cascade1HighBlocker (z in [10, 12], outside cascade 0!) ->
  // SDF march must promote to cascade 1 and hit the blocker!
  const glm::vec4 far_occ_sun = rad_sun[idx(16, 32, 32)];
  expect_near("sun-only cross-cascade occluded floor coverage == 1",
              far_occ_sun.a, 1.0f, 0.01f);
  expect_near("sun-only cross-cascade occluded floor radiance.r == 0",
              far_occ_sun.r, 0.0f, 0.02f);

  // Top of near roof (32, 32, 44) -> world (+0.125, +0.125, +3.125), albedo=0.6 -> LIT.
  const glm::vec4 roof_top_sun = rad_sun[idx(32, 32, 44)];
  expect_near("sun-only roof top coverage == 1", roof_top_sun.a, 1.0f, 0.01f);
  expect_near("sun-only roof top radiance.r == 0.6", roof_top_sun.r, 0.6f,
              0.04f);

  // Underside of near roof (32, 32, 39) -> world (+0.125, +0.125, +1.875), n=-Z -> 0.
  const glm::vec4 roof_bot_sun = rad_sun[idx(32, 32, 39)];
  expect_near("sun-only roof underside coverage == 1", roof_bot_sun.a, 1.0f,
              0.01f);
  expect_near("sun-only roof underside radiance.r == 0", roof_bot_sun.r, 0.0f,
              0.02f);

  // Empty air voxel (46, 32, 52) -> world (+3.625, +0.125, +5.125) -> 0 coverage & 0 rad.
  const glm::vec4 empty_air = rad_sun[idx(46, 32, 52)];
  expect_near("empty air coverage == 0", empty_air.a, 0.0f, 0.001f);
  expect_near("empty air radiance.r == 0", empty_air.r, 0.0f, 0.001f);

  // Deep solid voxel inside floor (46, 32, 28) -> world (+3.625, +0.125, -0.875) -> 0.
  const glm::vec4 deep_solid = rad_sun[idx(46, 32, 28)];
  expect_near("deep solid coverage == 0", deep_solid.a, 0.0f, 0.001f);
  expect_near("deep solid radiance.r == 0", deep_solid.r, 0.0f, 0.001f);

  // --- Sub-test B: Procedural sky-only injection ---
  SdfgiLightInjectInputs sky_only{};
  sky_only.sun_enabled = false;
  sky_only.sun_direction = glm::vec3(0.0f, 0.0f, 1.0f);
  sky_only.sky_enabled = true;
  const EnvironmentComponent env =
      defaultWorldEnvironment("Resources/Textures/lut_world_01.png");
  sky_only.sky_top = env.sky_top;
  sky_only.sky_horizon = env.sky_horizon;
  sky_only.sky_curve = env.sky_curve;
  sky_only.sky_energy = env.sky_energy;
  sky_only.sun_angle_max = env.sun_angle_max;
  sky_only.sun_curve = env.sun_curve;
  sky_only.background_energy = env.background_energy;

  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordLightInjection(cmd, sky_only);
    ctx.endImmediateCommands(cmd);
  }

  eastl::vector<glm::vec4> rad_sky;
  expect_true("readback cascade 0 sky-only radiance",
              pass.readbackRadianceVolume(0, rad_sky));

  const glm::vec4 lit_floor_sky = rad_sky[idx(46, 32, 32)];
  const glm::vec4 occ_floor_sky = rad_sky[idx(32, 32, 32)];
  const glm::vec4 roof_bot_sky = rad_sky[idx(32, 32, 39)];
  expect_near("sky-only floor coverage == 1", lit_floor_sky.a, 1.0f, 0.01f);
  expect_true("sky-only upward floor receives positive sky radiance",
              lit_floor_sky.r > 0.05f && lit_floor_sky.g > 0.03f &&
                  lit_floor_sky.b > 0.03f);
  expect_true("sky-only upward floor stays below blown-out sky_energy wash",
              lit_floor_sky.r < 0.5f && lit_floor_sky.g < 0.3f &&
                  lit_floor_sky.b < 0.3f);
  expect_near("sky-only shadowed floor receives unoccluded sky in Step 2",
              occ_floor_sky.r, lit_floor_sky.r, 0.05f);
  expect_near("sky-only downward underside receives zero underground sky",
              roof_bot_sky.r + roof_bot_sky.g + roof_bot_sky.b, 0.0f, 0.01f);

  // --- Sub-test C: Combined sun + sky injection + radiance slice debug ---
  SdfgiLightInjectInputs both = sky_only;
  both.sun_enabled = true;
  both.sun_color = sun_only.sun_color;

  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordLightInjection(cmd, both);
    ctx.endImmediateCommands(cmd);
  }

  eastl::vector<glm::vec4> rad_both;
  expect_true("readback cascade 0 combined radiance",
              pass.readbackRadianceVolume(0, rad_both));

  const glm::vec4 lit_both = rad_both[idx(46, 32, 32)];
  const glm::vec4 occ_both = rad_both[idx(32, 32, 32)];
  expect_near("combined lit floor.r == sun + sky", lit_both.r,
              lit_floor_sun.r + lit_floor_sky.r, 0.05f);
  expect_near("combined occ floor.r == sky only", occ_both.r, occ_floor_sky.r,
              0.05f);
  expect_true("combined lit floor strictly brighter than shadowed floor",
              lit_both.r > occ_both.r + 0.5f);

  // Coarser Cascade 1 readback check (cell=0.5m, origin=(-16,-16,-16)):
  // Floor top at (+3.75, +0.25, +0.25) -> voxel (39, 32, 32) -> lit!
  eastl::vector<glm::vec4> rad_c1;
  expect_true("readback cascade 1 combined radiance",
              pass.readbackRadianceVolume(1, rad_c1));
  const glm::vec4 c1_lit = rad_c1[idx(39, 32, 32)];
  expect_near("cascade 1 lit floor coverage == 1", c1_lit.a, 1.0f, 0.01f);
  expect_true("cascade 1 lit floor radiance > 0.5", c1_lit.r > 0.5f);

  // Verify radiance slice debug mode renders non-zero colored pixels.
  OffscreenRenderTarget offscreen;
  offscreen.initialize(&ctx, &allocator, 128, 128);
  offscreen.setActiveBufferIndex(0);

  SdfgiSliceDebugSettings debug_cfg{};
  debug_cfg.enabled = true;
  debug_cfg.cascade_index = 0;
  debug_cfg.axis = SdfgiSliceAxis::z;
  debug_cfg.slice_position = 32.5f / 64.0f;  // z = +0.125 floor surface slice
  debug_cfg.mode = SdfgiSliceVisualMode::radiance;

  VulkanBuffer readback;
  const VkDeviceSize rgba_bytes = 128u * 128u * 4u;
  readback.create(&allocator, rgba_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VMA_MEMORY_USAGE_GPU_TO_CPU);

  {
    VkCommandBuffer slice_cmd = ctx.beginImmediateCommands();
    offscreen.cmdBarrierToShaderRead(slice_cmd);
    pass.recordSliceDebug(slice_cmd, &offscreen, cam_pos, debug_cfg, 0);
    offscreen.cmdBarrierToTransferSrc(slice_cmd);
    VkBufferImageCopy copy{};
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.layerCount = 1;
    copy.imageExtent = {128, 128, 1};
    vkCmdCopyImageToBuffer(slice_cmd, offscreen.getImage(),
                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           readback.getBuffer(), 1, &copy);
    ctx.endImmediateCommands(slice_cmd);
  }

  eastl::vector<uint8_t> pixels(rgba_bytes, 0);
  expect_true("radiance slice debug readback succeeded",
              readback.download(pixels.data(), rgba_bytes));
  uint32_t bright_rad_pixels = 0;
  for (size_t i = 0; i < 128u * 128u; ++i) {
    const uint8_t r = pixels[i * 4u + 0u];
    const uint8_t g = pixels[i * 4u + 1u];
    if (r > 120 && g > 80) {
      ++bright_rad_pixels;
    }
  }
  expect_true("radiance slice debug renders lit surface voxels",
              bright_rad_pixels > 50u);

  // --- Sub-test D: Negative directional light (LightComponent::negative=true) ---
  // Positive directional light + sky vs identical directional light with
  // negative=true + sky. Negative directional light must darken facing
  // unoccluded surface voxels while leaving occluded voxels untouched.
  SceneInstance light_scene;
  const glm::quat id_rot(1.0f, 0.0f, 0.0f, 0.0f);
  EntityId sun_ent = light_scene.createEntity("DirSun", glm::vec3(0.0f), id_rot,
                                              glm::vec3(1.0f));
  LightComponent dir_lc{};
  dir_lc.enabled = true;
  dir_lc.type = LightType::directional;
  dir_lc.contribution = LightContribution::illuminateAndShadows;
  dir_lc.color = glm::vec3(1.0f, 1.0f, 1.0f);
  dir_lc.intensity = kPi;
  dir_lc.negative = false;
  light_scene.setLight(sun_ent, dir_lc);
  light_scene.ensureWorldMatrices();

  const SdfgiLightInjectInputs pos_scene_inputs =
      buildSdfgiLightInjectInputs(&light_scene, &env, true);
  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordLightInjection(cmd, pos_scene_inputs, true);
    ctx.endImmediateCommands(cmd);
  }
  eastl::vector<glm::vec4> rad_pos_scene;
  expect_true("readback cascade 0 positive-light scene radiance",
              pass.readbackRadianceVolume(0, rad_pos_scene));
  const glm::vec4 pos_lit = rad_pos_scene[idx(46, 32, 32)];
  expect_near("positive scene light lit floor.r matches combined", pos_lit.r,
              lit_both.r, 0.05f);

  dir_lc.negative = true;
  light_scene.setLight(sun_ent, dir_lc);
  const SdfgiLightInjectInputs neg_scene_inputs =
      buildSdfgiLightInjectInputs(&light_scene, &env, true);
  expect_true("negative directional inputs have negative sun_color",
              neg_scene_inputs.sun_color.r < -3.0f);
  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordLightInjection(cmd, neg_scene_inputs, true);
    ctx.endImmediateCommands(cmd);
  }
  eastl::vector<glm::vec4> rad_neg_scene;
  expect_true("readback cascade 0 negative-light scene radiance",
              pass.readbackRadianceVolume(0, rad_neg_scene));
  const glm::vec4 neg_lit = rad_neg_scene[idx(46, 32, 32)];
  const glm::vec4 neg_occ = rad_neg_scene[idx(32, 32, 32)];
  expect_near("negative light floor coverage == 1", neg_lit.a, 1.0f, 0.01f);
  expect_true("negative directional light darkens facing surface vs positive",
              neg_lit.r < pos_lit.r - 1.0f && neg_lit.g < pos_lit.g - 0.5f &&
                  neg_lit.b < pos_lit.b - 0.25f);
  expect_near("negative directional light darkens sky by -albedo.r", neg_lit.r,
              lit_floor_sky.r - floor_albedo.r, 0.06f);
  expect_near("negative directional light leaves occluded floor at sky only",
              neg_occ.r, occ_floor_sky.r, 0.05f);

  // Sun-only negative directional light yields signed negative surface radiance.
  const SdfgiLightInjectInputs neg_sun_only =
      buildSdfgiLightInjectInputs(&light_scene, &env, false);
  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordLightInjection(cmd, neg_sun_only, true);
    ctx.endImmediateCommands(cmd);
  }
  eastl::vector<glm::vec4> rad_neg_sun_only;
  expect_true("readback cascade 0 negative sun-only radiance",
              pass.readbackRadianceVolume(0, rad_neg_sun_only));
  const glm::vec4 neg_only_lit = rad_neg_sun_only[idx(46, 32, 32)];
  const glm::vec4 neg_only_occ = rad_neg_sun_only[idx(32, 32, 32)];
  expect_near("negative sun-only facing floor.r == -albedo.r", neg_only_lit.r,
              -floor_albedo.r, 0.04f);
  expect_near("negative sun-only occluded floor.r == 0", neg_only_occ.r, 0.0f,
              0.02f);

  std::fprintf(
      stdout,
      "GPU SDFGI Step 2 light injection verified: sun_lit=(%.3f,%.3f,%.3f) "
      "near_occ=(%.3f) cross_cascade_occ=(%.3f) sky=(%.3f,%.3f,%.3f) "
      "combined_lit=%.3f combined_occ=%.3f neg_lit=%.3f neg_sun_only=%.3f "
      "rad_slice_px=%u\n",
      static_cast<double>(lit_floor_sun.r),
      static_cast<double>(lit_floor_sun.g),
      static_cast<double>(lit_floor_sun.b),
      static_cast<double>(near_occ_sun.r),
      static_cast<double>(far_occ_sun.r),
      static_cast<double>(lit_floor_sky.r),
      static_cast<double>(lit_floor_sky.g),
      static_cast<double>(lit_floor_sky.b), static_cast<double>(lit_both.r),
      static_cast<double>(occ_both.r), static_cast<double>(neg_lit.r),
      static_cast<double>(neg_only_lit.r), bright_rad_pixels);

  readback.destroy();
  offscreen.shutdown();
  pass.shutdown();
  allocator.shutdown();
  ctx.bindSync(nullptr);
  sync.shutdown();
  ctx.shutdown();
}

void testGpuCascadeAndSliceDebug(Blunder::SlangCompiler& compiler) {
  using namespace Blunder;

  VulkanContext ctx;
  VulkanContextCreateInfo ctx_info{};
  ctx_info.window_system = nullptr;
  ctx_info.enable_validation = false;
  ctx_info.slang_build_tag = compiler.buildTag();
  ctx.initialize(ctx_info);

  VulkanSync sync;
  sync.initialize(&ctx, VulkanSync::k_max_frames_in_flight);
  ctx.bindSync(&sync);

  VulkanAllocator allocator;
  allocator.initialize(&ctx);

  SdfgiCascadePass pass;
  pass.initialize(&ctx, &allocator, &compiler);

  const glm::vec3 solid_albedo(0.8f, 0.25f, 0.15f);
  SceneInstance scene;
  buildMixedTestScene(scene, solid_albedo);
  pass.syncSceneGeometry(&scene);

  expect_true("GPU pass uploaded 12 static opaque tris",
              pass.uploadedTriangleCount() == 12u);

  const glm::vec3 cam_pos(0.0f, 0.0f, 0.0f);
  VkCommandBuffer cmd = ctx.beginImmediateCommands();
  pass.recordCascadeUpdate(cmd, cam_pos, 0.25f);
  ctx.endImmediateCommands(cmd);

  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    expect_true("cascade ready after GPU update", pass.cascadeReady(c));
    expect_true("cascade image valid", pass.cascadeImage(c) != VK_NULL_HANDLE);
  }

  // Read back Cascade 0 (64^3, cell=0.25m, origin=(-8,-8,-8)).
  eastl::vector<glm::vec4> voxels0;
  expect_true("readback cascade 0 succeeded",
              pass.readbackCascadeVolume(0, voxels0));
  expect_true("cascade 0 has 64^3 voxels",
              voxels0.size() == k_sdfgi_cascade_voxel_count);

  auto voxel_at = [&](uint32_t x, uint32_t y, uint32_t z) -> glm::vec4 {
    return voxels0[x + y * k_sdfgi_cascade_resolution +
                   z * k_sdfgi_cascade_resolution * k_sdfgi_cascade_resolution];
  };

  // Voxel (32, 32, 32) -> world center (+0.125, +0.125, +0.125) inside 2x2x2 cube.
  // Exact SDF = -(1.0 - 0.125) = -0.875m.
  const glm::vec4 v_in = voxel_at(32, 32, 32);
  expect_true("GPU cascade 0 interior signed distance is negative", v_in.a < -0.5f);
  expect_near("GPU cascade 0 interior SDF ~ -0.875m", v_in.a, -0.875f, 0.05f);
  expect_near("GPU cascade 0 interior albedo.r", v_in.r, solid_albedo.r, 0.02f);
  expect_near("GPU cascade 0 interior albedo.g", v_in.g, solid_albedo.g, 0.02f);
  expect_near("GPU cascade 0 interior albedo.b", v_in.b, solid_albedo.b, 0.02f);

  // Voxel (40, 32, 32) -> world center (+2.125, +0.125, +0.125) outside cube.
  // Exact SDF = +2.125 - 1.0 = +1.125m.
  const glm::vec4 v_out = voxel_at(40, 32, 32);
  expect_true("GPU cascade 0 exterior signed distance is positive", v_out.a > 0.8f);
  expect_near("GPU cascade 0 exterior SDF ~ +1.125m", v_out.a, 1.125f, 0.05f);
  expect_near("GPU cascade 0 exterior albedo.r", v_out.r, solid_albedo.r, 0.02f);

  // Voxel (48, 32, 32) -> world center (+4.125, +0.125, +0.125): center of excluded
  // PaperSheetCard! Must remain positive distance (~3.125m to StaticStoneBlock).
  const glm::vec4 v_paper = voxel_at(48, 32, 32);
  expect_true("GPU cascade 0 excludes paper sheet (positive dist)", v_paper.a > 2.5f);
  expect_near("GPU cascade 0 at paper card = dist to stone (~3.125m)",
              v_paper.a, 3.125f, 0.08f);

  // Voxel (15, 32, 32) -> world center (-4.125, +0.125, +0.125): center of excluded
  // WiggleBush vegetation! Must remain positive distance (~3.125m).
  const glm::vec4 v_veg = voxel_at(15, 32, 32);
  expect_true("GPU cascade 0 excludes vegetation (positive dist)", v_veg.a > 2.5f);
  expect_near("GPU cascade 0 at vegetation = dist to stone (~3.125m)",
              v_veg.a, 3.125f, 0.08f);

  // Verify coarser cascade 1 (cell=0.5m, origin=(-16,-16,-16)) also has valid SDF + albedo.
  eastl::vector<glm::vec4> voxels1;
  expect_true("readback cascade 1 succeeded",
              pass.readbackCascadeVolume(1, voxels1));
  const glm::vec4 c1_in =
      voxels1[32 + 32 * 64 + 32 * 64 * 64];  // world (+0.25, +0.25, +0.25) -> -0.75m
  expect_true("GPU cascade 1 interior negative", c1_in.a < -0.4f);
  expect_near("GPU cascade 1 interior SDF ~ -0.75m", c1_in.a, -0.75f, 0.08f);
  expect_near("GPU cascade 1 albedo.r", c1_in.r, solid_albedo.r, 0.02f);

  // Render the slice debug view onto a 128x128 offscreen target and read back RGBA8.
  OffscreenRenderTarget offscreen;
  offscreen.initialize(&ctx, &allocator, 128, 128);
  offscreen.setActiveBufferIndex(0);

  SdfgiSliceDebugSettings debug_cfg{};
  debug_cfg.enabled = true;
  debug_cfg.cascade_index = 0;
  debug_cfg.axis = SdfgiSliceAxis::z;
  debug_cfg.slice_position = 0.5f;
  debug_cfg.mode = SdfgiSliceVisualMode::sdf;

  VulkanBuffer readback;
  const VkDeviceSize rgba_bytes = 128u * 128u * 4u;
  readback.create(&allocator, rgba_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VMA_MEMORY_USAGE_GPU_TO_CPU);

  VkCommandBuffer slice_cmd = ctx.beginImmediateCommands();
  offscreen.cmdBarrierToShaderRead(slice_cmd);
  pass.recordSliceDebug(slice_cmd, &offscreen, cam_pos, debug_cfg, 0);
  offscreen.cmdBarrierToTransferSrc(slice_cmd);
  VkBufferImageCopy copy{};
  copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  copy.imageSubresource.layerCount = 1;
  copy.imageExtent = {128, 128, 1};
  vkCmdCopyImageToBuffer(slice_cmd, offscreen.getImage(),
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         readback.getBuffer(), 1, &copy);
  ctx.endImmediateCommands(slice_cmd);

  eastl::vector<uint8_t> pixels(rgba_bytes, 0);
  expect_true("slice debug readback succeeded",
              readback.download(pixels.data(), rgba_bytes));

  // Verify the rendered slice contains warm inside pixels (R > B) AND cool outside pixels (B > R).
  uint32_t warm_pixels = 0;
  uint32_t cool_pixels = 0;
  for (size_t i = 0; i < 128u * 128u; ++i) {
    const uint8_t r = pixels[i * 4u + 0u];
    const uint8_t b = pixels[i * 4u + 2u];
    if (r > 140 && r > b + 40) {
      ++warm_pixels;
    }
    if (b > 80 && b > r + 20) {
      ++cool_pixels;
    }
  }
  expect_true("slice debug renders inside-solid warm region", warm_pixels > 16u);
  expect_true("slice debug renders outside-free-space cool region", cool_pixels > 100u);

  std::fprintf(stdout,
               "GPU SDFGI cascade verified: c0_in=(%.3f,%.3f,%.3f | d=%.3f) "
               "c0_out=(d=%.3f) c0_paper=(d=%.3f) c0_veg=(d=%.3f) "
               "slice_warm=%u slice_cool=%u\n",
               static_cast<double>(v_in.r), static_cast<double>(v_in.g),
               static_cast<double>(v_in.b), static_cast<double>(v_in.a),
               static_cast<double>(v_out.a), static_cast<double>(v_paper.a),
               static_cast<double>(v_veg.a), warm_pixels, cool_pixels);

  readback.destroy();
  offscreen.shutdown();
  pass.shutdown();
  allocator.shutdown();
  ctx.bindSync(nullptr);
  sync.shutdown();
  ctx.shutdown();
}

void buildProbeTestScene(Blunder::SceneInstance& scene, glm::vec3 floor_albedo,
                         bool include_dynamic_character) {
  using namespace Blunder;
  const glm::quat id_rot(1.0f, 0.0f, 0.0f, 0.0f);
  const glm::vec3 one(1.0f);

  // 1. Static opaque sunlit floor: x in [1.0, 6.0], y in [-5.0, 5.0],
  //    z in [-2.0, 0.0] (top surface at z = 0, n = +Z).
  {
    auto mat = makeMaterial("assets/Materials/probe_floor.mat",
                            glm::vec4(floor_albedo, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/probe_floor.mesh.yaml",
                            glm::vec3(2.5f, 5.0f, 1.0f), mat);
    EntityId e = scene.createEntity("ProbeStaticFloor",
                                    glm::vec3(3.5f, 0.0f, -1.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 2. Static opaque vertical occluder wall separating x < -0.5 from the lit
  //    floor at x in [1.0, 6.0]: x in [-0.5, 0.5], y in [-5.0, 5.0],
  //    z in [-2.0, 4.0]. Vertical faces have n = (+-1, 0, 0), so under a +Z sun
  //    the wall's -X face facing the occluded probe is unlit.
  {
    auto mat = makeMaterial("assets/Materials/probe_wall.mat",
                            glm::vec4(0.5f, 0.5f, 0.5f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/probe_wall.mesh.yaml",
                            glm::vec3(0.5f, 5.0f, 3.0f), mat);
    EntityId e = scene.createEntity("ProbeOccluderWall",
                                    glm::vec3(0.0f, 0.0f, 1.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 3. Optional dynamic character placed right between the lit floor (z=0) and
  //    probe (11, 8, 8) at (+3.5, +0.5, +0.5), plus hovering above it. MUST be
  //    excluded from SDFGI and MUST NOT alter probe irradiance or occlusion.
  if (include_dynamic_character) {
    auto mat = makeMaterial("assets/Materials/probe_dynamic_char.mat",
                            glm::vec4(0.1f, 0.1f, 0.9f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/probe_dynamic_char.mesh.yaml",
                            glm::vec3(1.25f, 1.25f, 0.15f), mat);
    EntityId low = scene.createEntity("DynamicCharBetweenProbeAndFloor",
                                      glm::vec3(3.5f, 0.5f, 0.25f), id_rot, one);
    scene.setCharacterController(low, CharacterControllerComponent{});
    MeshRendererComponent mr_low{};
    mr_low.mesh = mesh;
    mr_low.material = mat;
    scene.setMeshRenderer(low, mr_low);

    EntityId high = scene.createEntity("DynamicCharAboveProbe",
                                       glm::vec3(3.5f, 0.5f, 2.0f), id_rot, one);
    scene.setCharacterController(high, CharacterControllerComponent{});
    MeshRendererComponent mr_high{};
    mr_high.mesh = mesh;
    mr_high.material = mat;
    scene.setMeshRenderer(high, mr_high);
  }

  scene.ensureWorldMatrices();
}

void testGpuProbesBounceAndTemporal(Blunder::SlangCompiler& compiler) {
  using namespace Blunder;

  VulkanContext ctx;
  VulkanContextCreateInfo ctx_info{};
  ctx_info.window_system = nullptr;
  ctx_info.enable_validation = false;
  ctx_info.slang_build_tag = compiler.buildTag();
  ctx.initialize(ctx_info);

  VulkanSync sync;
  sync.initialize(&ctx, VulkanSync::k_max_frames_in_flight);
  ctx.bindSync(&sync);

  VulkanAllocator allocator;
  allocator.initialize(&ctx);

  SdfgiCascadePass pass;
  pass.initialize(&ctx, &allocator, &compiler);

  expect_true("pass probeResolution == 16", pass.probeResolution() == 16u);

  const glm::vec3 floor_albedo(0.8f, 0.4f, 0.2f);
  SceneInstance static_scene;
  buildProbeTestScene(static_scene, floor_albedo, false);
  pass.syncSceneGeometry(&static_scene);
  const uint32_t static_tri_count = pass.uploadedTriangleCount();
  expect_true("probe test scene has static triangles", static_tri_count > 0u);

  constexpr float kPi = 3.14159265f;
  SdfgiLightInjectInputs sun_only{};
  sun_only.sun_enabled = true;
  sun_only.sun_direction = glm::vec3(0.0f, 0.0f, 1.0f);
  sun_only.sun_color = glm::vec3(kPi, kPi, kPi);
  sun_only.sky_enabled = false;

  const glm::vec3 cam_pos(0.0f, 0.0f, 0.0f);
  auto pidx = [](uint32_t x, uint32_t y, uint32_t z) -> size_t {
    return static_cast<size_t>(x) +
           static_cast<size_t>(y) * k_sdfgi_probe_resolution +
           static_cast<size_t>(z) * k_sdfgi_probe_resolution *
               k_sdfgi_probe_resolution;
  };

  auto check_all_finite = [&](const eastl::vector<glm::vec4>& probes,
                              const char* label) {
    bool all_ok = true;
    for (const glm::vec4& p : probes) {
      if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) ||
          !std::isfinite(p.w)) {
        all_ok = false;
        break;
      }
    }
    expect_true(label, all_ok);
  };

  // --- Frame 0: direct radiance only (no bounce yet) ---
  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, cam_pos, 0.25f);
    pass.recordLightInjection(cmd, sun_only, true);
    pass.recordProbeUpdate(cmd, sun_only);
    ctx.endImmediateCommands(cmd);
  }

  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    expect_true("probe cascade ready", pass.probeReady(c));
    expect_true("probe image valid", pass.probeImage(c) != VK_NULL_HANDLE);
    expect_true("probe view valid", pass.probeImageView(c) != VK_NULL_HANDLE);
    eastl::vector<glm::vec4> check_c;
    expect_true("readback probe cascade succeeded",
                pass.readbackProbeVolume(c, check_c));
    expect_true("probe cascade has 16^3 (4096) probes",
                check_c.size() == k_sdfgi_probe_count);
    check_all_finite(check_c, "frame 0 probes finite");
  }

  eastl::vector<glm::vec4> probes_f0;
  expect_true("readback cascade 0 frame 0 probes",
              pass.readbackProbeVolume(0, probes_f0));

  // Cascade 0: origin=(-8,-8,-8), cell=0.25m, probeSpacing=1.0m.
  // Probe (11, 8, 8) -> world (+3.5, +0.5, +0.5), 0.5m above the lit floor.
  const glm::vec4 lit_f0 = probes_f0[pidx(11, 8, 8)];
  // Probe (6, 8, 8) -> world (-1.5, +0.5, +0.5), behind the static vertical wall.
  const glm::vec4 occ_f0 = probes_f0[pidx(6, 8, 8)];

  expect_true("frame 0 nearby probe has non-zero irradiance from sunlit floor",
              lit_f0.r > 0.4f && lit_f0.g > 0.2f && lit_f0.b > 0.1f);
  expect_near("frame 0 history weight == current blend (0.1)", lit_f0.a,
              k_sdfgi_probe_current_blend, 0.01f);
  expect_true("occluded probe behind static wall is darker than unoccluded probe",
              occ_f0.r < lit_f0.r * 0.2f &&
                  (occ_f0.r + occ_f0.g + occ_f0.b) <
                      (lit_f0.r + lit_f0.g + lit_f0.b) * 0.2f);

  // --- Frame 1: camera fixed -> temporal accumulation + bounce feedback ---
  eastl::vector<glm::vec4> c3_f0;
  expect_true("readback cascade 3 frame 0 probes",
              pass.readbackProbeVolume(3, c3_f0));

  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, cam_pos, 0.25f);
    pass.recordLightInjection(cmd, sun_only);
    pass.recordProbeUpdate(cmd, sun_only);
    ctx.endImmediateCommands(cmd);
  }

  eastl::vector<glm::vec4> probes_f1;
  expect_true("readback cascade 0 frame 1 probes",
              pass.readbackProbeVolume(0, probes_f1));
  check_all_finite(probes_f1, "frame 1 cascade 0 probes finite");

  const glm::vec4 lit_f1 = probes_f1[pidx(11, 8, 8)];
  expect_true("frame 1 history weight > frame 0 history weight",
              lit_f1.a > lit_f0.a + 0.05f);
  expect_near("frame 1 history weight == 0.19", lit_f1.a,
              k_sdfgi_probe_current_blend * k_sdfgi_probe_history_blend +
                  k_sdfgi_probe_current_blend,
              0.01f);
  expect_true("frame 1 bounced irradiance > frame 0 direct-only irradiance",
              lit_f1.r > lit_f0.r + 1e-3f);

  eastl::vector<glm::vec4> c3_f1;
  expect_true("readback cascade 3 frame 1 probes",
              pass.readbackProbeVolume(3, c3_f1));
  expect_true("cascade 3 frame 1 history weight > frame 0",
              c3_f1[pidx(8, 8, 8)].a > c3_f0[pidx(8, 8, 8)].a + 0.05f);

  // Run 4 additional stationary frames to verify bounded finite convergence.
  for (int step = 0; step < 4; ++step) {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordProbeUpdate(cmd, sun_only);
    ctx.endImmediateCommands(cmd);
  }
  eastl::vector<glm::vec4> probes_f5;
  expect_true("readback cascade 0 frame 5 probes",
              pass.readbackProbeVolume(0, probes_f5));
  check_all_finite(probes_f5, "frame 5 cascade 0 probes finite");
  const glm::vec4 lit_f5 = probes_f5[pidx(11, 8, 8)];
  expect_true("frame 5 irradiance stays bounded and positive",
              lit_f5.r > lit_f1.r && lit_f5.r < 10.0f);
  expect_true("frame 5 history weight grows monotonically <= 1.0",
              lit_f5.a > lit_f1.a + 0.1f && lit_f5.a <= 1.0f + 1e-3f);

  eastl::vector<glm::vec4> c3_f5;
  expect_true("readback cascade 3 frame 5 probes",
              pass.readbackProbeVolume(3, c3_f5));

  // --- Recenter check: move camera by (+0.5, 0, 0) ---
  // Cascade 0 (cell=0.25m) origin moves +0.5m -> MUST reset history weight!
  // Cascade 3 (cell=2.0m) snapped center remains (0,0,0) -> keeps accumulating!
  const glm::vec3 moved_cam(0.5f, 0.0f, 0.0f);
  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, moved_cam, 0.25f);
    pass.recordLightInjection(cmd, sun_only);
    pass.recordProbeUpdate(cmd, sun_only);
    ctx.endImmediateCommands(cmd);
  }

  eastl::vector<glm::vec4> probes_recenter;
  expect_true("readback cascade 0 after recenter",
              pass.readbackProbeVolume(0, probes_recenter));
  check_all_finite(probes_recenter, "recentered cascade 0 probes finite");
  const glm::vec4 lit_recenter = probes_recenter[pidx(11, 8, 8)];
  expect_near("recentering cascade 0 resets history weight to 0.1",
              lit_recenter.a, k_sdfgi_probe_current_blend, 0.01f);
  expect_true("recentered history weight strictly less than pre-recenter weight",
              lit_recenter.a < lit_f5.a - 0.2f);

  eastl::vector<glm::vec4> c3_after;
  expect_true("readback cascade 3 after small camera move",
              pass.readbackProbeVolume(3, c3_after));
  expect_true("unmoved cascade 3 keeps accumulating history weight",
              c3_after[pidx(8, 8, 8)].a > c3_f5[pidx(8, 8, 8)].a + 0.01f);

  // --- Dynamic-character exclusion check ---
  // Rebuild with identical static geometry PLUS dynamic character boxes directly
  // between probe (11, 8, 8) and the sunlit floor. Triangles and probe
  // irradiance MUST be completely unchanged!
  SceneInstance dyn_scene;
  buildProbeTestScene(dyn_scene, floor_albedo, true);
  pass.syncSceneGeometry(&dyn_scene);
  expect_true("dynamic character excluded: triangle count unchanged",
              pass.uploadedTriangleCount() == static_tri_count);

  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, cam_pos, 0.25f);
    pass.recordLightInjection(cmd, sun_only, true);
    pass.recordProbeUpdate(cmd, sun_only);
    ctx.endImmediateCommands(cmd);
  }

  eastl::vector<glm::vec4> probes_with_dyn;
  expect_true("readback cascade 0 with dynamic character",
              pass.readbackProbeVolume(0, probes_with_dyn));
  const glm::vec4 lit_dyn = probes_with_dyn[pidx(11, 8, 8)];
  expect_near("dynamic character does not change probe irradiance.r",
              lit_dyn.r, lit_f0.r, 1e-3f);
  expect_near("dynamic character does not change probe irradiance.g",
              lit_dyn.g, lit_f0.g, 1e-3f);
  expect_near("dynamic character does not change probe irradiance.b",
              lit_dyn.b, lit_f0.b, 1e-3f);

  // --- Procedural sky miss check (sky-only, sun disabled) ---
  SdfgiLightInjectInputs sky_only{};
  sky_only.sun_enabled = false;
  sky_only.sun_direction = glm::vec3(0.0f, 0.0f, 1.0f);
  sky_only.sky_enabled = true;
  const EnvironmentComponent env =
      defaultWorldEnvironment("Resources/Textures/lut_world_01.png");
  sky_only.sky_top = env.sky_top;
  sky_only.sky_horizon = env.sky_horizon;
  sky_only.sky_curve = env.sky_curve;
  sky_only.sky_energy = env.sky_energy;
  sky_only.sun_angle_max = env.sun_angle_max;
  sky_only.sun_curve = env.sun_curve;
  sky_only.background_energy = env.background_energy;

  pass.invalidateScene();
  pass.syncSceneGeometry(&static_scene);
  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, cam_pos, 0.25f);
    pass.recordLightInjection(cmd, sky_only, true);
    pass.recordProbeUpdate(cmd, sky_only);
    ctx.endImmediateCommands(cmd);
  }

  eastl::vector<glm::vec4> probes_sky;
  expect_true("readback cascade 0 sky-only probes",
              pass.readbackProbeVolume(0, probes_sky));
  check_all_finite(probes_sky, "sky-only probes finite");
  const glm::vec4 open_sky = probes_sky[pidx(11, 8, 12)];  // high open air z=+4.5
  expect_true("open-air probe rays that miss SDF sample procedural sky",
              open_sky.r > 0.15f && open_sky.g > 0.2f && open_sky.b > 0.3f);
  expect_true("open-air probe sky stays normalized without 5x sky_energy wash",
              open_sky.r < 1.2f && open_sky.g < 1.8f && open_sky.b < 2.5f);

  // --- Negative directional light check (Fix 2: signed probe irradiance) ---
  // A negative directional light darkens sunlit surfaces in Step 2 and MUST
  // produce negative probe irradiance on probes seeing those faces (no clamp
  // to >= 0 in sdfgi_cascade_probes.slang).
  SceneInstance neg_light_scene;
  {
    const glm::quat id_rot(1.0f, 0.0f, 0.0f, 0.0f);
    EntityId sun_ent = neg_light_scene.createEntity("NegProbeSun",
                                                    glm::vec3(0.0f), id_rot,
                                                    glm::vec3(1.0f));
    LightComponent neg_lc{};
    neg_lc.enabled = true;
    neg_lc.type = LightType::directional;
    neg_lc.contribution = LightContribution::illuminateAndShadows;
    neg_lc.color = glm::vec3(1.0f, 1.0f, 1.0f);
    neg_lc.intensity = kPi;
    neg_lc.negative = true;
    neg_light_scene.setLight(sun_ent, neg_lc);
    neg_light_scene.ensureWorldMatrices();
  }
  const SdfgiLightInjectInputs neg_sun_only =
      buildSdfgiLightInjectInputs(&neg_light_scene, &env, false);
  expect_true("negative probe test inputs keep signed sun_color",
              neg_sun_only.sun_enabled && neg_sun_only.sun_color.r < -3.0f);

  pass.invalidateScene();
  pass.syncSceneGeometry(&static_scene);
  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, cam_pos, 0.25f);
    pass.recordLightInjection(cmd, neg_sun_only, true);
    pass.recordProbeUpdate(cmd, neg_sun_only);
    ctx.endImmediateCommands(cmd);
  }

  eastl::vector<glm::vec4> probes_neg_f0;
  expect_true("readback cascade 0 negative-light frame 0 probes",
              pass.readbackProbeVolume(0, probes_neg_f0));
  check_all_finite(probes_neg_f0, "negative-light frame 0 probes finite");
  const glm::vec4 neg_lit_f0 = probes_neg_f0[pidx(11, 8, 8)];
  const glm::vec4 neg_occ_f0 = probes_neg_f0[pidx(6, 8, 8)];
  expect_true("negative directional light produces negative probe irradiance",
              neg_lit_f0.r < -0.4f && neg_lit_f0.g < -0.2f &&
                  neg_lit_f0.b < -0.1f);
  expect_near("negative probe irradiance mirrors positive frame-0 magnitude.r",
              neg_lit_f0.r, -lit_f0.r, 0.05f);
  expect_near("negative probe irradiance mirrors positive frame-0 magnitude.g",
              neg_lit_f0.g, -lit_f0.g, 0.05f);
  expect_near("occluded probe stays near zero under negative light",
              neg_occ_f0.r, 0.0f, 0.05f);

  // Second stationary frame: temporal accumulation + bounce must stay signed.
  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordProbeUpdate(cmd, neg_sun_only);
    ctx.endImmediateCommands(cmd);
  }
  eastl::vector<glm::vec4> probes_neg_f1;
  expect_true("readback cascade 0 negative-light frame 1 probes",
              pass.readbackProbeVolume(0, probes_neg_f1));
  check_all_finite(probes_neg_f1, "negative-light frame 1 probes finite");
  const glm::vec4 neg_lit_f1 = probes_neg_f1[pidx(11, 8, 8)];
  expect_true("negative probe irradiance remains negative after temporal blend",
              neg_lit_f1.r < -0.4f && neg_lit_f1.g < -0.2f &&
                  neg_lit_f1.b < -0.1f);

  std::fprintf(
      stdout,
      "GPU SDFGI Step 3 probes verified: lit_f0=(%.3f,%.3f,%.3f | w=%.3f) "
      "occ_f0=(%.3f,%.3f,%.3f) lit_f1=(%.3f | w=%.3f) lit_f5=(%.3f | w=%.3f) "
      "recenter_w=%.3f c3_w=%.3f dyn_lit=%.3f sky_open=(%.3f,%.3f,%.3f) "
      "neg_f0=(%.3f,%.3f,%.3f) neg_f1=%.3f\n",
      static_cast<double>(lit_f0.r), static_cast<double>(lit_f0.g),
      static_cast<double>(lit_f0.b), static_cast<double>(lit_f0.a),
      static_cast<double>(occ_f0.r), static_cast<double>(occ_f0.g),
      static_cast<double>(occ_f0.b), static_cast<double>(lit_f1.r),
      static_cast<double>(lit_f1.a), static_cast<double>(lit_f5.r),
      static_cast<double>(lit_f5.a), static_cast<double>(lit_recenter.a),
      static_cast<double>(c3_after[pidx(8, 8, 8)].a),
      static_cast<double>(lit_dyn.r), static_cast<double>(open_sky.r),
      static_cast<double>(open_sky.g), static_cast<double>(open_sky.b),
      static_cast<double>(neg_lit_f0.r), static_cast<double>(neg_lit_f0.g),
      static_cast<double>(neg_lit_f0.b), static_cast<double>(neg_lit_f1.r));

  pass.shutdown();
  allocator.shutdown();
  ctx.bindSync(nullptr);
  sync.shutdown();
  ctx.shutdown();
}

void testGpuStaticMeshMoveAndTriangleRingSync(Blunder::SlangCompiler& compiler) {
  using namespace Blunder;

  VulkanContext ctx;
  VulkanContextCreateInfo ctx_info{};
  ctx_info.window_system = nullptr;
  ctx_info.enable_validation = false;
  ctx_info.slang_build_tag = compiler.buildTag();
  ctx.initialize(ctx_info);

  VulkanSync sync;
  sync.initialize(&ctx, VulkanSync::k_max_frames_in_flight);
  ctx.bindSync(&sync);

  VulkanAllocator allocator;
  allocator.initialize(&ctx);

  SdfgiCascadePass pass;
  pass.initialize(&ctx, &allocator, &compiler);

  expect_true("triangle ring size matches k_max_frames_in_flight",
              pass.triangleBufferRingSize() ==
                  VulkanSync::k_max_frames_in_flight);

  const glm::quat id_rot(1.0f, 0.0f, 0.0f, 0.0f);
  const glm::vec3 one(1.0f);
  const glm::vec3 cam_pos(0.0f, 0.0f, 0.0f);

  auto voxel_at = [](const eastl::vector<glm::vec4>& vox, uint32_t x,
                     uint32_t y, uint32_t z) -> glm::vec4 {
    return vox[x + y * k_sdfgi_cascade_resolution +
               z * k_sdfgi_cascade_resolution * k_sdfgi_cascade_resolution];
  };

  // --- Part 1: Moving static opaque mesh via setTransform gathers & rebuilds;
  //             moving dynamic/skinned characters skips gather AND upload ---
  SceneInstance scene;
  const glm::vec3 static_albedo(0.8f, 0.25f, 0.15f);
  EntityId static_ent = k_invalid_entity_id;
  EntityId dyn_ent = k_invalid_entity_id;
  EntityId skinned_ent = k_invalid_entity_id;
  {
    auto mat = makeMaterial("assets/Materials/mover_stone.mat",
                            glm::vec4(static_albedo, 1.0f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/mover_block.mesh.yaml", 1.0f, mat);
    static_ent = scene.createEntity("StaticMover", glm::vec3(0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(static_ent, mr);
  }
  {
    auto mat = makeMaterial("assets/Materials/mover_cct.mat",
                            glm::vec4(0.2f, 0.8f, 0.2f, 1.0f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/mover_char.mesh.yaml", 1.0f, mat);
    dyn_ent =
        scene.createEntity("DynamicMover", glm::vec3(-4.0f, 0.0f, 0.0f), id_rot,
                           one);
    scene.setCharacterController(dyn_ent, CharacterControllerComponent{});
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(dyn_ent, mr);
  }
  {
    auto mat = makeMaterial("assets/Materials/mover_skinned.mat",
                            glm::vec4(0.2f, 0.2f, 0.8f, 1.0f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/mover_skinned.mesh.yaml", 1.0f,
                                mat, true);
    skinned_ent = scene.createEntity(
        "SkinnedMover", glm::vec3(0.0f, -4.0f, 0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(skinned_ent, mr);
  }
  scene.ensureWorldMatrices();
  (void)scene.consumeChangedMeshWorldIds();

  pass.syncSceneGeometry(&scene);
  const uint64_t scene_gen_0 = scene.sceneGeneration();
  const uint64_t mesh_world_gen_0 = scene.meshWorldGeneration();
  const uint64_t uploads_0 = pass.triangleUploadCount();
  const uint64_t gathers_0 = pass.sceneGatherCount();
  expect_true("initial static mover uploaded 12 tris",
              pass.uploadedTriangleCount() == 12u);
  expect_true("initial sync performed 1 gather", gathers_0 == 1u);

  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, cam_pos, 0.25f);
    ctx.endImmediateCommands(cmd);
  }
  eastl::vector<glm::vec4> vox_before;
  expect_true("readback cascade 0 before move",
              pass.readbackCascadeVolume(0, vox_before));
  expect_near("before move: origin voxel inside static cube (-0.875)",
              voxel_at(vox_before, 32, 32, 32).a, -0.875f, 0.05f);
  expect_near("before move: +4m voxel outside static cube (+3.125)",
              voxel_at(vox_before, 48, 32, 32).a, 3.125f, 0.08f);

  // Move dynamic character via setTransform and simulate syncSceneToRender
  // consuming changed IDs BEFORE SDFGI runs.
  scene.setTransform(dyn_ent, glm::vec3(4.0f, 0.0f, 0.0f), id_rot, one);
  expect_true("dynamic move keeps sceneGeneration unchanged",
              scene.sceneGeneration() == scene_gen_0);
  const uint64_t mesh_world_gen_dyn = scene.meshWorldGeneration();
  expect_true("dynamic move bumps meshWorldGeneration",
              mesh_world_gen_dyn > mesh_world_gen_0);
  const auto dyn_consumed = scene.consumeChangedMeshWorldIds();
  expect_true("consumeChangedMeshWorldIds still returns moved dynamic mesh",
              dyn_consumed.size() == 1u && dyn_consumed[0] == dyn_ent);
  expect_true("consumeChangedMeshWorldIds does not reset meshWorldGeneration",
              scene.meshWorldGeneration() == mesh_world_gen_dyn);

  pass.syncSceneGeometry(&scene);
  expect_true("dynamic move does NOT gather static triangles",
              pass.sceneGatherCount() == gathers_0);
  expect_true("dynamic move skips triangle upload",
              pass.triangleUploadCount() == uploads_0);

  // Move skinned character via setTransform after consumeChangedMeshWorldIds.
  scene.setTransform(skinned_ent, glm::vec3(0.0f, 4.0f, 0.0f), id_rot, one);
  (void)scene.consumeChangedMeshWorldIds();
  pass.syncSceneGeometry(&scene);
  expect_true("skinned move does NOT gather static triangles",
              pass.sceneGatherCount() == gathers_0);
  expect_true("skinned move skips triangle upload",
              pass.triangleUploadCount() == uploads_0);

  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, cam_pos, 0.25f);
    ctx.endImmediateCommands(cmd);
  }
  eastl::vector<glm::vec4> vox_after_dyn;
  expect_true("readback cascade 0 after dynamic move",
              pass.readbackCascadeVolume(0, vox_after_dyn));
  expect_near("after dynamic move: +4m voxel still outside (+3.125)",
              voxel_at(vox_after_dyn, 48, 32, 32).a, 3.125f, 0.08f);

  // Now move the static opaque cube via setTransform (sceneGeneration still
  // unchanged!) and drain consumeChangedMeshWorldIds before SDFGI.
  scene.setTransform(static_ent, glm::vec3(4.0f, 0.0f, 0.0f), id_rot, one);
  expect_true("static move keeps sceneGeneration unchanged",
              scene.sceneGeneration() == scene_gen_0);
  const uint64_t mesh_world_gen_static = scene.meshWorldGeneration();
  expect_true("static move bumps meshWorldGeneration",
              mesh_world_gen_static > mesh_world_gen_dyn);
  const auto static_consumed = scene.consumeChangedMeshWorldIds();
  expect_true("consumeChangedMeshWorldIds returns moved static mesh",
              static_consumed.size() == 1u && static_consumed[0] == static_ent);

  pass.syncSceneGeometry(&scene);
  expect_true("static included move gathers static triangles",
              pass.sceneGatherCount() == gathers_0 + 1u);
  expect_true("static move re-uploads triangles",
              pass.triangleUploadCount() == uploads_0 + 1u);
  {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, cam_pos, 0.25f);
    ctx.endImmediateCommands(cmd);
  }
  eastl::vector<glm::vec4> vox_after_static;
  expect_true("readback cascade 0 after static move",
              pass.readbackCascadeVolume(0, vox_after_static));
  const glm::vec4 moved_in = voxel_at(vox_after_static, 48, 32, 32);
  const glm::vec4 moved_old = voxel_at(vox_after_static, 32, 32, 32);
  expect_near("after static move: +4m voxel now inside cube (-0.875)",
              moved_in.a, -0.875f, 0.05f);
  expect_near("after static move: origin voxel now outside (+2.875)",
              moved_old.a, 2.875f, 0.08f);

  // Exceeding the change log cap (> 8192 moves without sync) causes
  // collectMeshWorldChangesSince to return false, so syncSceneGeometry falls
  // back to gathering, while the byte-identical skip still avoids upload.
  const uint64_t gathers_before_trim = pass.sceneGatherCount();
  const uint64_t uploads_before_trim = pass.triangleUploadCount();
  for (int i = 0; i < 8300; ++i) {
    const float x = (i & 1) ? 4.5f : -4.5f;
    scene.setTransform(dyn_ent, glm::vec3(x, 0.0f, 0.0f), id_rot, one);
  }
  (void)scene.consumeChangedMeshWorldIds();
  pass.syncSceneGeometry(&scene);
  expect_true("trimmed change log falls back to gather",
              pass.sceneGatherCount() == gathers_before_trim + 1u);
  expect_true("trimmed change log skips upload when static tris byte-identical",
              pass.triangleUploadCount() == uploads_before_trim);

  // --- Part 2: Fitting triangle uploads while compute dispatch is in flight ---
  auto build_box_tris = [&](glm::vec3 center, glm::vec3 albedo) {
    SceneInstance tmp;
    auto mat = makeMaterial("assets/Materials/ring_box.mat",
                            glm::vec4(albedo, 1.0f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/ring_box.mesh.yaml", 1.0f, mat);
    EntityId e = tmp.createEntity("RingBox", center, id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    tmp.setMeshRenderer(e, mr);
    tmp.ensureWorldMatrices();
    eastl::vector<SdfgiTriangleGpu> tris;
    gatherSdfgiStaticOpaqueTriangles(tmp, tris);
    return tris;
  };

  const eastl::vector<SdfgiTriangleGpu> tris_a =
      build_box_tris(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.9f, 0.2f, 0.1f));
  const eastl::vector<SdfgiTriangleGpu> tris_b =
      build_box_tris(glm::vec3(4.0f, 0.0f, 0.0f), glm::vec3(0.1f, 0.2f, 0.9f));
  const eastl::vector<SdfgiTriangleGpu> tris_c =
      build_box_tris(glm::vec3(-4.0f, 0.0f, 0.0f), glm::vec3(0.2f, 0.9f, 0.2f));
  expect_true("ring test boxes each have 12 tris",
              tris_a.size() == 12u && tris_b.size() == 12u &&
                  tris_c.size() == 12u);

  pass.setTrianglesForTesting(tris_a);
  const uint32_t ring_cap = pass.triangleBufferCapacity();
  const uint32_t slot_a = pass.activeTriangleBufferSlot();

  // Submit dispatch reading slot_a WITHOUT waiting, then immediately upload
  // tris_b (same size <= ring_cap). Ring must advance to another slot so cmd0
  // still reads tris_a cleanly!
  VkCommandBuffer cmd0 = ctx.beginImmediateCommands();
  pass.recordCascadeUpdate(cmd0, cam_pos, 0.25f);
  const uint64_t t0 = ctx.submitImmediateCommandsNoWait(cmd0);

  pass.setTrianglesForTesting(tris_b);
  const uint32_t slot_b = pass.activeTriangleBufferSlot();
  expect_true("fitting upload 2 keeps triangle capacity unchanged",
              pass.triangleBufferCapacity() == ring_cap);
  expect_true("fitting upload 2 rotates to a distinct ring slot",
              slot_b != slot_a);

  expect_true("wait cmd0 timeline", sync.waitValue(t0, UINT64_MAX) == VK_SUCCESS);
  ctx.freeImmediateCommandBuffer(cmd0);

  eastl::vector<glm::vec4> vox_a;
  expect_true("readback cascade 0 from in-flight cmd0 (tris_a)",
              pass.readbackCascadeVolume(0, vox_a));
  expect_near("cmd0 saw tris_a inside origin (-0.875)",
              voxel_at(vox_a, 32, 32, 32).a, -0.875f, 0.05f);
  expect_near("cmd0 saw tris_a albedo.r (0.9)", voxel_at(vox_a, 32, 32, 32).r,
              0.9f, 0.03f);
  expect_near("cmd0 saw +4m outside tris_a (+3.125)",
              voxel_at(vox_a, 48, 32, 32).a, 3.125f, 0.08f);

  // Now submit cmd1 reading slot_b (tris_b) WITHOUT waiting, then immediately
  // upload tris_c wrapping back to slot_a (which cmd0 already finished!).
  VkCommandBuffer cmd1 = ctx.beginImmediateCommands();
  pass.recordCascadeUpdate(cmd1, cam_pos, 0.25f);
  const uint64_t t1 = ctx.submitImmediateCommandsNoWait(cmd1);

  pass.setTrianglesForTesting(tris_c);
  expect_true("fitting upload 3 keeps triangle capacity unchanged",
              pass.triangleBufferCapacity() == ring_cap);
  expect_true("fitting upload 3 wraps back to completed slot_a",
              pass.activeTriangleBufferSlot() == slot_a);

  expect_true("wait cmd1 timeline", sync.waitValue(t1, UINT64_MAX) == VK_SUCCESS);
  ctx.freeImmediateCommandBuffer(cmd1);

  eastl::vector<glm::vec4> vox_b;
  expect_true("readback cascade 0 from in-flight cmd1 (tris_b)",
              pass.readbackCascadeVolume(0, vox_b));
  expect_near("cmd1 saw tris_b inside +4m (-0.875)",
              voxel_at(vox_b, 48, 32, 32).a, -0.875f, 0.05f);
  expect_near("cmd1 saw tris_b albedo.b (0.9)", voxel_at(vox_b, 48, 32, 32).b,
              0.9f, 0.03f);
  expect_true("cmd1 saw -4m outside tris_b (> 5.0)",
              voxel_at(vox_b, 15, 32, 32).a > 5.0f);

  // Finally dispatch cmd2 for tris_c and verify it landed cleanly in slot_a.
  {
    VkCommandBuffer cmd2 = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd2, cam_pos, 0.25f);
    ctx.endImmediateCommands(cmd2);
  }
  eastl::vector<glm::vec4> vox_c;
  expect_true("readback cascade 0 from cmd2 (tris_c)",
              pass.readbackCascadeVolume(0, vox_c));
  expect_near("cmd2 saw tris_c inside -4m (-0.875)",
              voxel_at(vox_c, 15, 32, 32).a, -0.875f, 0.05f);
  expect_near("cmd2 saw tris_c albedo.g (0.9)", voxel_at(vox_c, 15, 32, 32).g,
              0.9f, 0.03f);
  expect_true("cmd2 saw +4m outside tris_c (> 5.0)",
              voxel_at(vox_c, 48, 32, 32).a > 5.0f);

  std::fprintf(
      stdout,
      "GPU SDFGI static-move & triangle-ring verified: moved_in=%.3f "
      "moved_old=%.3f ring_slots=%u->%u cap=%u a_in=%.3f b_in=%.3f c_in=%.3f\n",
      static_cast<double>(moved_in.a), static_cast<double>(moved_old.a), slot_a,
      slot_b, ring_cap, static_cast<double>(voxel_at(vox_a, 32, 32, 32).a),
      static_cast<double>(voxel_at(vox_b, 48, 32, 32).a),
      static_cast<double>(voxel_at(vox_c, 15, 32, 32).a));

  pass.shutdown();
  allocator.shutdown();
  ctx.bindSync(nullptr);
  sync.shutdown();
  ctx.shutdown();
}

void testProbeTrilinearSamplingCpu() {
  using namespace Blunder;
  const SdfgiCascadeSet set = computeSdfgiCascades(glm::vec3(0.0f), 0.25f);
  eastl::array<eastl::vector<glm::vec4>, k_sdfgi_cascade_count> vols;
  const glm::vec4* ptrs[k_sdfgi_cascade_count]{};
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    vols[c].assign(k_sdfgi_probe_count, glm::vec4(0.0f));
    ptrs[c] = vols[c].data();
  }
  auto pidx = [](uint32_t x, uint32_t y, uint32_t z) -> size_t {
    return static_cast<size_t>(x) +
           static_cast<size_t>(y) * k_sdfgi_probe_resolution +
           static_cast<size_t>(z) * k_sdfgi_probe_resolution *
               k_sdfgi_probe_resolution;
  };

  // Fill cascade 0 around (8,8,8)..(9,9,9) with known values and valid weights.
  vols[0][pidx(8, 8, 8)] = glm::vec4(1.0f, 0.0f, 0.0f, 0.5f);
  vols[0][pidx(9, 8, 8)] = glm::vec4(3.0f, 0.0f, 0.0f, 0.5f);
  vols[0][pidx(8, 9, 8)] = glm::vec4(1.0f, 2.0f, 0.0f, 0.5f);
  vols[0][pidx(9, 9, 8)] = glm::vec4(3.0f, 2.0f, 0.0f, 0.5f);
  vols[0][pidx(8, 8, 9)] = glm::vec4(1.0f, 0.0f, 4.0f, 0.5f);
  vols[0][pidx(9, 8, 9)] = glm::vec4(3.0f, 0.0f, 4.0f, 0.5f);
  vols[0][pidx(8, 9, 9)] = glm::vec4(1.0f, 2.0f, 4.0f, 0.5f);
  vols[0][pidx(9, 9, 9)] = glm::vec4(3.0f, 2.0f, 4.0f, 0.5f);

  // Exact probe center (8,8,8) at world (+0.5, +0.5, +0.5).
  const glm::vec3 p_exact =
      sdfgiSampleProbesTrilinearCpu(set, ptrs, glm::vec3(0.5f, 0.5f, 0.5f));
  expect_near("trilinear exact probe r", p_exact.r, 1.0f, 1e-4f);
  expect_near("trilinear exact probe g", p_exact.g, 0.0f, 1e-4f);
  expect_near("trilinear exact probe b", p_exact.b, 0.0f, 1e-4f);

  // Fractional point (f = (0.25, 0.5, 0.75)) -> world (0.75, 1.0, 1.25):
  // linear in each channel -> (1 + 2*0.25, 2*0.5, 4*0.75) = (1.5, 1.0, 3.0).
  const glm::vec3 p_frac =
      sdfgiSampleProbesTrilinearCpu(set, ptrs, glm::vec3(0.75f, 1.0f, 1.25f));
  expect_near("trilinear fractional r", p_frac.r, 1.5f, 1e-4f);
  expect_near("trilinear fractional g", p_frac.g, 1.0f, 1e-4f);
  expect_near("trilinear fractional b", p_frac.b, 3.0f, 1e-4f);

  // Deferred Lambertian diffuse contribution is albedo * E / PI (Fix 3).
  const glm::vec3 test_albedo(0.9f, 0.5f, 0.25f);
  const glm::vec3 p_diffuse = sdfgiEvaluateDeferredProbeDiffuseCpu(
      set, ptrs, glm::vec3(0.75f, 1.0f, 1.25f), test_albedo);
  expect_near("deferred probe diffuse r == albedo.r * E.r / PI", p_diffuse.r,
              test_albedo.r * 1.5f / k_sdfgi_probe_lambert_pi, 1e-4f);
  expect_near("deferred probe diffuse g == albedo.g * E.g / PI", p_diffuse.g,
              test_albedo.g * 1.0f / k_sdfgi_probe_lambert_pi, 1e-4f);
  expect_near("deferred probe diffuse b == albedo.b * E.b / PI", p_diffuse.b,
              test_albedo.b * 3.0f / k_sdfgi_probe_lambert_pi, 1e-4f);

  // History weight near 0 ignored and remaining valid weights renormalized:
  // set 4 corners with x=9 to invalid (w=0) and 4 corners with x=8 to uniform (2, 1, 0.5).
  for (uint32_t dz = 0; dz < 2; ++dz) {
    for (uint32_t dy = 0; dy < 2; ++dy) {
      vols[0][pidx(8, 8 + dy, 8 + dz)] = glm::vec4(2.0f, 1.0f, 0.5f, 0.1f);
      vols[0][pidx(9, 8 + dy, 8 + dz)] = glm::vec4(99.0f, 99.0f, 99.0f, 0.0f);
    }
  }
  const glm::vec3 p_renorm =
      sdfgiSampleProbesTrilinearCpu(set, ptrs, glm::vec3(1.0f, 1.0f, 1.0f));
  expect_near("trilinear renormalizes ignoring w==0 r", p_renorm.r, 2.0f, 1e-4f);
  expect_near("trilinear renormalizes ignoring w==0 g", p_renorm.g, 1.0f, 1e-4f);
  expect_near("trilinear renormalizes ignoring w==0 b", p_renorm.b, 0.5f, 1e-4f);

  // All 8 corners weight==0 returns (0,0,0).
  const glm::vec3 p_empty =
      sdfgiSampleProbesTrilinearCpu(set, ptrs, glm::vec3(-4.0f, -4.0f, -4.0f));
  expect_near("trilinear all-zero-weight returns 0",
              p_empty.r + p_empty.g + p_empty.b, 0.0f, 1e-5f);

  // Cascade selection picks cascade 1 at x=+11m (outside cascade 0 [-8,8]).
  vols[1].assign(k_sdfgi_probe_count, glm::vec4(0.25f, 0.75f, 0.5f, 0.4f));
  const glm::vec3 p_c1 =
      sdfgiSampleProbesTrilinearCpu(set, ptrs, glm::vec3(11.0f, 0.0f, 0.0f));
  expect_near("trilinear selects cascade 1 r", p_c1.r, 0.25f, 1e-4f);
  expect_near("trilinear selects cascade 1 g", p_c1.g, 0.75f, 1e-4f);

  // Outside all cascades clamps to coarsest cascade 3 edge.
  vols[3].assign(k_sdfgi_probe_count, glm::vec4(0.1f, 0.2f, 0.9f, 0.8f));
  const glm::vec3 p_far =
      sdfgiSampleProbesTrilinearCpu(set, ptrs, glm::vec3(500.0f, 0.0f, 0.0f));
  expect_near("trilinear outside all cascades clamps to cascade 3 b", p_far.b,
              0.9f, 1e-4f);
}

void testCascadeScrollPlanCpu() {
  using namespace Blunder;

  // Mathematical floor division by 4 (including negative deltas).
  expect_true("floorDiv4(0) == 0", sdfgiFloorDiv4(0) == 0);
  expect_true("floorDiv4(3) == 0", sdfgiFloorDiv4(3) == 0);
  expect_true("floorDiv4(4) == 1", sdfgiFloorDiv4(4) == 1);
  expect_true("floorDiv4(5) == 1", sdfgiFloorDiv4(5) == 1);
  expect_true("floorDiv4(-1) == -1", sdfgiFloorDiv4(-1) == -1);
  expect_true("floorDiv4(-3) == -1", sdfgiFloorDiv4(-3) == -1);
  expect_true("floorDiv4(-4) == -1", sdfgiFloorDiv4(-4) == -1);
  expect_true("floorDiv4(-5) == -2", sdfgiFloorDiv4(-5) == -2);

  const SdfgiCascadeLevel base =
      computeSdfgiCascadeLevel(glm::vec3(0.0f), 0.25f, 0u);

  // Uninitialized or dirty -> full rebuild.
  {
    const SdfgiCascadeScrollPlan p =
        computeSdfgiCascadeScrollPlan(base, base, false, false);
    expect_true("uninitialized requires full rebuild",
                p.full_rebuild && !p.can_scroll);
  }
  {
    const SdfgiCascadeScrollPlan p =
        computeSdfgiCascadeScrollPlan(base, base, true, true);
    expect_true("dirty requires full rebuild", p.full_rebuild && !p.can_scroll);
  }

  // Zero movement -> no rebuild and no scroll.
  {
    const SdfgiCascadeScrollPlan p =
        computeSdfgiCascadeScrollPlan(base, base, true, false);
    expect_true("stationary does neither rebuild nor scroll",
                !p.full_rebuild && !p.can_scroll);
  }

  // +4 cells X -> scrolls both voxels (+4) and probes (+1).
  {
    const SdfgiCascadeLevel moved =
        computeSdfgiCascadeLevel(glm::vec3(1.0f, 0.0f, 0.0f), 0.25f, 0u);
    const SdfgiCascadeScrollPlan p =
        computeSdfgiCascadeScrollPlan(base, moved, true, false);
    expect_true("+4 cells X scrolls", p.can_scroll && !p.full_rebuild);
    expect_true("+4 cells X voxel_delta == (4,0,0)",
                p.voxel_delta == glm::ivec3(4, 0, 0));
    expect_true("+4 cells X voxel src/dst/extent",
                p.voxel_src_offset == glm::ivec3(4, 0, 0) &&
                    p.voxel_dst_offset == glm::ivec3(0, 0, 0) &&
                    p.voxel_copy_extent == glm::ivec3(60, 64, 64));
    expect_true("+4 cells X probes scroll by +1",
                p.probes_can_scroll && p.probe_delta == glm::ivec3(1, 0, 0) &&
                    p.probe_src_offset == glm::ivec3(1, 0, 0) &&
                    p.probe_dst_offset == glm::ivec3(0, 0, 0) &&
                    p.probe_copy_extent == glm::ivec3(15, 16, 16));
    expect_true("+4 cells X produces 1 exposed slab with margin-padded JFA box",
                p.slab_count == 1u &&
                    p.slabs[0].exposed.min_coord == glm::ivec3(60, 0, 0) &&
                    p.slabs[0].exposed.max_coord == glm::ivec3(64, 64, 64) &&
                    p.slabs[0].jfa.min_coord ==
                        glm::ivec3(60 - k_sdfgi_scroll_slab_margin_cells, 0, 0) &&
                    p.slabs[0].jfa.max_coord == glm::ivec3(64, 64, 64));
  }

  // Non-multiple-of-4 delta (-2, +3, 0) -> voxels scroll, probes invalidate.
  {
    const SdfgiCascadeLevel moved =
        computeSdfgiCascadeLevel(glm::vec3(-0.5f, 0.75f, 0.0f), 0.25f, 0u);
    const SdfgiCascadeScrollPlan p =
        computeSdfgiCascadeScrollPlan(base, moved, true, false);
    expect_true("(-2,+3,0) cells scrolls voxels", p.can_scroll && !p.full_rebuild);
    expect_true("(-2,+3,0) voxel_delta exact",
                p.voxel_delta == glm::ivec3(-2, 3, 0));
    expect_true("(-2,+3,0) voxel dst/extent exact",
                p.voxel_src_offset == glm::ivec3(0, 3, 0) &&
                    p.voxel_dst_offset == glm::ivec3(2, 0, 0) &&
                    p.voxel_copy_extent == glm::ivec3(62, 61, 64));
    expect_true("(-2,+3,0) probes invalidate (not mult of 4)",
                !p.probes_can_scroll && p.probe_delta == glm::ivec3(-1, 0, 0));
    const uint32_t overlap_v =
        static_cast<uint32_t>(p.voxel_copy_extent.x) *
        static_cast<uint32_t>(p.voxel_copy_extent.y) *
        static_cast<uint32_t>(p.voxel_copy_extent.z);
    expect_true("(-2,+3,0) produces 2 disjoint slabs covering non-overlap",
                p.slab_count == 2u &&
                    overlap_v + p.slabs[0].exposed.voxelCount() +
                            p.slabs[1].exposed.voxelCount() ==
                        k_sdfgi_cascade_voxel_count);
  }

  // Multi-axis multiple-of-4 delta (-4, +8, -12) -> probes scroll by (-1, +2, -3).
  {
    const SdfgiCascadeLevel moved =
        computeSdfgiCascadeLevel(glm::vec3(-1.0f, 2.0f, -3.0f), 0.25f, 0u);
    const SdfgiCascadeScrollPlan p =
        computeSdfgiCascadeScrollPlan(base, moved, true, false);
    expect_true("(-4,+8,-12) scrolls voxels and probes",
                p.can_scroll && p.probes_can_scroll &&
                    p.probe_delta == glm::ivec3(-1, 2, -3) &&
                    p.probe_src_offset == glm::ivec3(0, 2, 0) &&
                    p.probe_dst_offset == glm::ivec3(1, 0, 3) &&
                    p.probe_copy_extent == glm::ivec3(15, 14, 13));
    const uint32_t overlap_v =
        static_cast<uint32_t>(p.voxel_copy_extent.x) *
        static_cast<uint32_t>(p.voxel_copy_extent.y) *
        static_cast<uint32_t>(p.voxel_copy_extent.z);
    expect_true("(-4,+8,-12) produces 3 disjoint slabs covering non-overlap",
                p.slab_count == 3u &&
                    overlap_v + p.slabs[0].exposed.voxelCount() +
                            p.slabs[1].exposed.voxelCount() +
                            p.slabs[2].exposed.voxelCount() ==
                        k_sdfgi_cascade_voxel_count);
  }

  // Jump >= cascade extent (16m = 64 cells) -> full rebuild & reset.
  {
    const SdfgiCascadeLevel jumped =
        computeSdfgiCascadeLevel(glm::vec3(16.0f, 0.0f, 0.0f), 0.25f, 0u);
    const SdfgiCascadeScrollPlan p =
        computeSdfgiCascadeScrollPlan(base, jumped, true, false);
    expect_true("jump == extent triggers full rebuild",
                p.full_rebuild && !p.can_scroll && !p.probes_can_scroll);
  }
  {
    const SdfgiCascadeLevel jumped =
        computeSdfgiCascadeLevel(glm::vec3(0.0f, -25.0f, 0.0f), 0.25f, 0u);
    const SdfgiCascadeScrollPlan p =
        computeSdfgiCascadeScrollPlan(base, jumped, true, false);
    expect_true("jump > extent triggers full rebuild",
                p.full_rebuild && !p.can_scroll && !p.probes_can_scroll);
  }
}

void buildScrollTestScene(Blunder::SceneInstance& scene,
                          bool include_dynamic_character) {
  using namespace Blunder;
  const glm::quat id_rot(1.0f, 0.0f, 0.0f, 0.0f);
  const glm::vec3 one(1.0f);

  // 1. Static sunlit floor (warm red-orange): x in [1,6], y in [-5,5], z in [-2,0].
  {
    auto mat = makeMaterial("assets/Materials/scroll_floor.mat",
                            glm::vec4(0.8f, 0.4f, 0.2f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/scroll_floor.mesh.yaml",
                            glm::vec3(2.5f, 5.0f, 1.0f), mat);
    EntityId e = scene.createEntity("ScrollFloor", glm::vec3(3.5f, 0.0f, -1.0f),
                                    id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 2. Static vertical occluder wall: x in [-0.5,0.5], y in [-5,5], z in [-2,4].
  {
    auto mat = makeMaterial("assets/Materials/scroll_wall.mat",
                            glm::vec4(0.5f, 0.5f, 0.5f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/scroll_wall.mesh.yaml",
                            glm::vec3(0.5f, 5.0f, 3.0f), mat);
    EntityId e = scene.createEntity("ScrollWall", glm::vec3(0.0f, 0.0f, 1.0f),
                                    id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 3. Static green box OUTSIDE initial cascade 0 ([-8,8]) at x in [8,9],
  //    y in [-1,1], z in [-1,1]. Enters the newly exposed +X slab when camera
  //    scrolls by +1.0m (+4 cells)!
  {
    auto mat = makeMaterial("assets/Materials/scroll_green_slab.mat",
                            glm::vec4(0.15f, 0.85f, 0.25f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/scroll_green_slab.mesh.yaml",
                            glm::vec3(0.5f, 1.0f, 1.0f), mat);
    EntityId e = scene.createEntity("ScrollGreenNewSlabBox",
                                    glm::vec3(8.5f, 0.0f, 0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 4. Static blue box inside the -X slab that scrolls AWAY when camera moves
  //    +X: x in [-8,-7], y in [-1,1], z in [-1,1].
  {
    auto mat = makeMaterial("assets/Materials/scroll_blue_old.mat",
                            glm::vec4(0.1f, 0.2f, 0.9f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/scroll_blue_old.mesh.yaml",
                            glm::vec3(0.5f, 1.0f, 1.0f), mat);
    EntityId e = scene.createEntity("ScrollBlueOldSlabBox",
                                    glm::vec3(-7.5f, 0.0f, 0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 5. Static yellow box at the far jump destination x in [29,31], y in [-1,1],
  //    z in [-1,1] (for verifying full rebuild after jump >= cascade extent).
  {
    auto mat = makeMaterial("assets/Materials/scroll_yellow_jump.mat",
                            glm::vec4(0.9f, 0.85f, 0.1f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/scroll_yellow_jump.mesh.yaml",
                            glm::vec3(1.0f, 1.0f, 1.0f), mat);
    EntityId e = scene.createEntity("ScrollYellowJumpBox",
                                    glm::vec3(30.0f, 0.0f, 0.0f), id_rot, one);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(e, mr);
  }

  // 6. Optional dynamic characters placed inside both the newly exposed slab
  //    and above the sunlit floor -> MUST stay excluded from the SDF!
  if (include_dynamic_character) {
    auto mat = makeMaterial("assets/Materials/scroll_dyn_char.mat",
                            glm::vec4(0.95f, 0.1f, 0.95f, 1.0f));
    auto mesh = makeBoxMesh("assets/Meshes/scroll_dyn_char.mesh.yaml",
                            glm::vec3(0.5f, 0.5f, 0.5f), mat);
    EntityId slab_dyn = scene.createEntity(
        "ScrollDynamicInNewSlab", glm::vec3(8.5f, 3.0f, 0.5f), id_rot, one);
    scene.setCharacterController(slab_dyn, CharacterControllerComponent{});
    MeshRendererComponent mr1{};
    mr1.mesh = mesh;
    mr1.material = mat;
    scene.setMeshRenderer(slab_dyn, mr1);

    EntityId floor_dyn = scene.createEntity(
        "ScrollDynamicOverFloor", glm::vec3(3.5f, 0.5f, 2.0f), id_rot, one);
    scene.setCharacterController(floor_dyn, CharacterControllerComponent{});
    MeshRendererComponent mr2{};
    mr2.mesh = mesh;
    mr2.material = mat;
    scene.setMeshRenderer(floor_dyn, mr2);
  }

  scene.ensureWorldMatrices();
}

void testGpuCascadeScrolling(Blunder::SlangCompiler& compiler) {
  using namespace Blunder;

  VulkanContext ctx;
  VulkanContextCreateInfo ctx_info{};
  ctx_info.window_system = nullptr;
  ctx_info.enable_validation = false;
  ctx_info.slang_build_tag = compiler.buildTag();
  ctx.initialize(ctx_info);

  VulkanSync sync;
  sync.initialize(&ctx, VulkanSync::k_max_frames_in_flight);
  ctx.bindSync(&sync);

  VulkanAllocator allocator;
  allocator.initialize(&ctx);

  SdfgiCascadePass pass;
  pass.initialize(&ctx, &allocator, &compiler);

  // Verify dynamic character exclusion in the scroll test scene.
  SceneInstance static_scene;
  buildScrollTestScene(static_scene, false);
  pass.syncSceneGeometry(&static_scene);
  const uint32_t static_tris = pass.uploadedTriangleCount();
  expect_true("scroll scene has static triangles", static_tris > 0u);

  SceneInstance dyn_scene;
  buildScrollTestScene(dyn_scene, true);
  pass.syncSceneGeometry(&dyn_scene);
  expect_true("scroll scene excludes dynamic characters (tri count unchanged)",
              pass.uploadedTriangleCount() == static_tris);

  constexpr float kPi = 3.14159265f;
  SdfgiLightInjectInputs sun_only{};
  sun_only.sun_enabled = true;
  sun_only.sun_direction = glm::vec3(0.0f, 0.0f, 1.0f);
  sun_only.sun_color = glm::vec3(kPi, kPi, kPi);
  sun_only.sky_enabled = false;

  auto vidx = [](uint32_t x, uint32_t y, uint32_t z) -> size_t {
    return static_cast<size_t>(x) +
           static_cast<size_t>(y) * k_sdfgi_cascade_resolution +
           static_cast<size_t>(z) * k_sdfgi_cascade_resolution *
               k_sdfgi_cascade_resolution;
  };
  auto pidx = [](uint32_t x, uint32_t y, uint32_t z) -> size_t {
    return static_cast<size_t>(x) +
           static_cast<size_t>(y) * k_sdfgi_probe_resolution +
           static_cast<size_t>(z) * k_sdfgi_probe_resolution *
               k_sdfgi_probe_resolution;
  };
  auto world_to_voxel = [&](const SdfgiCascadeLevel& lvl,
                            const glm::vec3& wp) -> glm::ivec3 {
    return glm::ivec3(glm::floor((wp - lvl.origin) / lvl.cell_size));
  };
  auto world_to_probe = [&](const SdfgiCascadeLevel& lvl,
                            const glm::vec3& wp) -> glm::ivec3 {
    return glm::ivec3(
        glm::floor((wp - lvl.origin) / sdfgiProbeCellSize(lvl)));
  };

  auto step_frame = [&](const glm::vec3& cam) {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    pass.recordCascadeUpdate(cmd, cam, 0.25f);
    pass.recordLightInjection(cmd, sun_only);
    pass.recordProbeUpdate(cmd, sun_only);
    ctx.endImmediateCommands(cmd);
  };

  // --- Phase 1: Warm up 6 frames at cam = (0,0,0) so probe history builds up ---
  const glm::vec3 cam0(0.0f, 0.0f, 0.0f);
  for (int f = 0; f < 6; ++f) {
    step_frame(cam0);
  }
  const uint64_t rebuilds_initial = pass.cascadeFullRebuildCount(0);
  const uint64_t scrolls_initial = pass.cascadeScrollCount(0);
  const uint64_t rad_full_initial = pass.radianceFullInjectCount(0);
  const uint64_t rad_scroll_initial = pass.radianceScrollInjectCount(0);
  const uint64_t probe_resets_initial = pass.probeFullResetCount(0);
  const uint64_t probe_scrolls_initial = pass.probeScrollCount(0);

  const SdfgiCascadeLevel lvl0_before = pass.cascadeSet().levels[0];
  eastl::vector<glm::vec4> sdf_before, rad_before, probe_before;
  expect_true("scroll readback sdf before",
              pass.readbackCascadeVolume(0, sdf_before));
  expect_true("scroll readback rad before",
              pass.readbackRadianceVolume(0, rad_before));
  expect_true("scroll readback probe before",
              pass.readbackProbeVolume(0, probe_before));

  // World points inside overlap:
  const glm::vec3 wp_floor(3.625f, 0.125f, 0.125f);
  const glm::vec3 wp_wall(0.125f, 0.125f, 0.125f);
  const glm::vec3 wp_probe_lit(3.5f, 0.5f, 0.5f);
  const glm::vec3 wp_probe_occ(-1.5f, 0.5f, 0.5f);

  const glm::ivec3 vc_floor_0 = world_to_voxel(lvl0_before, wp_floor);
  const glm::ivec3 vc_wall_0 = world_to_voxel(lvl0_before, wp_wall);
  const glm::ivec3 pc_lit_0 = world_to_probe(lvl0_before, wp_probe_lit);
  const glm::ivec3 pc_occ_0 = world_to_probe(lvl0_before, wp_probe_occ);

  const glm::vec4 sdf_floor_0 =
      sdf_before[vidx(vc_floor_0.x, vc_floor_0.y, vc_floor_0.z)];
  const glm::vec4 sdf_wall_0 =
      sdf_before[vidx(vc_wall_0.x, vc_wall_0.y, vc_wall_0.z)];
  const glm::vec4 rad_floor_0 =
      rad_before[vidx(vc_floor_0.x, vc_floor_0.y, vc_floor_0.z)];
  const glm::vec4 probe_lit_0 =
      probe_before[pidx(pc_lit_0.x, pc_lit_0.y, pc_lit_0.z)];
  const glm::vec4 probe_occ_0 =
      probe_before[pidx(pc_occ_0.x, pc_occ_0.y, pc_occ_0.z)];
  // Texel in the -X slab that is about to scroll away (inside blue box at x=-7.375):
  const glm::vec4 sdf_blue_old = sdf_before[vidx(2, 32, 32)];
  expect_true("before scroll: blue old-slab box is inside solid (d < 0, B > 0.7)",
              sdf_blue_old.a < -0.1f && sdf_blue_old.b > 0.7f);
  expect_true("before scroll: probe history accumulated (> 0.45)",
              probe_lit_0.a > 0.45f && probe_occ_0.a > 0.45f);

  // --- Phase 2: Move camera by +1.0m (+4 cells, +1 probe) along +X ---
  const glm::vec3 cam1(1.0f, 0.0f, 0.0f);
  step_frame(cam1);

  expect_true("scroll +4 cells took SDF scroll path (no full rebuild)",
              pass.cascadeScrollCount(0) == scrolls_initial + 1u &&
                  pass.cascadeFullRebuildCount(0) == rebuilds_initial);
  expect_true("scroll +4 cells took radiance slab-only path",
              pass.radianceScrollInjectCount(0) == rad_scroll_initial + 1u &&
                  pass.radianceFullInjectCount(0) == rad_full_initial);
  expect_true("scroll +4 cells took probe scroll path (no full reset)",
              pass.probeScrollCount(0) == probe_scrolls_initial + 1u &&
                  pass.probeFullResetCount(0) == probe_resets_initial);
  const uint32_t expected_scroll4_voxels =
      static_cast<uint32_t>(4 + k_sdfgi_scroll_slab_margin_cells) *
      k_sdfgi_cascade_resolution * k_sdfgi_cascade_resolution;
  const uint32_t full_jfa_workgroups = 8u * 16u * 16u * 16u;
  expect_true("scroll +4 cells scoped JFA to exposed slab + margin",
              pass.lastScrollJfaVoxels(0) == expected_scroll4_voxels &&
                  pass.lastScrollJfaVoxels(0) < k_sdfgi_cascade_voxel_count);
  expect_true("scroll +4 cells dispatched far fewer JFA workgroups than full grid",
              pass.lastScrollJfaWorkgroups(0) > 0u &&
                  pass.lastScrollJfaWorkgroups(0) < full_jfa_workgroups / 2u);
  expect_true("scroll +4 cells culled distant triangles outside slab + margin",
              pass.lastScrollIntersectingTriangles(0) > 0u &&
                  pass.lastScrollIntersectingTriangles(0) <
                      pass.uploadedTriangleCount());

  const SdfgiCascadeLevel lvl0_after4 = pass.cascadeSet().levels[0];
  eastl::vector<glm::vec4> sdf_after4, rad_after4, probe_after4;
  expect_true("scroll readback sdf after +4",
              pass.readbackCascadeVolume(0, sdf_after4));
  expect_true("scroll readback rad after +4",
              pass.readbackRadianceVolume(0, rad_after4));
  expect_true("scroll readback probe after +4",
              pass.readbackProbeVolume(0, probe_after4));

  const glm::ivec3 vc_floor_1 = world_to_voxel(lvl0_after4, wp_floor);
  const glm::ivec3 vc_wall_1 = world_to_voxel(lvl0_after4, wp_wall);
  const glm::ivec3 pc_lit_1 = world_to_probe(lvl0_after4, wp_probe_lit);
  const glm::ivec3 pc_occ_1 = world_to_probe(lvl0_after4, wp_probe_occ);
  expect_true("overlap voxel index shifted by -4 in X",
              vc_floor_1.x == vc_floor_0.x - 4 && vc_wall_1.x == vc_wall_0.x - 4);
  expect_true("overlap probe index shifted by -1 in X",
              pc_lit_1.x == pc_lit_0.x - 1 && pc_occ_1.x == pc_occ_0.x - 1);

  const glm::vec4 sdf_floor_1 =
      sdf_after4[vidx(vc_floor_1.x, vc_floor_1.y, vc_floor_1.z)];
  const glm::vec4 sdf_wall_1 =
      sdf_after4[vidx(vc_wall_1.x, vc_wall_1.y, vc_wall_1.z)];
  const glm::vec4 rad_floor_1 =
      rad_after4[vidx(vc_floor_1.x, vc_floor_1.y, vc_floor_1.z)];
  const glm::vec4 probe_lit_1 =
      probe_after4[pidx(pc_lit_1.x, pc_lit_1.y, pc_lit_1.z)];
  const glm::vec4 probe_occ_1 =
      probe_after4[pidx(pc_occ_1.x, pc_occ_1.y, pc_occ_1.z)];

  // Overlap world points read exact same SDF, albedo, and injected radiance!
  expect_near("overlap floor SDF preserved exactly", sdf_floor_1.a,
              sdf_floor_0.a, 1e-4f);
  expect_near("overlap floor albedo.r preserved", sdf_floor_1.r, sdf_floor_0.r,
              1e-4f);
  expect_near("overlap wall SDF preserved exactly", sdf_wall_1.a, sdf_wall_0.a,
              1e-4f);
  expect_near("overlap floor radiance.r preserved exactly", rad_floor_1.r,
              rad_floor_0.r, 1e-4f);
  expect_near("overlap floor radiance coverage preserved", rad_floor_1.a,
              rad_floor_0.a, 1e-4f);

  // Overlap probes keep accumulated history weight (NO reset to 0.1!) and smooth irradiance!
  const float expected_w_after4 =
      probe_lit_0.a * k_sdfgi_probe_history_blend + k_sdfgi_probe_current_blend;
  expect_near("overlap lit probe keeps growing history weight", probe_lit_1.a,
              expected_w_after4, 0.01f);
  expect_true("overlap lit probe weight strictly > pre-scroll weight (not reset)",
              probe_lit_1.a > probe_lit_0.a + 0.03f);
  expect_near("overlap lit probe irradiance stays continuous", probe_lit_1.r,
              probe_lit_0.r, 0.05f);
  expect_near("overlap occluded probe keeps growing history weight",
              probe_occ_1.a, expected_w_after4, 0.01f);
  expect_true("overlap occluded probe stays dark",
              probe_occ_1.r < probe_lit_1.r * 0.2f);

  // Newly exposed +X slab (x in [60..63], probe px == 15):
  // World (+8.375, +0.125, +0.125) is inside the static GREEN box!
  // It MUST NOT be a copy of scrolled-away blue box or stale open air!
  const glm::ivec3 vc_green =
      world_to_voxel(lvl0_after4, glm::vec3(8.375f, 0.125f, 0.125f));
  expect_true("green box sits inside newly exposed slab (x >= 60)",
              vc_green.x >= 60 && vc_green.x < 64);
  const glm::vec4 sdf_green =
      sdf_after4[vidx(vc_green.x, vc_green.y, vc_green.z)];
  expect_true("newly exposed slab voxelizes green box (negative SDF, green albedo)",
              sdf_green.a < -0.1f && sdf_green.g > 0.75f &&
                  sdf_green.r < 0.25f && sdf_green.b < 0.35f);

  // Surface top of green box at world (+8.375, +0.125, +1.125) receives sun radiance!
  const glm::ivec3 vc_green_top =
      world_to_voxel(lvl0_after4, glm::vec3(8.375f, 0.125f, 1.125f));
  const glm::vec4 rad_green_top =
      rad_after4[vidx(vc_green_top.x, vc_green_top.y, vc_green_top.z)];
  expect_near("newly exposed green box top has surface coverage == 1",
              rad_green_top.a, 1.0f, 0.01f);
  expect_true("newly exposed green box top injected green sun radiance",
              rad_green_top.g > 0.7f && rad_green_top.r < 0.25f);

  // Newly exposed slab dynamic character at (+8.375, +3.125, +0.625) stays EXCLUDED!
  const glm::ivec3 vc_dyn_slab =
      world_to_voxel(lvl0_after4, glm::vec3(8.375f, 3.125f, 0.625f));
  const glm::vec4 sdf_dyn_slab =
      sdf_after4[vidx(vc_dyn_slab.x, vc_dyn_slab.y, vc_dyn_slab.z)];
  expect_true("dynamic character in newly exposed slab excluded (positive SDF)",
              sdf_dyn_slab.a > 1.5f);

  // Newly exposed probe slab (px == 15) must have fresh first-frame weight 0.1!
  const glm::vec4 probe_new_slab = probe_after4[pidx(15, 8, 8)];
  expect_near("newly exposed probe slab invalidated & rebuilt with weight 0.1",
              probe_new_slab.a, k_sdfgi_probe_current_blend, 0.01f);

  // --- Phase 3: Non-multiple-of-4 move (+0.5m = +2 cells) ---
  // SDF & radiance still scroll by exact +2 cells; unmapped probes invalidate & rebuild!
  const glm::vec3 cam2(1.5f, 0.0f, 0.0f);
  step_frame(cam2);

  expect_true("scroll +2 cells took SDF scroll path (no full rebuild)",
              pass.cascadeScrollCount(0) == scrolls_initial + 2u &&
                  pass.cascadeFullRebuildCount(0) == rebuilds_initial);
  expect_true("scroll +2 cells took radiance slab-only path",
              pass.radianceScrollInjectCount(0) == rad_scroll_initial + 2u &&
                  pass.radianceFullInjectCount(0) == rad_full_initial);
  expect_true("scroll +2 cells invalidated unmapped probes",
              pass.probeFullResetCount(0) == probe_resets_initial + 1u);
  const uint32_t expected_scroll2_voxels =
      static_cast<uint32_t>(2 + k_sdfgi_scroll_slab_margin_cells) *
      k_sdfgi_cascade_resolution * k_sdfgi_cascade_resolution;
  expect_true("scroll +2 cells scoped JFA to 2+margin slab",
              pass.lastScrollJfaVoxels(0) == expected_scroll2_voxels);

  const SdfgiCascadeLevel lvl0_after6 = pass.cascadeSet().levels[0];
  eastl::vector<glm::vec4> sdf_after6, rad_after6, probe_after6;
  expect_true("scroll readback sdf after +2",
              pass.readbackCascadeVolume(0, sdf_after6));
  expect_true("scroll readback rad after +2",
              pass.readbackRadianceVolume(0, rad_after6));
  expect_true("scroll readback probe after +2",
              pass.readbackProbeVolume(0, probe_after6));

  const glm::ivec3 vc_floor_2 = world_to_voxel(lvl0_after6, wp_floor);
  const glm::ivec3 vc_green_2 =
      world_to_voxel(lvl0_after6, glm::vec3(8.375f, 0.125f, 0.125f));
  expect_near("non-mult-4 overlap floor SDF preserved exactly",
              sdf_after6[vidx(vc_floor_2.x, vc_floor_2.y, vc_floor_2.z)].a,
              sdf_floor_0.a, 1e-4f);
  expect_near("non-mult-4 overlap floor radiance preserved exactly",
              rad_after6[vidx(vc_floor_2.x, vc_floor_2.y, vc_floor_2.z)].r,
              rad_floor_0.r, 1e-4f);
  expect_near("non-mult-4 overlap green box SDF preserved",
              sdf_after6[vidx(vc_green_2.x, vc_green_2.y, vc_green_2.z)].a,
              sdf_green.a, 1e-4f);
  // Newly exposed +X slab [9.0, 9.5] (voxel x == 62) sits just outside the
  // green box face at x = 9.0 (inside preserved overlap). The margin must seed
  // the green box so voxel (62, 32, 32) at world (9.125, 0.125, 0.125) gets
  // exact boundary distance +0.125m and green albedo!
  const glm::ivec3 vc_seam =
      world_to_voxel(lvl0_after6, glm::vec3(9.125f, 0.125f, 0.125f));
  expect_true("seam probe sits inside newly exposed +2 slab (x == 62)",
              vc_seam.x == 62);
  const glm::vec4 sdf_seam =
      sdf_after6[vidx(vc_seam.x, vc_seam.y, vc_seam.z)];
  expect_near("slab-margin boundary distance across overlap seam == +0.125m",
              sdf_seam.a, 0.125f, 0.05f);
  expect_true("slab-margin boundary carries green albedo from overlap box",
              sdf_seam.g > 0.75f && sdf_seam.r < 0.25f);
  const glm::vec4 probe_nonmult4 = probe_after6[pidx(10, 8, 8)];
  expect_near("non-mult-4 rebuilt probe has fresh weight 0.1", probe_nonmult4.a,
              k_sdfgi_probe_current_blend, 0.01f);

  // --- Phase 4: Camera jump larger than cascade 0 extent (16m) -> full rebuild + history reset ---
  // Warm up probes at cam2 first so history weight is > 0.35 before jumping.
  for (int f = 0; f < 4; ++f) {
    step_frame(cam2);
  }
  eastl::vector<glm::vec4> probe_pre_jump;
  expect_true("readback probe pre-jump",
              pass.readbackProbeVolume(0, probe_pre_jump));
  expect_true("pre-jump probe weight accumulated (> 0.35)",
              probe_pre_jump[pidx(10, 8, 8)].a > 0.35f);

  const uint64_t rebuilds_pre_jump = pass.cascadeFullRebuildCount(0);
  const uint64_t rad_full_pre_jump = pass.radianceFullInjectCount(0);
  const uint64_t probe_resets_pre_jump = pass.probeFullResetCount(0);

  const glm::vec3 cam_jump(30.0f, 0.0f, 0.0f);  // +28.5m > 16m cascade 0 extent!
  step_frame(cam_jump);

  expect_true("large jump triggers cascade 0 full rebuild",
              pass.cascadeFullRebuildCount(0) == rebuilds_pre_jump + 1u);
  expect_true("large jump triggers cascade 0 full light injection",
              pass.radianceFullInjectCount(0) == rad_full_pre_jump + 1u);
  expect_true("large jump resets cascade 0 probe history",
              pass.probeFullResetCount(0) == probe_resets_pre_jump + 1u);

  const SdfgiCascadeLevel lvl0_jump = pass.cascadeSet().levels[0];
  eastl::vector<glm::vec4> sdf_jump, probe_jump;
  expect_true("readback sdf after large jump",
              pass.readbackCascadeVolume(0, sdf_jump));
  expect_true("readback probe after large jump",
              pass.readbackProbeVolume(0, probe_jump));

  const glm::ivec3 vc_yellow =
      world_to_voxel(lvl0_jump, glm::vec3(30.125f, 0.125f, 0.125f));
  const glm::vec4 sdf_yellow =
      sdf_jump[vidx(vc_yellow.x, vc_yellow.y, vc_yellow.z)];
  expect_true("large jump rebuilt yellow box at destination (negative SDF, yellow)",
              sdf_yellow.a < -0.5f && sdf_yellow.r > 0.8f &&
                  sdf_yellow.g > 0.75f && sdf_yellow.b < 0.2f);
  expect_near("large jump resets probe history weight to 0.1",
              probe_jump[pidx(8, 8, 8)].a, k_sdfgi_probe_current_blend, 0.01f);

  // Scrolling +1m (+4 cells) from cam_jump=(30,0,0) exposes x in [38,39] with
  // margin [36,39] where NO triangles intersect -> 0 JFA workgroups while
  // yellow box in overlap stays preserved!
  step_frame(glm::vec3(31.0f, 0.0f, 0.0f));
  expect_true("empty exposed slab skips JFA completely (0 tris, 0 workgroups)",
              pass.lastScrollIntersectingTriangles(0) == 0u &&
                  pass.lastScrollJfaWorkgroups(0) == 0u);
  const SdfgiCascadeLevel lvl0_after_empty = pass.cascadeSet().levels[0];
  eastl::vector<glm::vec4> sdf_empty_scroll;
  expect_true("readback sdf after empty-slab scroll",
              pass.readbackCascadeVolume(0, sdf_empty_scroll));
  const glm::ivec3 vc_yellow_after =
      world_to_voxel(lvl0_after_empty, glm::vec3(30.125f, 0.125f, 0.125f));
  expect_near("empty-slab scroll preserves overlap yellow box SDF exactly",
              sdf_empty_scroll[vidx(vc_yellow_after.x, vc_yellow_after.y,
                                    vc_yellow_after.z)]
                  .a,
              sdf_yellow.a, 1e-4f);

  std::fprintf(
      stdout,
      "GPU SDFGI Step 5 cascade scrolling verified: overlap_sdf=(%.3f->%.3f) "
      "overlap_rad=(%.3f->%.3f) overlap_probe_w=(%.3f->%.3f) "
      "new_slab_green=(d=%.3f,g=%.3f,rad_g=%.3f,probe_w=%.3f) "
      "seam_d=%.3f nonmult4_sdf=%.3f nonmult4_w=%.3f jump_yellow=(d=%.3f,w=%.3f) "
      "dyn_slab_d=%.3f\n",
      static_cast<double>(sdf_floor_0.a), static_cast<double>(sdf_floor_1.a),
      static_cast<double>(rad_floor_0.r), static_cast<double>(rad_floor_1.r),
      static_cast<double>(probe_lit_0.a), static_cast<double>(probe_lit_1.a),
      static_cast<double>(sdf_green.a), static_cast<double>(sdf_green.g),
      static_cast<double>(rad_green_top.g), static_cast<double>(probe_new_slab.a),
      static_cast<double>(sdf_seam.a),
      static_cast<double>(
          sdf_after6[vidx(vc_floor_2.x, vc_floor_2.y, vc_floor_2.z)].a),
      static_cast<double>(probe_nonmult4.a), static_cast<double>(sdf_yellow.a),
      static_cast<double>(probe_jump[pidx(8, 8, 8)].a),
      static_cast<double>(sdf_dyn_slab.a));

  pass.shutdown();
  allocator.shutdown();
  ctx.bindSync(nullptr);
  sync.shutdown();
  ctx.shutdown();
}

void testGpuDeferredSdfgiSampling(Blunder::SlangCompiler& compiler) {
  using namespace Blunder;

  VulkanContext ctx;
  VulkanContextCreateInfo ctx_info{};
  ctx_info.window_system = nullptr;
  ctx_info.enable_validation = false;
  ctx_info.slang_build_tag = compiler.buildTag();
  ctx.initialize(ctx_info);

  VulkanSync sync;
  sync.initialize(&ctx, VulkanSync::k_max_frames_in_flight);
  ctx.bindSync(&sync);

  VulkanAllocator allocator;
  allocator.initialize(&ctx);

  constexpr uint32_t kWidth = 64u;
  constexpr uint32_t kHeight = 64u;
  vulkan_backend::VulkanOffscreenTarget offscreen;
  rhi::OffscreenTargetDesc rt_desc{};
  rt_desc.width = kWidth;
  rt_desc.height = kHeight;
  offscreen.initialize(&ctx, &allocator, rt_desc);

  // 1x1 white fallback texture for Bindless + Forward/Deferred init.
  VulkanTexture fallback_tex;
  {
    Asset::Meta meta{};
    meta.virtual_path = "generated://sdfgi_test_fallback";
    eastl::vector<uint8_t> white = {255u, 255u, 255u, 255u};
    Texture2DAsset asset(eastl::move(meta), 1u, 1u, 4u, eastl::move(white));
    fallback_tex.createFromTexture2DAsset(&ctx, &allocator, asset);
  }
  ctx.bindlessTextureTable().setFallback(&fallback_tex);

  MeshShadowSystem mesh_shadows;
  mesh_shadows.initialize(&ctx, &allocator, nullptr, false);

  // Minimal Forward opaque pipeline required by ForwardRenderPath::initialize.
  rhi::GraphicsPipelineDesc pbr_desc{};
  pbr_desc.shader_path = "engine/shaders/pbr.slang";
  pbr_desc.enable_vertex_input = true;
  pbr_desc.cull_mode = rhi::CullMode::None;
  pbr_desc.enable_depth_test = true;
  pbr_desc.enable_depth_write = true;
  fillPbrMeshExpectedBindings(
      pbr_desc.expected_descriptor_bindings, pbr_desc.expected_descriptor_sets,
      &pbr_desc.expected_descriptor_binding_count, false,
      pbr_desc.expected_descriptor_kinds);
  vulkan_backend::VulkanGraphicsPipeline pbr_pipeline;
  pbr_pipeline.bind(&ctx, &compiler);
  pbr_pipeline.initialize(offscreen, pbr_desc);

  ForwardRenderPath forward_path;
  ForwardRenderPathInit forward_init{};
  forward_init.vk_context = &ctx;
  forward_init.vk_allocator = &allocator;
  forward_init.offscreen = &offscreen;
  forward_init.opaque_pipeline = &pbr_pipeline;
  forward_init.fallback_texture = &fallback_tex;
  forward_init.mesh_shadows = &mesh_shadows;
  forward_path.initialize(forward_init);

  SdfgiCascadePass sdfgi_pass;
  sdfgi_pass.initialize(&ctx, &allocator, &compiler);

  DeferredRenderPath deferred_path;
  DeferredRenderPathInit deferred_init{};
  deferred_init.vk_context = &ctx;
  deferred_init.vk_allocator = &allocator;
  deferred_init.slang_compiler = &compiler;
  deferred_init.offscreen = offscreen.nativeTarget();
  deferred_init.forward_path = &forward_path;
  deferred_init.fallback_texture = &fallback_tex;
  deferred_init.mesh_shadows = &mesh_shadows;
  deferred_init.sdfgi_cascade = &sdfgi_pass;
  deferred_path.initialize(deferred_init);

  // Unit horizontal receiver quad (2x2m, normal +Z, matte white albedo 0.9).
  auto receiver_mat = makeMaterial("assets/Materials/sdfgi_receiver.mat",
                                   glm::vec4(0.9f, 0.9f, 0.9f, 1.0f));
  eastl::vector<MeshVertex> quad_verts(4);
  const glm::vec3 corners[4] = {
      {-1.5f, -1.5f, 0.0f},
      {1.5f, -1.5f, 0.0f},
      {1.5f, 1.5f, 0.0f},
      {-1.5f, 1.5f, 0.0f},
  };
  for (int i = 0; i < 4; ++i) {
    quad_verts[i].position = corners[i];
    quad_verts[i].normal = glm::vec3(0.0f, 0.0f, 1.0f);
    quad_verts[i].uv = glm::vec2((i == 1 || i == 2) ? 1.0f : 0.0f,
                                 (i >= 2) ? 1.0f : 0.0f);
    quad_verts[i].tangent = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
    quad_verts[i].color = glm::vec4(1.0f);
  }
  const uint32_t quad_indices[6] = {0u, 1u, 2u, 0u, 2u, 3u};

  VulkanBuffer quad_vb;
  quad_vb.create(&allocator, sizeof(MeshVertex) * quad_verts.size(),
                 VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                 VMA_MEMORY_USAGE_CPU_TO_GPU);
  quad_vb.upload(quad_verts.data(), sizeof(MeshVertex) * quad_verts.size());

  VulkanBuffer quad_ib;
  quad_ib.create(&allocator, sizeof(quad_indices),
                 VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
  quad_ib.upload(quad_indices, sizeof(quad_indices));

  VulkanBuffer readback;
  const VkDeviceSize rgba_bytes = static_cast<VkDeviceSize>(kWidth) * kHeight * 4u;
  readback.create(&allocator, rgba_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VMA_MEMORY_USAGE_GPU_TO_CPU);

  // Build Step 3 probe scene (static floor at x in [1,6], wall at x in [-0.5,0.5]).
  const glm::vec3 floor_albedo(0.8f, 0.4f, 0.2f);
  SceneInstance static_scene;
  buildProbeTestScene(static_scene, floor_albedo, false);
  sdfgi_pass.syncSceneGeometry(&static_scene);
  const uint32_t static_tri_count = sdfgi_pass.uploadedTriangleCount();
  expect_true("step4 static scene has triangles", static_tri_count > 0u);

  const glm::vec3 sdfgi_cam_pos(0.0f, 0.0f, 0.0f);
  constexpr float kPi = 3.14159265f;
  SdfgiLightInjectInputs warm_sun{};
  warm_sun.sun_enabled = true;
  warm_sun.sun_direction = glm::vec3(0.0f, 0.0f, 1.0f);
  warm_sun.sun_color = glm::vec3(kPi, kPi, kPi);
  warm_sun.sky_enabled = false;

  auto run_sdfgi_volumes = [&](const SdfgiLightInjectInputs& inputs,
                               bool force_inject) {
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    sdfgi_pass.recordCascadeUpdate(cmd, sdfgi_cam_pos, 0.25f);
    sdfgi_pass.recordLightInjection(cmd, inputs, force_inject);
    sdfgi_pass.recordProbeUpdate(cmd, inputs);
    ctx.endImmediateCommands(cmd);
  };

  run_sdfgi_volumes(warm_sun, true);
  expect_true("step4 probes ready after recordProbeUpdate",
              sdfgi_pass.allProbesReady());

  uint32_t rt_slot = 0u;
  auto render_center_rgb = [&](const glm::vec3& target_pos, bool sdfgi_enabled,
                               SdfgiCascadePass* bound_pass) -> glm::vec3 {
    deferred_path.setSdfgiCascadePass(bound_pass);
    offscreen.setActiveBufferIndex(rt_slot);
    rt_slot = (rt_slot + 1u) % OffscreenRenderTarget::k_buffer_count;

    ForwardFrameState state{};
    const glm::vec3 eye = target_pos + glm::vec3(0.0f, 0.0f, 2.0f);
    state.view = glm::lookAt(eye, target_pos, glm::vec3(0.0f, 1.0f, 0.0f));
    state.projection = glm::perspectiveRH_ZO(glm::radians(45.0f), 1.0f, 0.1f, 50.0f);
    state.projection[1][1] *= -1.0f;
    state.camera_position = eye;
    state.camera_forward = glm::vec3(0.0f, 0.0f, -1.0f);
    state.camera_distance = 2.0f;
    state.near_clip = 0.1f;
    state.far_clip = 50.0f;
    state.viewport_width = kWidth;
    state.viewport_height = kHeight;
    state.shadows_enabled = false;
    state.live_scene_lighting = false;
    state.lighting_scene = nullptr;
    state.mesh_shadows = &mesh_shadows;
    // Zero direct + ambient light so any rendered luminance comes strictly from SDFGI!
    state.shading.light_color = glm::vec3(0.0f);
    state.shading.ambient_color = glm::vec3(0.0f);
    state.environment_enabled = true;
    state.paper_look.wear_foci[0] = glm::vec3(1000.0f, 1000.0f, 0.0f);
    state.paper_look.wear_foci[1] = glm::vec3(1000.0f, 1000.0f, 0.0f);
    state.world_environment =
        defaultWorldEnvironment("Resources/Textures/lut_world_01.png");
    state.world_environment.sky_enabled = false;
    state.world_environment.ssr_enabled = false;
    state.world_environment.glow_enabled = false;
    state.world_environment.lut_enabled = false;
    state.world_environment.sdfgi_enabled = sdfgi_enabled;

    ForwardOpaqueDraw draw{};
    draw.slot_index = 0u;
    draw.vertex_buffer = &quad_vb;
    draw.index_buffer = &quad_ib;
    draw.index_count = 6u;
    draw.model = glm::translate(glm::mat4(1.0f), target_pos);
    draw.normal_matrix = glm::mat4(1.0f);
    draw.material = receiver_mat.get();
    draw.base_color_texture = &fallback_tex;

    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    deferred_path.recordGBufferPass(cmd, state, &draw, 1u, 0u, nullptr, nullptr,
                                    0u, SecondaryStream::immediate);
    deferred_path.recordLightingPass(cmd, state, &draw, 1u, nullptr, 0u, 0u,
                                     nullptr, SecondaryStream::immediate, false);
    offscreen.nativeTarget()->cmdBarrierToTransferSrc(cmd);
    VkBufferImageCopy copy{};
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.layerCount = 1u;
    copy.imageExtent = {kWidth, kHeight, 1u};
    vkCmdCopyImageToBuffer(cmd, offscreen.nativeTarget()->getImage(),
                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           readback.getBuffer(), 1u, &copy);
    offscreen.nativeTarget()->cmdBarrierToShaderRead(cmd);
    ctx.endImmediateCommands(cmd);
    ctx.secondaryCommandBuffers().resetFrame(SecondaryStream::immediate, 0u);

    eastl::vector<uint8_t> pixels(rgba_bytes, 0u);
    expect_true("deferred readback download ok",
                readback.download(pixels.data(), rgba_bytes));
    const size_t center = (static_cast<size_t>(kHeight / 2u) * kWidth +
                           static_cast<size_t>(kWidth / 2u)) *
                          4u;
    return glm::vec3(static_cast<float>(pixels[center + 0u]) / 255.0f,
                     static_cast<float>(pixels[center + 1u]) / 255.0f,
                     static_cast<float>(pixels[center + 2u]) / 255.0f);
  };

  // Lit probe neighborhood: (+3.25, +0.25, +0.75) -> fractional probe coords
  // (10.75, 7.75, 8.25) exercising full 8-corner trilinear interpolation above
  // the sunlit floor.
  // Occluded probe neighborhood: (-1.75, +0.25, +0.75) -> fractional probe
  // coords (5.75, 7.75, 8.25) behind the static vertical wall.
  const glm::vec3 lit_pos(3.25f, 0.25f, 0.75f);
  const glm::vec3 occ_pos(-1.75f, 0.25f, 0.75f);

  // --- 1. lookFlags.z = 0: no volume term and no screen-space term ---
  const glm::vec3 z0_rgb = render_center_rgb(lit_pos, false, &sdfgi_pass);
  expect_near("lookFlags.z = 0 recorded by DeferredRenderPath",
              deferred_path.lastSdfgiLookFlag(), 0.0f, 1e-4f);
  expect_near("lookFlags.z = 0 produces black with zero direct/ambient",
              z0_rgb.r + z0_rgb.g + z0_rgb.b, 0.0f, 1e-3f);

  // --- 2. lookFlags.z = 1: uses computeSdfgiIndirect (volume images not sampled) ---
  const glm::vec3 z1_null_rgb = render_center_rgb(lit_pos, true, nullptr);
  expect_near("lookFlags.z = 1 when sdfgi_cascade is null",
              deferred_path.lastSdfgiLookFlag(), 1.0f, 1e-4f);
  expect_true("lookFlags.z = 1 computeSdfgiIndirect produces non-zero cool bounce",
              z1_null_rgb.b > 0.1f && z1_null_rgb.b > z1_null_rgb.r);

  // Invalidate pass so probe volumes are NOT ready while GPU memory still holds
  // bright warm probes -> DeferredRenderPath must keep lookFlags.z = 1 and NOT
  // sample the volume images!
  sdfgi_pass.invalidateScene();
  expect_true("invalidated pass probes not ready", !sdfgi_pass.allProbesReady());
  const glm::vec3 z1_not_ready_rgb = render_center_rgb(lit_pos, true, &sdfgi_pass);
  expect_near("lookFlags.z = 1 when volumes not ready",
              deferred_path.lastSdfgiLookFlag(), 1.0f, 1e-4f);
  expect_near("lookFlags.z = 1 not-ready matches null-pass r",
              z1_not_ready_rgb.r, z1_null_rgb.r, 1.0f / 255.0f + 1e-4f);
  expect_near("lookFlags.z = 1 not-ready matches null-pass g",
              z1_not_ready_rgb.g, z1_null_rgb.g, 1.0f / 255.0f + 1e-4f);
  expect_near("lookFlags.z = 1 not-ready matches null-pass b",
              z1_not_ready_rgb.b, z1_null_rgb.b, 1.0f / 255.0f + 1e-4f);

  // --- 3. lookFlags.z = 2: trilinear-samples probe volumes (albedo * E / PI) ---
  auto reinhard_to_srgb = [](const glm::vec3& lin) -> glm::vec3 {
    auto ch = [](float x) -> float {
      float c = std::max(x, 0.0f);
      c = c / (c + 1.0f);
      c = std::clamp(c, 0.0f, 1.0f);
      return (c < 0.0031308f)
                 ? (c * 12.92f)
                 : (1.055f * std::pow(std::max(c, 1e-5f), 1.0f / 2.4f) -
                    0.055f);
    };
    return glm::vec3(ch(lin.r), ch(lin.g), ch(lin.b));
  };
  auto eval_cpu_deferred_z2 = [&](const glm::vec3& pos,
                                  const glm::vec3& albedo,
                                  glm::vec3* out_unscaled_srgb = nullptr) {
    eastl::array<eastl::vector<glm::vec4>, k_sdfgi_cascade_count> vols;
    const glm::vec4* ptrs[k_sdfgi_cascade_count]{};
    for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
      expect_true("readback probe volume for CPU deferred reference",
                  sdfgi_pass.readbackProbeVolume(c, vols[c]));
      ptrs[c] = vols[c].data();
    }
    const glm::vec3 lin_over_pi = sdfgiEvaluateDeferredProbeDiffuseCpu(
        sdfgi_pass.cascadeSet(), ptrs, pos, albedo);
    if (out_unscaled_srgb != nullptr) {
      const glm::vec3 lin_no_div =
          albedo * sdfgiSampleProbesTrilinearCpu(sdfgi_pass.cascadeSet(), ptrs,
                                                 pos);
      *out_unscaled_srgb = reinhard_to_srgb(lin_no_div);
    }
    return reinhard_to_srgb(lin_over_pi);
  };

  sdfgi_pass.syncSceneGeometry(&static_scene);
  run_sdfgi_volumes(warm_sun, true);
  expect_true("step4 warm probes ready", sdfgi_pass.allProbesReady());

  const glm::vec3 z2_lit_warm = render_center_rgb(lit_pos, true, &sdfgi_pass);
  expect_near("lookFlags.z = 2 when sdfgi_enabled and probes ready",
              deferred_path.lastSdfgiLookFlag(), 2.0f, 1e-4f);
  glm::vec3 cpu_warm_no_div(0.0f);
  const glm::vec3 cpu_warm_over_pi = eval_cpu_deferred_z2(
      lit_pos, glm::vec3(0.9f), &cpu_warm_no_div);
  expect_near("lookFlags.z = 2 lit warm matches CPU albedo * E / PI (r)",
              z2_lit_warm.r, cpu_warm_over_pi.r, 0.04f);
  expect_near("lookFlags.z = 2 lit warm matches CPU albedo * E / PI (g)",
              z2_lit_warm.g, cpu_warm_over_pi.g, 0.04f);
  expect_near("lookFlags.z = 2 lit warm matches CPU albedo * E / PI (b)",
              z2_lit_warm.b, cpu_warm_over_pi.b, 0.04f);
  expect_true("lookFlags.z = 2 divides by PI (strictly dimmer than un-divided E)",
              z2_lit_warm.r < cpu_warm_no_div.r - 0.12f);
  expect_true("lookFlags.z = 2 lit probe neighborhood has warm non-zero irradiance (R > G > B)",
              z2_lit_warm.r > 0.35f && z2_lit_warm.r > z2_lit_warm.g + 0.06f &&
                  z2_lit_warm.g > z2_lit_warm.b + 0.04f);

  // Occluded neighborhood behind static wall MUST be darker than lit neighborhood.
  const glm::vec3 z2_occ_warm = render_center_rgb(occ_pos, true, &sdfgi_pass);
  expect_near("lookFlags.z = 2 occluded pass used volume mode",
              deferred_path.lastSdfgiLookFlag(), 2.0f, 1e-4f);
  expect_true("lookFlags.z = 2 occluded neighborhood is darker than lit",
              (z2_occ_warm.r + z2_occ_warm.g + z2_occ_warm.b) <
                  (z2_lit_warm.r + z2_lit_warm.g + z2_lit_warm.b) * 0.2f);

  // Changing the probe volume (green-dominant sun) MUST change the z = 2 result!
  SdfgiLightInjectInputs green_sun = warm_sun;
  green_sun.sun_color = glm::vec3(0.0f, 3.0f * kPi, 0.0f);
  sdfgi_pass.invalidateScene();
  sdfgi_pass.syncSceneGeometry(&static_scene);
  run_sdfgi_volumes(green_sun, true);

  const glm::vec3 z2_lit_green = render_center_rgb(lit_pos, true, &sdfgi_pass);
  const glm::vec3 cpu_green_over_pi =
      eval_cpu_deferred_z2(lit_pos, glm::vec3(0.9f));
  expect_near("lookFlags.z = 2 green pass used volume mode",
              deferred_path.lastSdfgiLookFlag(), 2.0f, 1e-4f);
  expect_near("lookFlags.z = 2 lit green matches CPU albedo * E / PI (g)",
              z2_lit_green.g, cpu_green_over_pi.g, 0.04f);
  expect_true("lookFlags.z = 2 changes when probe volume changes (shifts to G > R)",
              z2_lit_green.g > z2_lit_green.r + 0.25f &&
                  z2_lit_green.r < z2_lit_warm.r - 0.2f);

  // --- 4. Dynamic character still excluded from SDF and does not alter z = 2 ---
  SceneInstance dyn_scene;
  buildProbeTestScene(dyn_scene, floor_albedo, true);
  sdfgi_pass.invalidateScene();
  sdfgi_pass.syncSceneGeometry(&dyn_scene);
  expect_true("step4 dynamic character excluded: triangle count unchanged",
              sdfgi_pass.uploadedTriangleCount() == static_tri_count);
  run_sdfgi_volumes(warm_sun, true);

  const glm::vec3 z2_lit_dyn = render_center_rgb(lit_pos, true, &sdfgi_pass);
  expect_near("step4 dynamic character leaves z=2 lit r unchanged",
              z2_lit_dyn.r, z2_lit_warm.r, 1.0f / 255.0f + 1e-4f);
  expect_near("step4 dynamic character leaves z=2 lit g unchanged",
              z2_lit_dyn.g, z2_lit_warm.g, 1.0f / 255.0f + 1e-4f);
  expect_near("step4 dynamic character leaves z=2 lit b unchanged",
              z2_lit_dyn.b, z2_lit_warm.b, 1.0f / 255.0f + 1e-4f);

  // --- 5. Step 5 post-scroll deferred sampling consistency (z=1 and z=2) ---
  {
    const glm::vec3 scrolled_cam(1.0f, 0.0f, 0.0f);  // +4 cells (+1 probe)
    VkCommandBuffer cmd = ctx.beginImmediateCommands();
    sdfgi_pass.recordCascadeUpdate(cmd, scrolled_cam, 0.25f);
    sdfgi_pass.recordLightInjection(cmd, warm_sun);
    sdfgi_pass.recordProbeUpdate(cmd, warm_sun);
    ctx.endImmediateCommands(cmd);
  }
  expect_true("step5 deferred scroll preserved cascade 0 probes",
              sdfgi_pass.probeScrollCount(0) > 0u && sdfgi_pass.allProbesReady());
  const glm::vec3 z2_lit_scrolled = render_center_rgb(lit_pos, true, &sdfgi_pass);
  const glm::vec3 cpu_scrolled_over_pi =
      eval_cpu_deferred_z2(lit_pos, glm::vec3(0.9f));
  expect_near("step5 post-scroll lookFlags.z = 2 active",
              deferred_path.lastSdfgiLookFlag(), 2.0f, 1e-4f);
  expect_near("step5 post-scroll z=2 matches CPU albedo * E / PI (r)",
              z2_lit_scrolled.r, cpu_scrolled_over_pi.r, 0.04f);
  expect_true("step5 post-scroll z=2 lit world point stays warm and bright",
              z2_lit_scrolled.r > 0.35f &&
                  z2_lit_scrolled.r > z2_lit_scrolled.g + 0.06f);
  const glm::vec3 z2_occ_scrolled = render_center_rgb(occ_pos, true, &sdfgi_pass);
  expect_true("step5 post-scroll z=2 occluded world point stays dark",
              (z2_occ_scrolled.r + z2_occ_scrolled.g + z2_occ_scrolled.b) <
                  (z2_lit_scrolled.r + z2_lit_scrolled.g + z2_lit_scrolled.b) *
                      0.2f);
  const glm::vec3 z1_after_scroll = render_center_rgb(lit_pos, true, nullptr);
  expect_near("step5 post-scroll lookFlags.z = 1 still selects computeSdfgiIndirect",
              deferred_path.lastSdfgiLookFlag(), 1.0f, 1e-4f);
  expect_near("step5 post-scroll z=1 matches pre-scroll z=1", z1_after_scroll.b,
              z1_null_rgb.b, 1.0f / 255.0f + 1e-4f);

  std::fprintf(
      stdout,
      "GPU SDFGI Step 4 deferred sampling verified: z0=(%.3f,%.3f,%.3f) "
      "z1=(%.3f,%.3f,%.3f) z2_lit=(%.3f,%.3f,%.3f) z2_occ=(%.3f,%.3f,%.3f) "
      "z2_green=(%.3f,%.3f,%.3f) z2_dyn=(%.3f,%.3f,%.3f)\n",
      static_cast<double>(z0_rgb.r), static_cast<double>(z0_rgb.g),
      static_cast<double>(z0_rgb.b), static_cast<double>(z1_null_rgb.r),
      static_cast<double>(z1_null_rgb.g), static_cast<double>(z1_null_rgb.b),
      static_cast<double>(z2_lit_warm.r), static_cast<double>(z2_lit_warm.g),
      static_cast<double>(z2_lit_warm.b), static_cast<double>(z2_occ_warm.r),
      static_cast<double>(z2_occ_warm.g), static_cast<double>(z2_occ_warm.b),
      static_cast<double>(z2_lit_green.r), static_cast<double>(z2_lit_green.g),
      static_cast<double>(z2_lit_green.b), static_cast<double>(z2_lit_dyn.r),
      static_cast<double>(z2_lit_dyn.g), static_cast<double>(z2_lit_dyn.b));

  vkDeviceWaitIdle(ctx.getDevice());
  deferred_path.shutdown();
  sdfgi_pass.shutdown();
  forward_path.shutdown();
  pbr_pipeline.shutdown();
  mesh_shadows.shutdown();
  readback.destroy();
  quad_ib.destroy();
  quad_vb.destroy();
  fallback_tex.destroy();
  offscreen.shutdown();
  ctx.flushRetiredSampledImages(true);
  allocator.shutdown();
  ctx.bindSync(nullptr);
  sync.shutdown();
  ctx.shutdown();
}

}  // namespace

int main() {
  using namespace Blunder;
  ensureLogger();

  testCascadeGeometry();
  testClassificationAndCpuSdf();
  testLightInjectInputsBuilder();
  testProbeTrilinearSamplingCpu();
  testCascadeScrollPlanCpu();

  SlangCompiler compiler;
  compiler.initialize();
  testShaderLayouts(compiler);
  testGpuCascadeAndSliceDebug(compiler);
  testGpuLightInjectionAndOcclusion(compiler);
  testGpuProbesBounceAndTemporal(compiler);
  testGpuStaticMeshMoveAndTriangleRingSync(compiler);
  testGpuCascadeScrolling(compiler);
  testGpuDeferredSdfgiSampling(compiler);
  compiler.shutdown();
  g_runtime_global_context.m_logger_system.reset();

  if (g_failures != 0) {
    std::fprintf(stderr, "sdfgi_cascade_test FAILED (%d failures)\n", g_failures);
    return 1;
  }
  std::fprintf(stdout, "sdfgi_cascade_test PASSED\n");
  std::fflush(stdout);
  return 0;
}
