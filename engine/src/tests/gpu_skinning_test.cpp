#include "runtime/core/object/skeleton.h"
#include "runtime/function/scene/cpu_skinning.h"
#include "runtime/function/scene/gpu_skinning.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/mesh_skin_data.h"

#include <cmath>
#include <cstdio>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/matrix.hpp>
#include <glm/vec4.hpp>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

bool mat4_near(const Blunder::Mat4& a, const Blunder::Mat4& b, float eps = 1e-4f) {
  const float* pa = &a[0][0];
  const float* pb = &b[0][0];
  for (int i = 0; i < 16; ++i) {
    if (std::fabs(pa[i] - pb[i]) > eps) {
      return false;
    }
  }
  return true;
}

void gpu_palette_matches_cpu_joint_matrix() {
  using namespace Blunder;

  Skeleton skeleton;
  const int bone = skeleton.addBone("root", -1);
  skeleton.setBoneInverseBind(static_cast<size_t>(bone), Mat4(1.0f));
  BoneTransform pose;
  pose.translation = Vec3(0.0f, 3.0f, 0.0f);
  skeleton.setBonePoseLocal(static_cast<size_t>(bone), pose);

  MeshSkinData skin_data;
  skin_data.joint_to_bone = {0};
  skin_data.influences.push_back({});
  skin_data.influences[0].joint_indices = glm::ivec4(0, 0, 0, 0);
  skin_data.influences[0].weights = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);

  eastl::vector<Mat4> gpu_palette;
  buildGpuBonePalette(skeleton, skin_data, gpu_palette);
  expect_true("gpu palette has one joint", gpu_palette.size() == 1);

  Mat4 expected =
      skeleton.getBoneGlobalPoseMatrix(0) * skeleton.getBoneInverseBind(0);
  expect_true("gpu palette matches pose*inverse_bind",
              mat4_near(gpu_palette[0], expected));
}

void cooked_final_flag_routes_gpu_path() {
  using namespace Blunder;

  Asset::Meta meta;
  meta.virtual_path = "assets/Meshes/test.mesh.yaml";
  MeshSkinData skin_data;
  skin_data.joint_to_bone = {0};
  skin_data.influences.push_back({});

  MeshAsset cooked(meta, {}, {}, {}, nullptr, skin_data, true);
  expect_true("cooked final skin enables gpu path",
              shouldUseGpuSkinning(cooked));

  MeshAsset intermediate(meta, {}, {}, {}, nullptr, skin_data, false);
  expect_true("intermediate skin stays on cpu path",
              !shouldUseGpuSkinning(intermediate));
}

void high_joint_index_is_not_skipped() {
  using namespace Blunder;

  expect_true("gpu skin joint cap covers Chocomel 318",
              k_max_gpu_skin_joints >= 318u);
  expect_true("gpu skin joint cap is 512", k_max_gpu_skin_joints == 512u);

  Skeleton skeleton;
  const int bone = skeleton.addBone("root", -1);
  skeleton.setBoneInverseBind(static_cast<size_t>(bone), Mat4(1.0f));
  BoneTransform pose;
  pose.translation = Vec3(0.0f, 5.0f, 0.0f);
  skeleton.setBonePoseLocal(static_cast<size_t>(bone), pose);

  MeshSkinData skin_data;
  skin_data.joint_to_bone.assign(318, -1);
  skin_data.joint_to_bone[317] = 0;
  skin_data.influences.push_back({});
  skin_data.influences[0].joint_indices = glm::ivec4(317, 0, 0, 0);
  skin_data.influences[0].weights = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);

  eastl::vector<Mat4> gpu_palette;
  buildGpuBonePalette(skeleton, skin_data, gpu_palette);
  expect_true("palette keeps 318 joint slots", gpu_palette.size() == 318);

  const Mat4 expected =
      skeleton.getBoneGlobalPoseMatrix(0) * skeleton.getBoneInverseBind(0);
  expect_true("joint 317 stays in the palette",
              mat4_near(gpu_palette[317], expected));

  eastl::vector<MeshVertex> vertices(1);
  vertices[0].position = Vec3(0.0f, 0.0f, 0.0f);
  eastl::vector<Vec3> skinned;
  applyGpuReferenceSkinning(skeleton, skin_data, vertices, skinned);
  expect_true("joint 317 skins the vertex",
              skinned.size() == 1 && std::fabs(skinned[0].y - 5.0f) < 1e-4f);
}

