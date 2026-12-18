#include "display_transform.slang"

struct SsaOUniformData
{
    float4x4 invProjection;
    float4x4 projection;
    float4 clipParams;
    float4 screenParams;
    float4 effectParams; // x=enabled, y=strength, z=power, w=unused
};

[[vk::binding(0, 0)]]
ConstantBuffer<SsaOUniformData> ubo;

[[vk::binding(1, 0)]]
Texture2D<float4> sceneColorTexture;

[[vk::binding(2, 0)]]
SamplerState sceneColorSampler;

[[vk::binding(3, 0)]]
Texture2D<float> aoTexture;

[[vk::binding(4, 0)]]
SamplerState aoSampler;

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]]
    float2 uv;
};

[shader("vertex")]
VertexOutput vertexMain(uint vertexId : SV_VertexID)
{
    VertexOutput output;
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.sv_position = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    // Covering-triangle verts sit at NDC -1 and +3 with uv 0/2 so the visible
    // NDC [-1,1] square interpolates to [0,1]. Do not scale by 0.5.
    output.uv = uv;
    return output;
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target
{
    // Forward pass already uses Vulkan Y-flipped projection; do not flip again.
    float2 uv = input.uv;
    float4 scene = sceneColorTexture.Sample(sceneColorSampler, uv);

    if (ubo.effectParams.x < 0.5)
    {
        return scene;
    }

    float ao = aoTexture.Sample(aoSampler, uv).r;
    float strength = saturate(ubo.effectParams.y);
    // Decode display sRGB to linear before applying AO, and attenuate AO on
    // bright direct-lit surfaces so sunlight is not ringed with dark outlines.
    float3 linearScene = srgbToLinear(scene.rgb);
    float luma = dot(linearScene, float3(0.2126, 0.7152, 0.0722));
    float directPreserve = saturate(luma * 0.65);
    float effectiveStrength = strength * lerp(1.0, 0.35, directPreserve);
    float factor = lerp(1.0, ao, effectiveStrength);
    return float4(linearToSrgb(linearScene * factor), scene.a);
}
