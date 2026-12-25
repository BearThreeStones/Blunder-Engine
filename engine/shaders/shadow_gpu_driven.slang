#include "gpu_driven_common.slang"

struct ShadowUniformData
{
    float4x4 model;
    float4x4 lightView;
    float4x4 lightProjection;
};

[[vk::binding(0, 0)]]
ConstantBuffer<ShadowUniformData> ubo;

[[vk::binding(1, 0)]]
StructuredBuffer<GpuDrivenInstanceGpu> instances;

[[vk::binding(2, 0)]]
StructuredBuffer<uint> compactIds;

[[vk::binding(0, 1)]]
Texture2D<float4> bindlessTextures[];

[[vk::binding(1, 1)]]
SamplerState bindlessSamplers[];

struct VertexInput
{
    [[vk::location(0)]]
    float3 inPosition;
    [[vk::location(1)]]
    float3 inNormal;
    [[vk::location(2)]]
    float2 inUv;
};

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]]
    float2 uv;
    [[vk::location(1)]]
    nointerpolation uint instanceId;
};

[shader("vertex")]
VertexOutput vertexMain(VertexInput input, uint instanceId : SV_VulkanInstanceID)
{
    uint instIndex = compactIds[instanceId];
    GpuDrivenInstanceGpu inst = instances[instIndex];
    VertexOutput output;
    float4 worldPos = mul(inst.world, float4(input.inPosition, 1.0));
    float4 lightViewPos = mul(ubo.lightView, worldPos);
    output.sv_position = mul(ubo.lightProjection, lightViewPos);
    output.uv = input.inUv;
    output.instanceId = instIndex;
    return output;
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