void pack_skinned_vertices_preserves_influences() {
  using namespace Blunder;

  Asset::Meta meta;
  eastl::vector<MeshVertex> vertices(1);
  vertices[0].position = Vec3(1.0f, 2.0f, 3.0f);
  vertices[0].color = glm::vec4(0.2f, 0.4f, 0.6f, 0.8f);
  MeshSkinData skin_data;
  skin_data.joint_to_bone = {0, 1};
  skin_data.influences.push_back({});
  skin_data.influences[0].joint_indices = glm::ivec4(0, 1, 0, 0);
  skin_data.influences[0].weights = glm::vec4(0.6f, 0.4f, 0.0f, 0.0f);

  MeshAsset mesh(meta, vertices, {}, {}, nullptr, skin_data, true);
  eastl::vector<SkinnedMeshVertex> packed;
  packSkinnedMeshVertices(mesh, packed);

  expect_true("packed vertex count", packed.size() == 1);
  expect_true("packed position preserved",
              packed[0].position.x == 1.0f && packed[0].position.y == 2.0f);
  expect_true("packed joint indices",
              packed[0].joint_indices.x == 0.0f &&
                  packed[0].joint_indices.y == 1.0f);
  expect_true("packed weights", packed[0].weights.x == 0.6f);
  expect_true("packed COLOR_0", packed[0].color.z == 0.6f &&
                                    packed[0].color.w == 0.8f);
}

void palette_joint_columns_are_64_bytes() {
  using namespace Blunder;

  expect_true("mat4 is 64 bytes", sizeof(glm::mat4) == 64);
  expect_true("512 joints are 32 KiB",
              64u * k_max_gpu_skin_joints == 32768u);

  glm::mat4 joints[2]{};
  joints[1] = glm::translate(glm::mat4(1.0f), glm::vec3(9.0f, 8.0f, 7.0f));
  const float* floats = &joints[0][0][0];
  // Joint 1 starts at float 16. GLM translation is column 3 (floats 12..14 of
  // that joint), not row 3 (which a transposed upload would use).
  expect_true("joint 1 column 3 x", std::fabs(floats[16 + 12] - 9.0f) < 1e-5f);
  expect_true("joint 1 column 3 y", std::fabs(floats[16 + 13] - 8.0f) < 1e-5f);
  expect_true("joint 1 column 3 z", std::fabs(floats[16 + 14] - 7.0f) < 1e-5f);
  expect_true("joint 1 not transposed into row 3",
              std::fabs(floats[16 + 3] - 9.0f) > 1.0f);
}

void palette_column_blend_matches_glm_mul() {
  using namespace Blunder;

  glm::mat4 joint = glm::translate(glm::mat4(1.0f), glm::vec3(2.0f, 3.0f, 4.0f));
  joint[0] = glm::vec4(0.5f, 0.1f, 0.0f, 0.0f);
  joint[1] = glm::vec4(0.0f, 0.8f, 0.2f, 0.0f);
  joint[2] = glm::vec4(0.1f, 0.0f, 0.9f, 0.0f);
  const glm::vec4 p(1.0f, 2.0f, 3.0f, 1.0f);
  const glm::vec4 expected = joint * p;
  const float* cols = &joint[0][0];
  const glm::vec4 blended =
      glm::vec4(cols[0], cols[1], cols[2], cols[3]) * p.x +
      glm::vec4(cols[4], cols[5], cols[6], cols[7]) * p.y +
      glm::vec4(cols[8], cols[9], cols[10], cols[11]) * p.z +
      glm::vec4(cols[12], cols[13], cols[14], cols[15]) * p.w;
  expect_true("column blend x", std::fabs(blended.x - expected.x) < 1e-5f);
  expect_true("column blend y", std::fabs(blended.y - expected.y) < 1e-5f);
  expect_true("column blend z", std::fabs(blended.z - expected.z) < 1e-5f);
  const glm::vec4 transposed = glm::transpose(joint) * p;
  expect_true("column blend is not the transposed mul",
              std::fabs(blended.x - transposed.x) > 0.1f);
}

}  // namespace

int main() {
  gpu_palette_matches_cpu_joint_matrix();
  cooked_final_flag_routes_gpu_path();
  high_joint_index_is_not_skipped();
  pack_skinned_vertices_preserves_influences();
  palette_joint_columns_are_64_bytes();
  palette_column_blend_matches_glm_mul();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
