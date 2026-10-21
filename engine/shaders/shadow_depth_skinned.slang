#include "gpu_skin_palette.slang"

struct ShadowUniformData
{
    float4x4 model;
    float4x4 lightView;
    float4x4 lightProjection;
};

[[vk::binding(0, 0)]]
ConstantBuffer<ShadowUniformData> ubo;

[[vk::binding(1, 0)]]
StructuredBuffer<float4> bonePalette;

struct VertexInput
{
    [[vk::location(0)]]
    float3 inPosition;
    [[vk::location(1)]]
    float3 inNormal;
    [[vk::location(2)]]
    float2 inUv;
    [[vk::location(3)]]
    float4 inTangent;
    [[vk::location(4)]]
    float4 inJointIndices;
    [[vk::location(5)]]
    float4 inWeights;
};

struct VertexOutput
{
    float4 sv_position : SV_Position;
};

[shader("vertex")]
VertexOutput vertexMain(VertexInput input)
{
    VertexOutput output;
    int4 joints = skinJointIndicesFromFloat(input.inJointIndices);
    float4 skinnedPos = skinPoint(
        bonePalette, input.inWeights, joints, float4(input.inPosition, 1.0));
    float4 worldPos = mul(ubo.model, skinnedPos);
    float4 lightViewPos = mul(ubo.lightView, worldPos);
    output.sv_position = mul(ubo.lightProjection, lightViewPos);
    return output;
}

[shader("fragment")]
void fragmentMain(VertexOutput input)
{
}
