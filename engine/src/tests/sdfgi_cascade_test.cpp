#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/offscreen_render_target.h"
#include "runtime/function/render/sdfgi/sdfgi_cascade_math.h"
#include "runtime/function/render/sdfgi/sdfgi_cascade_pass.h"
#include "runtime/function/render/slang/shader_resource_layout.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/scene/character_controller_component.h"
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
eastl::shared_ptr<Blunder::MeshAsset> makeUnitBoxMesh(
    const char* virtual_path, float half_extent,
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

  const float h = half_extent;
  // +X
  add_face({1, 0, 0}, {h, -h, -h}, {h, h, -h}, {h, h, h}, {h, -h, h});
  // -X
  add_face({-1, 0, 0}, {-h, h, -h}, {-h, -h, -h}, {-h, -h, h}, {-h, h, h});
  // +Y
  add_face({0, 1, 0}, {h, h, -h}, {-h, h, -h}, {-h, h, h}, {h, h, h});
  // -Y
  add_face({0, -1, 0}, {-h, -h, -h}, {h, -h, -h}, {h, -h, h}, {-h, -h, h});
  // +Z
  add_face({0, 0, 1}, {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h});
  // -Z
  add_face({0, 0, -1}, {-h, h, -h}, {h, h, -h}, {h, -h, -h}, {-h, -h, -h});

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

  // DogWalk EnvironmentComponent::sdfgi_min_cell_size progression check.
  const SdfgiCascadeSet dogwalk = computeSdfgiCascades(glm::vec3(0.0f), 0.14648438f);
  expect_near("dogwalk cascade 0 extent ~9.375m", dogwalk.levels[0].extent, 9.375f, 1e-2f);
  expect_near("dogwalk cascade 3 extent ~75.0m", dogwalk.levels[3].extent, 75.0f, 1e-2f);

  // Voxel center <-> UVW round-trip.
  const glm::vec3 vc = sdfgiVoxelWorldCenter(set.levels[0], 10, 20, 30);
  const glm::vec3 uvw = sdfgiWorldToUvw(set.levels[0], vc);
  const glm::vec3 rt = sdfgiUvwToWorld(set.levels[0], uvw);
  expect_near("world<->uvw x", rt.x, vc.x);
  expect_near("world<->uvw y", rt.y, vc.y);
  expect_near("world<->uvw z", rt.z, vc.z);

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
    auto mat = makeMaterial("assets/Materials/snow_edge.mat", glm::vec4(1.0f));
    mat->setPaperColor(glm::vec3(0.9f, 0.92f, 0.95f));
    auto mesh = makeUnitBoxMesh("assets/Meshes/SL-hub-snow_patches.mesh.yaml", 1.0f, mat);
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
    tmeta.virtual_path = "assets/Textures/creek_water_surface.png";
    eastl::vector<uint8_t> px = {64, 128, 200, 255};
    auto tex = eastl::make_shared<Texture2DAsset>(eastl::move(tmeta), 1, 1, 4,
                                                  eastl::move(px));
    auto mat = makeMaterial("assets/Materials/creek.mat", glm::vec4(1.0f),
                            cgltf_alpha_mode_opaque, tex);
    auto mesh = makeUnitBoxMesh("assets/Meshes/creek_film.mesh.yaml", 1.0f, mat);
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
    auto res = compiler.compileGraphicsProgram("engine/shaders/sdfgi_cascade_slice_debug.slang");
    expect_true("slice debug VS non-empty", !res.vertex.spirv_code.empty());
    expect_true("slice debug FS non-empty", !res.fragment.spirv_code.empty());
    fillSdfgiCascadeSliceDebugExpectedBindings(expected, sets, &count, kinds);
    expect_true("slice debug layout matches",
                shaderResourceBindingsMatch(res.layout, expected, count, sets, kinds));
  }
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

}  // namespace

int main() {
  using namespace Blunder;
  ensureLogger();

  testCascadeGeometry();
  testClassificationAndCpuSdf();

  SlangCompiler compiler;
  compiler.initialize();
  testShaderLayouts(compiler);
  testGpuCascadeAndSliceDebug(compiler);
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
