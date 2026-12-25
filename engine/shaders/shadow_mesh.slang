#include "gpu_driven_common.slang"

struct ShadowMeshUniform
{
    float4x4 viewProjection;
    float4x4 cubeFaceVP[6];
    float4 lightPositionRange;
    uint mode;          // 0 VSM page, 1 point face, 2 spot, 3 layered cube
    uint layer;         // physical page or cube layer or spot slot
    uint faceMask;      // meshlet base for this instance
    uint meshletCount;
    uint4 linkCountPad;
    uint linkIds[16];
};

struct MeshPayload
{
    uint meshletIndex;
    uint compactFirst;
    uint layer;
};

[[vk::binding(0, 0)]]
ConstantBuffer<ShadowMeshUniform> ubo;

[[vk::binding(1, 0)]]
StructuredBuffer<GpuDrivenInstanceGpu> instances;

[[vk::binding(2, 0)]]
StructuredBuffer<GpuDrivenMeshletGpu> meshlets;

[[vk::binding(6, 0)]]
StructuredBuffer<DrawIndexedIndirectCommand> commands;

[[vk::binding(7, 0)]]
StructuredBuffer<uint> compactIds;

[[vk::binding(3, 0)]]
ByteAddressBuffer vertexBytes;

[[vk::binding(4, 0)]]
ByteAddressBuffer meshletVertices;

[[vk::binding(5, 0)]]
ByteAddressBuffer meshletTriangles;

[[vk::binding(0, 1)]]
Texture2D<float4> bindlessTextures[];

[[vk::binding(1, 1)]]
SamplerState bindlessSamplers[];

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]]
    float2 uv;
    [[vk::location(1)]]
    nointerpolation uint instanceId;
};

struct PrimitiveOutput
{
    uint layer : SV_RenderTargetArrayIndex;
};

float3 loadPosition(uint vertexIndex)
{
    return asfloat(vertexBytes.Load3(vertexIndex * kMeshVertexStride));
}

float2 loadUv(uint vertexIndex)
{
    return asfloat(vertexBytes.Load2(vertexIndex * kMeshVertexStride + kMeshVertexUvOffset));
}

uint loadMeshletVertex(uint offset)
{
    return meshletVertices.Load(offset * 4u);
}

uint loadTriangleByte(uint byteOffset)
{
    uint word = meshletTriangles.Load((byteOffset / 4u) * 4u);
    uint shift = (byteOffset & 3u) * 8u;
    return (word >> shift) & 0xffu;
}

float4x4 faceViewProjection(uint face)
{
    if (ubo.mode == 3u)
    {
        return ubo.cubeFaceVP[face];
    }
    return ubo.viewProjection;
}

[shader("amplification")]
[numthreads(1, 1, 1)]
void taskMain(uint3 dtid : SV_DispatchThreadID)
{
    // Same surviving-count contract as gbuffer_mesh.slang. Cull, compact, and
    // mesh-task indirect run before this draw, so dtid.x indexes packed
    // commands (0..surviving-1), not every caster meshlet.
    DrawIndexedIndirectCommand cmd = commands[dtid.x];
    MeshPayload payload;
    payload.meshletIndex = cmd.pad0;
    payload.compactFirst = cmd.firstInstance;
    payload.layer = ubo.layer;
    uint n = cmd.instanceCount;
    if (n == 0u)
    {
        DispatchMesh(0, 1, 1, payload);
        return;
    }
    if (n > 32768u)
    {
        n = 32768u;
    }
    DispatchMesh(n, 1, 1, payload);
}

[shader("mesh")]
[outputtopology("triangle")]
[numthreads(128, 1, 1)]
void meshMain(uint gtid : SV_GroupThreadID, uint3 gid : SV_GroupID,
              in payload MeshPayload payload, out vertices VertexOutput verts[64],
              out indices uint3 tris[124])
{
    GpuDrivenMeshletGpu meshlet = meshlets[payload.meshletIndex];
    uint vertCount = meshlet.vertexCount;
    uint triCount = meshlet.triangleCount;
    if (vertCount > 64u)
    {
        vertCount = 64u;
    }
    if (triCount > 124u)
    {
        triCount = 124u;
    }
    SetMeshOutputCounts(vertCount, triCount);
    uint instIndex = compactIds[payload.compactFirst + gid.x];
    GpuDrivenInstanceGpu inst = instances[instIndex];
    if (gtid < vertCount)
    {
        uint index = loadMeshletVertex(meshlet.vertexOffset + gtid);
        float3 pos = loadPosition(index);
        float4 worldPos = mul(inst.world, float4(pos, 1.0));
        verts[gtid].sv_position = mul(faceViewProjection(0), worldPos);
        verts[gtid].uv = loadUv(index);
        verts[gtid].instanceId = instIndex;
    }
    if (gtid < triCount)
    {
        uint base = meshlet.triangleOffset + gtid * 3u;
        tris[gtid] = uint3(loadTriangleByte(base), loadTriangleByte(base + 1u),
                           loadTriangleByte(base + 2u));
    }
}

[shader("mesh")]
[outputtopology("triangle")]
[numthreads(128, 1, 1)]
void meshMainLayered(uint gtid : SV_GroupThreadID, uint3 gid : SV_GroupID,
                     in payload MeshPayload payload,
                     out vertices VertexOutput verts[64],
                     out indices uint3 tris[124],
                     out primitives PrimitiveOutput prims[124])
{
    GpuDrivenMeshletGpu meshlet = meshlets[payload.meshletIndex];
    uint vertCount = meshlet.vertexCount;
    uint triCount = meshlet.triangleCount;
    if (vertCount > 64u)
    {
        vertCount = 64u;
    }
    if (triCount > 124u)
    {
        triCount = 124u;
    }
    SetMeshOutputCounts(vertCount, triCount);
    uint instIndex = compactIds[payload.compactFirst + gid.x];
    GpuDrivenInstanceGpu inst = instances[instIndex];
    if (gtid < vertCount)
    {
        uint index = loadMeshletVertex(meshlet.vertexOffset + gtid);
        float3 pos = loadPosition(index);
        float4 worldPos = mul(inst.world, float4(pos, 1.0));
        verts[gtid].sv_position = mul(faceViewProjection(payload.layer), worldPos);
        verts[gtid].uv = loadUv(index);
        verts[gtid].instanceId = instIndex;
    }
    if (gtid < triCount)
    {
        uint base = meshlet.triangleOffset + gtid * 3u;
        tris[gtid] = uint3(loadTriangleByte(base), loadTriangleByte(base + 1u),
                           loadTriangleByte(base + 2u));
        prims[gtid].layer = payload.layer;
    }
}

[shader("fragment")]
void fragmentMain(VertexOutput input)
{
    GpuDrivenInstanceGpu inst = instances[input.instanceId];
    if (inst.metallicRoughnessFactors.w > 0.5 &&
        inst.metallicRoughnessFactors.w < 1.5 &&
        inst.materialFlags.y > 0.5)
    {
        uint i = NonUniformResourceIndex(inst.bindlessTextureIndices.x);
        float alpha = bindlessTextures[i].Sample(bindlessSamplers[i], input.uv).a *
                      inst.baseColorFactor.a;
        clip(alpha - inst.metallicRoughnessFactors.z);
    }
}
