#include "sdfgi_cascade_common.slang"

[[vk::push_constant]]
ConstantBuffer<SdfgiCascadePushData> push;

[[vk::binding(0, 0)]]
StructuredBuffer<SdfgiTriangleGpu> triangles;

[[vk::binding(1, 0)]]
RWStructuredBuffer<uint> jfaBufA;

[shader("compute")]
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint triIdx = id.x;
    uint triCount = push.gridParams.y;
    if (triIdx >= triCount || triIdx > kSdfgiTriIndexMask)
    {
        return;
    }

    uint res = push.gridParams.x;
    int iRes = int(res);
    int3 rMin = clamp(push.regionMin.xyz, int3(0, 0, 0), int3(iRes, iRes, iRes));
    int3 rMax = clamp(push.regionMax.xyz, int3(0, 0, 0), int3(iRes, iRes, iRes));
    if (any(rMin >= rMax))
    {
        return;
    }

    float3 origin = push.originCell.xyz;
    float cellSize = push.originCell.w;
    float band = cellSize * 1.5;

    SdfgiTriangleGpu tri = triangles[triIdx];
    float3 v0 = tri.v0AlbedoR.xyz;
    float3 v1 = tri.v1AlbedoG.xyz;
    float3 v2 = tri.v2AlbedoB.xyz;
    float3 normal = tri.normalPad.xyz;

    float3 triMin = min(v0, min(v1, v2)) - float3(band, band, band);
    float3 triMax = max(v0, max(v1, v2)) + float3(band, band, band);
    float3 regionWorldMin = origin + float3(rMin) * cellSize;
    float3 regionWorldMax = origin + float3(rMax) * cellSize;

    if (any(triMax < regionWorldMin) || any(triMin > regionWorldMax))
    {
        return;
    }

    int3 maxCoord = rMax - int3(1, 1, 1);
    int3 bMin = clamp(int3(floor((triMin - origin) / cellSize)), rMin, maxCoord);
    int3 bMax = clamp(int3(floor((triMax - origin) / cellSize)), rMin, maxCoord);

    float invBand = 1.0 / max(band, 1e-6);

    for (int z = bMin.z; z <= bMax.z; ++z)
    {
        for (int y = bMin.y; y <= bMax.y; ++y)
        {
            for (int x = bMin.x; x <= bMax.x; ++x)
            {
                float3 p = sdfgiVoxelWorldCenter(uint3(x, y, z), origin, cellSize);
                if (abs(dot(p - v0, normal)) > band)
                {
                    continue;
                }
                float3 q = sdfgiClosestPointOnTriangle(p, v0, v1, v2);
                float dist = length(p - q);
                if (dist <= band)
                {
                    uint qDist = min(uint(round(dist * invBand * 8190.0)), 8190u);
                    uint packed = (qDist << kSdfgiTriIndexBits) | (triIdx & kSdfgiTriIndexMask);
                    uint voxelIdx = sdfgiVoxelIndex(uint3(x, y, z), res);
                    InterlockedMin(jfaBufA[voxelIdx], packed);
                }
            }
        }
    }
}
