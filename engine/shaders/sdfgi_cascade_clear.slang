#include "sdfgi_cascade_common.slang"

[[vk::push_constant]]
ConstantBuffer<SdfgiCascadePushData> push;

[[vk::binding(0, 0)]]
RWStructuredBuffer<uint> jfaBufA;

[shader("compute")]
[numthreads(4, 4, 4)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint res = push.gridParams.x;
    int iRes = int(res);
    int3 rMin = clamp(push.regionMin.xyz, int3(0, 0, 0), int3(iRes, iRes, iRes));
    int3 rMax = clamp(push.regionMax.xyz, int3(0, 0, 0), int3(iRes, iRes, iRes));
    int3 coord = rMin + int3(id);
    if (any(coord >= rMax))
    {
        return;
    }
    jfaBufA[sdfgiVoxelIndex(uint3(coord), res)] = kSdfgiEmptyVoxel;
}
