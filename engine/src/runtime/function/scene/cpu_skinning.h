#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include "EASTL/vector.h"

#include "runtime/core/object/skeleton.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/mesh_skin_data.h"

namespace Blunder {

class JobSystem;

inline constexpr uint32_t k_cpu_skinning_parallel_min_grain = 256u;

/// Deform bind-pose vertices with the current Skeleton pose (CPU linear blend
/// skinning). Parallelizes across vertices when `job_system` is non-null and
/// vertex count >= 2 * k_cpu_skinning_parallel_min_grain.
BLUNDER_CORE_API void applyCpuSkinning(const Skeleton& skeleton, const MeshSkinData& skin_data,
                      const eastl::vector<MeshVertex>& bind_vertices,
                      eastl::vector<MeshVertex>& out_vertices,
                      JobSystem* job_system = nullptr);

}  // namespace Blunder
