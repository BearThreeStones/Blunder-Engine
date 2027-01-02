#include "runtime/core/math/coordinate_system.h"
#include "runtime/core/object/animation_sampler.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/function/scene/cpu_skinning.h"
#include "runtime/function/scene/gpu_skinning.h"
#include "runtime/function/scene/skeleton_from_gltf.h"
#include "runtime/resource/asset/asset_yaml.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/mesh_skin_data.h"
#include "runtime/resource/asset_manager/asset_manager_gltf.h"

#include <cgltf.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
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
  const char* force_cpu = std::getenv("BLUNDER_FORCE_CPU_SKIN");
  const char* force_gpu = std::getenv("BLUNDER_FORCE_GPU_SKIN");
  const bool cpu_opt_in =
      (force_cpu != nullptr && force_cpu[0] != '\0' && force_cpu[0] != '0') ||
      (force_gpu != nullptr && force_gpu[0] == '0' && force_gpu[1] == '\0');
  if (cpu_opt_in) {
    expect_true("CPU fallback env routes cooked skin to cpu path",
                !shouldUseGpuSkinning(cooked));
  } else {
    expect_true("cooked final skin routes to gpu path by default",
                shouldUseGpuSkinning(cooked));
  }

  MeshAsset intermediate(meta, {}, {}, {}, nullptr, skin_data, false);
  expect_true("intermediate skin stays on cpu path",
              !shouldUseGpuSkinning(intermediate));
}

