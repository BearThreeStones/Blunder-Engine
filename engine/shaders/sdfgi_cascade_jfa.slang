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
    if (id.x >= res || id.y >= res || id.z >= res)
    {
        return;
    }

    uint triCount = push.gridParams.y;
    int step = max(int(push.gridParams.z), 1);
    float3 origin = push.originCell.xyz;
    float cellSize = push.originCell.w;
    float3 p = sdfgiVoxelWorldCenter(id, origin, cellSize);
    float tieEps = cellSize * 1e-3;

    uint bestTri = kSdfgiEmptyVoxel;
    float bestDist = 1e30;
    float bestAlign = -1.0;
    uint prevCand = kSdfgiEmptyVoxel;

    int maxCoord = int(res) - 1;
    for (int dz = -1; dz <= 1; ++dz)
    {
        int nz = int(id.z) + dz * step;
        if (nz < 0 || nz > maxCoord)
        {
            continue;
        }
        for (int dy = -1; dy <= 1; ++dy)
        {
            int ny = int(id.y) + dy * step;
            if (ny < 0 || ny > maxCoord)
            {
                continue;
            }
            for (int dx = -1; dx <= 1; ++dx)
            {
                int nx = int(id.x) + dx * step;
                if (nx < 0 || nx > maxCoord)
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

    jfaDst[sdfgiVoxelIndex(id, res)] = bestTri;
}
