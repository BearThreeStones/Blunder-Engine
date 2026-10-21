#pragma once

#include "EASTL/vector.h"

#include "runtime/core/object/skeleton.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/mesh_skin_data.h"

namespace Blunder {

/// Max joint matrices in the GPU skinning storage buffer
/// (512 × 64 B = 32 KiB, uploaded as 2048 float4 columns). Covers Chocomel
/// 318 / Pinda 215. Not a UBO. Do not bind as StructuredBuffer<float4x4>.
/// Shaders must blend those columns (c0*px+c1*py+c2*pz+c3*pw). Building a
/// float4x4 from the columns transposes under SPIR-V and tears the mesh.
constexpr uint32_t k_max_gpu_skin_joints = 512;

/// Cooked Final with skin payload → GPU skinning; Intermediate-only → CPU Fast Path.
inline bool shouldUseGpuSkinning(const MeshAsset& mesh_asset) {
  return mesh_asset.hasCookedFinalSkin();
}

/// Joint palette: global_pose * inverse_bind per glTF joint slot (matches CPU path).
void buildGpuBonePalette(const Skeleton& skeleton, const MeshSkinData& skin_data,
                         eastl::vector<Mat4>& out_joint_matrices);

/// Pack bind-pose vertices with per-vertex joint indices/weights for GPU skinning.
void packSkinnedMeshVertices(const MeshAsset& mesh_asset,
                             eastl::vector<SkinnedMeshVertex>& out_vertices);

/// CPU mirror of `skinPoint` in gpu_skin_palette.slang (positions only).
void applyGpuReferenceSkinning(const Skeleton& skeleton, const MeshSkinData& skin_data,
                               const eastl::vector<MeshVertex>& bind_vertices,
                               eastl::vector<Vec3>& out_positions);

}  // namespace Blunder