void high_joint_index_is_not_skipped() {
  using namespace Blunder;

  expect_true("gpu skin joint cap covers 318+ joint rig",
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

float mat4_max_abs_delta(const Blunder::Mat4& a, const Blunder::Mat4& b) {
  float max_off = 0.0f;
  for (int column = 0; column < 4; ++column) {
    for (int row = 0; row < 4; ++row) {
      max_off = std::max(max_off, std::fabs(a[column][row] - b[column][row]));
    }
  }
  return max_off;
}

Blunder::Mat4 trsToMatrix(const Blunder::BoneTransform& transform) {
  const Blunder::Mat4 translation =
      glm::translate(Blunder::Mat4(1.0f), transform.translation);
  const Blunder::Mat4 rotation = glm::mat4_cast(transform.rotation);
  const Blunder::Mat4 scale = glm::scale(Blunder::Mat4(1.0f), transform.scale);
  return translation * rotation * scale;
}

void clipStyleNodeLocal(const cgltf_node* node, Blunder::BoneTransform& out) {
  using namespace Blunder;
  Vec3 translation_gltf(0.0f);
  Quat rotation_gltf = glm::identity<Quat>();
  Vec3 scale_gltf(1.0f);
  if (node != nullptr) {
    if (node->has_translation) {
      translation_gltf = Vec3(node->translation[0], node->translation[1],
                              node->translation[2]);
    }
    if (node->has_rotation) {
      rotation_gltf = Quat(node->rotation[3], node->rotation[0],
                           node->rotation[1], node->rotation[2]);
    }
    if (node->has_scale) {
      scale_gltf = Vec3(node->scale[0], node->scale[1], node->scale[2]);
    }
  }
  out.translation = transformPointGltfToEngine(translation_gltf);
  out.rotation = transformRotationGltfToEngine(rotation_gltf);
  out.scale = transformScaleGltfToEngine(scale_gltf);
}

void skinned_test_rig_rest_identity() {
  using namespace Blunder;

  const std::string model_path =
      (std::filesystem::path(BLUNDER_REPO_ROOT) /
       "engine/Resources/Fixtures/skinned_test_rig/skinned_test_rig.gltf")
          .generic_string();
  const char* path = model_path.c_str();
  cgltf_options options{};
  cgltf_data* data = nullptr;
  const cgltf_result parse_result = cgltf_parse_file(&options, path, &data);
  expect_true("skinned_test_rig gltf parsed",
              parse_result == cgltf_result_success && data != nullptr);
  if (parse_result != cgltf_result_success || data == nullptr) {
    return;
  }
  const cgltf_result buffer_result = cgltf_load_buffers(&options, data, path);
  expect_true("skinned_test_rig buffers and skins loaded",
              buffer_result == cgltf_result_success && data->skins_count > 0);
  if (buffer_result != cgltf_result_success || data->skins_count == 0) {
    cgltf_free(data);
    return;
  }

  Skeleton skeleton;
  populateSkeletonFromSkin(&data->skins[0], skeleton);
  expect_true("skinned_test_rig has bones within gpu cap",
              skeleton.getBoneCount() > 0 &&
                  skeleton.getBoneCount() <= k_max_gpu_skin_joints);

  // skinned_test_rig.gltf places Hips at glTF (0, 1, 0) and bakes both inverse
  // bind matrices with glTF translation (-0.5, -1, 0), so rest skinning yields
  // an exact (-0.5, 0, 0) translation in engine space (and matches global * IBM).
  const Mat4 expected_rest =
      glm::translate(Mat4(1.0f), Vec3(-0.5f, 0.0f, 0.0f));
  float max_off = 0.0f;
  float max_consistency_off = 0.0f;
  for (size_t i = 0; i < skeleton.getBoneCount(); ++i) {
    const Mat4 skin = skeleton.getBoneSkinMatrix(i);
    const Mat4 expected_skin =
        skeleton.getBoneGlobalPoseMatrix(i) * skeleton.getBoneInverseBind(i);
    max_off = std::max(max_off, mat4_max_abs_delta(skin, expected_rest));
    max_consistency_off =
        std::max(max_consistency_off, mat4_max_abs_delta(skin, expected_skin));
  }
  expect_true("skinned_test_rig rest palette matches expected rest bind",
              max_off < 1e-4f);
  expect_true("skinned_test_rig skin matrix matches global * IBM",
              max_consistency_off < 1e-4f);
  cgltf_free(data);
}

void external_rig_rest_identity() {
  using namespace Blunder;

  const char* env_gltf = std::getenv("BLUNDER_SKINNING_BENCH_GLTF");
  if (env_gltf == nullptr || env_gltf[0] == '\0') {
    std::fprintf(stdout,
                 "SKIP external rig rest identity (set BLUNDER_SKINNING_BENCH_GLTF)\n");
    return;
  }
  const std::string model_path(env_gltf);
  const char* path = model_path.c_str();
  cgltf_options options{};
  cgltf_data* data = nullptr;
  const cgltf_result parse_result = cgltf_parse_file(&options, path, &data);
  if (parse_result != cgltf_result_success || data == nullptr) {
    std::fprintf(stdout,
                 "SKIP external rig rest identity (missing or parse %d: %s)\n",
                 static_cast<int>(parse_result), path);
    return;
  }
  const cgltf_result buffer_result = cgltf_load_buffers(&options, data, path);
  if (buffer_result != cgltf_result_success || data->skins_count == 0) {
    std::fprintf(stderr, "FAIL external rig load_buffers/skins\n");
    ++g_failures;
    cgltf_free(data);
    return;
  }

  cgltf_skin* skin = &data->skins[0];
  Skeleton skeleton;
  populateSkeletonFromSkin(skin, skeleton);
  expect_true("external rig skin joint count within gpu cap",
              skin->joints_count > 0 &&
                  skeleton.getBoneCount() <= k_max_gpu_skin_joints);

  float max_off = 0.0f;
  size_t worst = 0;
  for (size_t i = 0; i < skeleton.getBoneCount(); ++i) {
    const float off =
        mat4_max_abs_delta(skeleton.getBoneSkinMatrix(i), Mat4(1.0f));
    if (off > max_off) {
      max_off = off;
      worst = i;
    }
  }
  std::fprintf(stderr,
               "external rig rest max_off_identity=%.6f worst=%s idx=%zu\n",
               max_off, skeleton.getBoneName(worst).c_str(), worst);

  const int hips = skeleton.findBoneIndex("hips");
  const int head = skeleton.findBoneIndex("DEF-head");
  const int body = skeleton.findBoneIndex("body");
  auto dump_bone = [&](const char* label, int index) {
    if (index < 0) {
      std::fprintf(stderr, "external rig %s missing\n", label);
      return;
    }
    const BoneTransform rest = skeleton.getBoneRestLocal(static_cast<size_t>(index));
    const Mat4 skin_m = skeleton.getBoneSkinMatrix(static_cast<size_t>(index));
    std::fprintf(stderr,
                 "external rig %s rest T=(%.5f,%.5f,%.5f) Qxyzw=(%.5f,%.5f,%.5f,%.5f) "
                 "S=(%.5f,%.5f,%.5f) skin_off=%.6f parent=%d\n",
                 label, rest.translation.x, rest.translation.y, rest.translation.z,
                 rest.rotation.x, rest.rotation.y, rest.rotation.z, rest.rotation.w,
                 rest.scale.x, rest.scale.y, rest.scale.z,
                 mat4_max_abs_delta(skin_m, Mat4(1.0f)),
                 skeleton.getParentIndex(static_cast<size_t>(index)));
  };
  dump_bone("hips", hips);
  dump_bone("body", body);
  dump_bone("DEF-head", head);

  float max_trs_vs_decompose = 0.0f;
  const char* trs_worst_name = "";
  for (cgltf_size joint_index = 0; joint_index < skin->joints_count;
       ++joint_index) {
    const cgltf_node* node = skin->joints[joint_index];
    if (node == nullptr) {
      continue;
    }
    BoneTransform clip_style{};
    clipStyleNodeLocal(node, clip_style);
    Vec3 decomposed_t{};
    Quat decomposed_r = glm::identity<Quat>();
    Vec3 decomposed_s(1.0f);
    decomposeCgltfNodeLocal(node, decomposed_t, decomposed_r, decomposed_s);
    BoneTransform decomposed;
    decomposed.translation = decomposed_t;
    decomposed.rotation = decomposed_r;
    decomposed.scale = decomposed_s;
    const float off =
        mat4_max_abs_delta(trsToMatrix(clip_style), trsToMatrix(decomposed));
    if (off > max_trs_vs_decompose) {
      max_trs_vs_decompose = off;
      trs_worst_name = node->name != nullptr ? node->name : "";
    }
  }
  std::fprintf(stderr, "external rig clip-style vs decompose max_off=%.6f worst=%s\n",
               max_trs_vs_decompose, trs_worst_name);

  Skeleton rest_ibm = skeleton;
  rest_ibm.rebuildInverseBindsFromRest();
  rest_ibm.resetPoseToRest();
  rest_ibm.rebuildPoseBuffers();
  float rest_ibm_off = 0.0f;
  for (size_t i = 0; i < rest_ibm.getBoneCount(); ++i) {
    rest_ibm_off = std::max(
        rest_ibm_off,
        mat4_max_abs_delta(rest_ibm.getBoneSkinMatrix(i), Mat4(1.0f)));
  }
  std::fprintf(stderr, "external rig rest-derived IBM max_off_identity=%.6f\n",
               rest_ibm_off);

  const char* target_mesh_name = std::getenv("BLUNDER_SKINNING_BENCH_MESH");
  cgltf_mesh* target_mesh = nullptr;
  for (cgltf_size i = 0; i < data->meshes_count; ++i) {
    if (target_mesh_name != nullptr && target_mesh_name[0] != '\0') {
      if (data->meshes[i].name != nullptr &&
          std::strcmp(data->meshes[i].name, target_mesh_name) == 0) {
        target_mesh = &data->meshes[i];
        break;
      }
    } else if (data->meshes[i].primitives_count > 0) {
      target_mesh = &data->meshes[i];
      break;
    }
  }
  if (target_mesh != nullptr && target_mesh->primitives_count > 0) {
    eastl::vector<MeshVertex> bind_vertices;
    eastl::vector<uint32_t> indices;
    expect_true("read external rig mesh",
                readGltfPrimitiveGeometry(target_mesh->primitives[0], bind_vertices,
                                          indices));
    MeshSkinData skin_data;
    const cgltf_primitive& primitive = target_mesh->primitives[0];
    const cgltf_attribute* joints_attribute = nullptr;
    const cgltf_attribute* weights_attribute = nullptr;
    for (cgltf_size a = 0; a < primitive.attributes_count; ++a) {
      if (primitive.attributes[a].type == cgltf_attribute_type_joints &&
          primitive.attributes[a].index == 0) {
        joints_attribute = &primitive.attributes[a];
      }
      if (primitive.attributes[a].type == cgltf_attribute_type_weights &&
          primitive.attributes[a].index == 0) {
        weights_attribute = &primitive.attributes[a];
      }
    }
    if (joints_attribute != nullptr && weights_attribute != nullptr) {
      skin_data.influences.resize(bind_vertices.size());
      for (size_t v = 0; v < bind_vertices.size(); ++v) {
        cgltf_uint joint_values[4] = {0, 0, 0, 0};
        cgltf_accessor_read_uint(joints_attribute->data, v, joint_values, 4);
        float weight_values[4] = {0, 0, 0, 0};
        cgltf_accessor_read_float(weights_attribute->data, v, weight_values, 4);
        for (int c = 0; c < 4; ++c) {
          skin_data.influences[v].joint_indices[c] =
              static_cast<int>(joint_values[c]);
          skin_data.influences[v].weights[c] = weight_values[c];
        }
      }
      skin_data.joint_to_bone.resize(static_cast<size_t>(skin->joints_count));
      for (size_t j = 0; j < skin_data.joint_to_bone.size(); ++j) {
        skin_data.joint_to_bone[j] = static_cast<int>(j);
      }

      eastl::vector<MeshVertex> skinned;
      applyCpuSkinning(skeleton, skin_data, bind_vertices, skinned);
      float max_delta = 0.0f;
      size_t worst_v = 0;
      for (size_t v = 0; v < bind_vertices.size() && v < skinned.size(); ++v) {
        const Vec3 d = skinned[v].position - bind_vertices[v].position;
        const float len = glm::length(d);
        if (len > max_delta) {
          max_delta = len;
          worst_v = v;
        }
      }
      std::fprintf(stderr,
                   "external rig mesh CPU rest vs bind max_delta=%.5f v=%zu bind=(%.3f,"
                   "%.3f,%.3f) skinned=(%.3f,%.3f,%.3f) n=%zu\n",
                   max_delta, worst_v, bind_vertices[worst_v].position.x,
                   bind_vertices[worst_v].position.y,
                   bind_vertices[worst_v].position.z,
                   skinned.empty() ? 0.0f : skinned[worst_v].position.x,
                   skinned.empty() ? 0.0f : skinned[worst_v].position.y,
                   skinned.empty() ? 0.0f : skinned[worst_v].position.z,
                   bind_vertices.size());
      expect_true("external rig mesh rest skin stays near bind", max_delta < 0.05f);

      auto aabb_extent = [](const eastl::vector<MeshVertex>& verts) {
        if (verts.empty()) {
          return 0.0f;
        }
        Vec3 mn = verts[0].position;
        Vec3 mx = verts[0].position;
        for (const MeshVertex& v : verts) {
          mn = glm::min(mn, v.position);
          mx = glm::max(mx, v.position);
        }
        return glm::length(mx - mn);
      };
      const float bind_extent = aabb_extent(bind_vertices);

      auto report_pose = [&](const char* label, Skeleton& posed) {
        posed.rebuildPoseBuffers();
        float palette_off = 0.0f;
        for (size_t i = 0; i < posed.getBoneCount(); ++i) {
          palette_off = std::max(
              palette_off,
              mat4_max_abs_delta(posed.getBoneSkinMatrix(i), Mat4(1.0f)));
        }
        eastl::vector<MeshVertex> posed_verts;
        applyCpuSkinning(posed, skin_data, bind_vertices, posed_verts);
        float pose_delta = 0.0f;
        size_t pose_worst = 0;
        for (size_t v = 0; v < bind_vertices.size() && v < posed_verts.size();
             ++v) {
          const float len =
              glm::length(posed_verts[v].position - bind_vertices[v].position);
          if (len > pose_delta) {
            pose_delta = len;
            pose_worst = v;
          }
        }
        std::fprintf(stderr,
                     "external rig %s palette_off=%.5f mesh_delta=%.5f extent=%.5f "
                     "bind_extent=%.5f worst=(%.3f,%.3f,%.3f)\n",
                     label, palette_off, pose_delta, aabb_extent(posed_verts),
                     bind_extent,
                     posed_verts.empty() ? 0.0f : posed_verts[pose_worst].position.x,
                     posed_verts.empty() ? 0.0f : posed_verts[pose_worst].position.y,
                     posed_verts.empty() ? 0.0f : posed_verts[pose_worst].position.z);
      };

      auto convert_clip = [](AnimationClipData& clip) {
        for (AnimationTrack& track : clip.tracks) {
          for (AnimationKeyframe& key : track.keys) {
            if (track.channel == AnimationChannel::Translation &&
                key.value.size() >= 3) {
              const Vec3 engine = transformPointGltfToEngine(
                  Vec3(key.value[0], key.value[1], key.value[2]));
              key.value[0] = engine.x;
              key.value[1] = engine.y;
              key.value[2] = engine.z;
            } else if (track.channel == AnimationChannel::Rotation &&
                       key.value.size() >= 4) {
              const Quat engine = transformRotationGltfToEngine(
                  Quat(key.value[3], key.value[0], key.value[1], key.value[2]));
              key.value[0] = engine.x;
              key.value[1] = engine.y;
              key.value[2] = engine.z;
              key.value[3] = engine.w;
            } else if (track.channel == AnimationChannel::Scale &&
                       key.value.size() >= 3) {
              const Vec3 engine = transformScaleGltfToEngine(
                  Vec3(key.value[0], key.value[1], key.value[2]));
              key.value[0] = engine.x;
              key.value[1] = engine.y;
              key.value[2] = engine.z;
            }
          }
        }
      };

      auto load_clip = [](const char* clip_path, AnimationClipData& clip) -> bool {
        std::ifstream in(clip_path, std::ios::binary);
        if (!in) {
          std::fprintf(stderr, "skip clip %s (open)\n", clip_path);
          return false;
        }
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        const eastl::string yaml(text.c_str(), static_cast<uint32_t>(text.size()));
        return AssetYaml::parseAnimationClipData(yaml, clip);
      };

      const char* env_anim_dir = std::getenv("BLUNDER_SKINNING_BENCH_ANIM_DIR");
      if (env_anim_dir != nullptr && env_anim_dir[0] != '\0') {
        const std::filesystem::path anim_dir(env_anim_dir);
        AnimationClipData idle;
        if (load_clip((anim_dir / "idle.anim.yaml").generic_string().c_str(),
                      idle)) {
          convert_clip(idle);
          sampleClipOntoSkeleton(skeleton, idle, 0.0f);
          report_pose("idle t=0 converted", skeleton);
        }
        AnimationClipData walk;
        if (load_clip((anim_dir / "walk.anim.yaml").generic_string().c_str(),
                      walk)) {
          convert_clip(walk);
          sampleClipOntoSkeleton(skeleton, walk, 0.2f);
          report_pose("walk t=0.2 converted", skeleton);
          AnimationClipData walk_raw;
          if (load_clip((anim_dir / "walk.anim.yaml").generic_string().c_str(),
                        walk_raw)) {
            sampleClipOntoSkeleton(skeleton, walk_raw, 0.2f);
            report_pose("walk t=0.2 UNCONVERTED", skeleton);
          }
        }
      }
    }
  }

  expect_true("external rig rest palette near identity", max_off < 0.05f);
  cgltf_free(data);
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
  skinned_test_rig_rest_identity();
  external_rig_rest_identity();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
