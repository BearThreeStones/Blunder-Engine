#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/vector.h"

#include "runtime/core/object/skeleton.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/mesh_skin_data.h"

namespace Blunder {

/// Max joint matrices in the GPU skinning storage buffer
/// (512 × 64 B = 32 KiB). Covers large character rigs (300+ joints). Not a UBO.
/// Shaders bind this as ByteAddressBuffer and Load4 at joint*64 + col*16,
/// then blend GLM columns (c0*px+c1*py+c2*pz+c3*pw).
constexpr uint32_t k_max_gpu_skin_joints = 512;

/// GPU skinning is the default for cooked Final skins.
/// BLUNDER_FORCE_CPU_SKIN=1 or BLUNDER_FORCE_GPU_SKIN=0 forces CPU fallback.
BLUNDER_CORE_API bool shouldUseGpuSkinning(const MeshAsset& mesh_asset);

/// Joint palette: global_pose * inverse_bind per glTF joint slot (matches CPU path).
BLUNDER_CORE_API void buildGpuBonePalette(const Skeleton& skeleton, const MeshSkinData& skin_data,
                         eastl::vector<Mat4>& out_joint_matrices);

/// Pack bind-pose vertices with per-vertex joint indices/weights for GPU skinning.
BLUNDER_CORE_API void packSkinnedMeshVertices(const MeshAsset& mesh_asset,
                             eastl::vector<SkinnedMeshVertex>& out_vertices);

/// CPU mirror of `skinPoint` in gpu_skin_palette.slang (positions only).
BLUNDER_CORE_API void applyGpuReferenceSkinning(const Skeleton& skeleton, const MeshSkinData& skin_data,
                               const eastl::vector<MeshVertex>& bind_vertices,
                               eastl::vector<Vec3>& out_positions);

}  // namespace Blunder
