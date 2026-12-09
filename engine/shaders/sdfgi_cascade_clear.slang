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
    if (id.x >= res || id.y >= res || id.z >= res)
    {
        return;
    }
    jfaBufA[sdfgiVoxelIndex(id, res)] = kSdfgiEmptyVoxel;
}
