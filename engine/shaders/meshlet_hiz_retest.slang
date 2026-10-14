#include "gpu_driven_common.slang"

// Second occlusion test. One thread per unique meshlet walks the late compact
// list and keeps instances that fail against the pyramid built from the early
// depth. In-place compact is safe: each unique meshlet owns its compact range.

[[vk::binding(0, 0)]]
ConstantBuffer<GpuDrivenHizRetestUniforms> ubo;

[[vk::binding(1, 0)]]
StructuredBuffer<GpuDrivenInstanceGpu> instances;

[[vk::binding(2, 0)]]
StructuredBuffer<GpuDrivenMeshletGpu> meshlets;

[[vk::binding(3, 0)]]
StructuredBuffer<uint> uniqueExpanded;

[[vk::binding(4, 0)]]
StructuredBuffer<uint> compactBases;

[[vk::binding(5, 0)]]
RWStructuredBuffer<uint> lateInstanceCounts;

[[vk::binding(6, 0)]]
RWStructuredBuffer<uint> lateCompactIds;

[[vk::binding(7, 0)]]
Texture2D<float> hizPyramid;

[[vk::binding(8, 0)]]
SamplerState hizSampler;

bool hizOccluded(float4 clip, float radiusWorld, float3 worldCenter)
{
    if (ubo.hizSize.w < 0.5 || clip.w <= 1e-6)
    {
        return false;
    }
    float3 toCenter = worldCenter - ubo.cameraPosition.xyz;
    float dist = length(toCenter);
    if (dist <= radiusWorld + 1e-3)
    {
        return false;
    }
    float3 ndc = clip.xyz / clip.w;
    float ndcRadius = (2.0 * radiusWorld) / clip.w;
    float2 aabbMin = ndc.xy - ndcRadius;
    float2 aabbMax = ndc.xy + ndcRadius;
    if (aabbMax.x < -1.0 || aabbMin.x > 1.0 || aabbMax.y < -1.0 || aabbMin.y > 1.0)
    {
        return false;
    }
    float2 uvMin = float2(aabbMin.x * 0.5 + 0.5, 1.0 - (aabbMax.y * 0.5 + 0.5));
    float2 uvMax = float2(aabbMax.x * 0.5 + 0.5, 1.0 - (aabbMin.y * 0.5 + 0.5));
    uvMin = saturate(uvMin);
    uvMax = saturate(uvMax);
    float2 sizeUv = max(uvMax - uvMin, float2(1.0 / max(ubo.hizSize.x, 1.0),
                                              1.0 / max(ubo.hizSize.y, 1.0)));
    float diameterPx = max(sizeUv.x * ubo.hizSize.x, sizeUv.y * ubo.hizSize.y);
    if (diameterPx > 64.0)
    {
        return false;
    }
    uint mipCount = uint(ubo.hizSize.z + 0.5);
    float mip = 0.0;
    if (mipCount > 1u && diameterPx > 1.0)
    {
        mip = min(ceil(log2(diameterPx)), float(mipCount - 1u));
    }
    float z0 = hizPyramid.SampleLevel(hizSampler, uvMin, mip);
    float z1 = hizPyramid.SampleLevel(hizSampler, float2(uvMax.x, uvMin.y), mip);
    float z2 = hizPyramid.SampleLevel(hizSampler, float2(uvMin.x, uvMax.y), mip);
    float z3 = hizPyramid.SampleLevel(hizSampler, uvMax, mip);
    float sampled = max(max(z0, z1), max(z2, z3));
    if (sampled <= 1e-4)
    {
        return false;
    }
    float3 nearestPt = worldCenter - toCenter * (radiusWorld / dist);
    float4 nearestClip = mul(ubo.viewProjection, float4(nearestPt, 1.0));
    float nearestZ = ndc.z;
    if (nearestClip.w > 1e-6)
    {
        nearestZ = nearestClip.z / nearestClip.w;
    }
    return nearestZ > sampled + 1e-4;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint uniqueIndex = id.x;
    if (uniqueIndex >= ubo.uniqueCount)
    {
        return;
    }
    uint lateN = lateInstanceCounts[uniqueIndex];
    uint base = compactBases[uniqueIndex];
    uint expanded = uniqueExpanded[uniqueIndex];
    GpuDrivenMeshletGpu proto = meshlets[expanded];
    uint kept = 0u;
    for (uint i = 0u; i < lateN; ++i)
    {
        uint instId = lateCompactIds[base + i];
        GpuDrivenInstanceGpu inst = instances[instId];
        float3 scaleX = mul((float3x3)inst.world, float3(1.0, 0.0, 0.0));
        float3 scaleY = mul((float3x3)inst.world, float3(0.0, 1.0, 0.0));
        float3 scaleZ = mul((float3x3)inst.world, float3(0.0, 0.0, 1.0));
        float maxScale = max(max(length(scaleX), length(scaleY)), length(scaleZ));
        float radius = proto.sphere.w * max(maxScale, 1e-6);
        float3 worldCenter = mul(inst.world, float4(proto.sphere.xyz, 1.0)).xyz;
        float4 clip = mul(ubo.viewProjection, float4(worldCenter, 1.0));
        if (!hizOccluded(clip, radius, worldCenter))
        {
            lateCompactIds[base + kept] = instId;
            ++kept;
        }
    }
    lateInstanceCounts[uniqueIndex] = kept;
}
