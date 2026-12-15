#include "sdfgi_cascade_common.slang"

[[vk::push_constant]]
ConstantBuffer<SdfgiCascadePushData> push;

[[vk::binding(0, 0)]]
StructuredBuffer<SdfgiTriangleGpu> triangles;

[[vk::binding(1, 0)]]
StructuredBuffer<uint> jfaSrc;

[[vk::binding(2, 0)]]
RWStructuredBuffer<uint> jfaDst;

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

    uint triCount = push.gridParams.y;
    int step = max(int(push.gridParams.z), 1);
    float3 origin = push.originCell.xyz;
    float cellSize = push.originCell.w;
    float3 p = sdfgiVoxelWorldCenter(uint3(coord), origin, cellSize);
    float tieEps = cellSize * 1e-3;

    uint bestTri = kSdfgiEmptyVoxel;
    float bestDist = 1e30;
    float bestAlign = -1.0;
    uint prevCand = kSdfgiEmptyVoxel;

    for (int dz = -1; dz <= 1; ++dz)
    {
        int nz = coord.z + dz * step;
        if (nz < rMin.z || nz >= rMax.z)
        {
            continue;
        }
        for (int dy = -1; dy <= 1; ++dy)
        {
            int ny = coord.y + dy * step;
            if (ny < rMin.y || ny >= rMax.y)
            {
                continue;
            }
            for (int dx = -1; dx <= 1; ++dx)
            {
                int nx = coord.x + dx * step;
                if (nx < rMin.x || nx >= rMax.x)
                {
                    continue;
                }
                uint raw = jfaSrc[sdfgiVoxelIndex(uint3(nx, ny, nz), res)];
                if (raw == kSdfgiEmptyVoxel)
                {
                    continue;
                }
                uint candTri = raw & kSdfgiTriIndexMask;
                if (candTri >= triCount || candTri == bestTri || candTri == prevCand)
                {
                    continue;
                }
                prevCand = candTri;

                SdfgiTriangleGpu tri = triangles[candTri];
                float3 v0 = tri.v0AlbedoR.xyz;
                float3 v1 = tri.v1AlbedoG.xyz;
                float3 v2 = tri.v2AlbedoB.xyz;
                float3 q = sdfgiClosestPointOnTriangle(p, v0, v1, v2);
                float3 diff = p - q;
                float dist = length(diff);
                float align = (dist > 1e-6) ? abs(dot(diff / dist, tri.normalPad.xyz)) : 1.0;

                bool strictlyCloser = (dist + tieEps) < bestDist;
                bool tieBetterNormal = (abs(dist - bestDist) <= tieEps) && (align > bestAlign);
                if (bestTri == kSdfgiEmptyVoxel || strictlyCloser || tieBetterNormal)
                {
                    bestDist = dist;
                    bestAlign = align;
                    bestTri = candTri;
                }
            }
        }
    }

    jfaDst[sdfgiVoxelIndex(uint3(coord), res)] = bestTri;
}
