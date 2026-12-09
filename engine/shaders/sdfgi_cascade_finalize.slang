#include "sdfgi_cascade_common.slang"

[[vk::push_constant]]
ConstantBuffer<SdfgiCascadePushData> push;

[[vk::binding(0, 0)]]
StructuredBuffer<SdfgiTriangleGpu> triangles;

[[vk::binding(1, 0)]]
StructuredBuffer<uint> jfaFinal;

[[vk::binding(2, 0)]]
RWTexture3D<float4> cascadeVolume;

[shader("compute")]
[numthreads(4, 4, 4)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint res = push.gridParams.x;
    int iRes = int(res);
    int3 rMin = clamp(push.regionMin.xyz, int3(0, 0, 0), int3(iRes, iRes, iRes));
    int3 rMax = clamp(push.regionMax.xyz, int3(0, 0, 0), int3(iRes, iRes, iRes));
    int3 ic = rMin + int3(id);
    if (any(ic >= rMax))
    {
        return;
    }

    // Step 5 cascade scroll: keep preserved overlap voxels untouched and only
    // write the newly exposed slab.
    if (push.preserveMin.w != 0)
    {
        if (all(ic >= push.preserveMin.xyz) && all(ic < push.preserveMax.xyz))
        {
            return;
        }
    }

    uint3 coord = uint3(ic);
    float3 origin = push.originCell.xyz;
    float cellSize = push.originCell.w;
    float extent = cellSize * float(res);
    float maxDist = extent * 1.7320508;

    uint raw = jfaFinal[sdfgiVoxelIndex(coord, res)];
    uint triCount = push.gridParams.y;
    if (raw == kSdfgiEmptyVoxel)
    {
        cascadeVolume[coord] = float4(0.0, 0.0, 0.0, maxDist);
        return;
    }

    uint bestTri = raw & kSdfgiTriIndexMask;
    if (bestTri >= triCount)
    {
        cascadeVolume[coord] = float4(0.0, 0.0, 0.0, maxDist);
        return;
    }

    SdfgiTriangleGpu tri = triangles[bestTri];
    float3 p = sdfgiVoxelWorldCenter(coord, origin, cellSize);
    float3 q = sdfgiClosestPointOnTriangle(p, tri.v0AlbedoR.xyz, tri.v1AlbedoG.xyz, tri.v2AlbedoB.xyz);
    float3 diff = p - q;
    float unsignedDist = length(diff);
    float signedDist = unsignedDist;
    if (unsignedDist < 1e-5)
    {
        signedDist = 0.0;
    }
    else if (dot(diff, tri.normalPad.xyz) < 0.0)
    {
        signedDist = -unsignedDist;
    }

    float3 albedo = float3(tri.v0AlbedoR.w, tri.v1AlbedoG.w, tri.v2AlbedoB.w);
    cascadeVolume[coord] = float4(albedo, signedDist);
}
