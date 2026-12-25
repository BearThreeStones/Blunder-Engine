#include "display_transform.slang"

struct DofUniformData
{
    float4x4 invProjection;
    float4 screenParams; // x width, y height, z 1/width, w 1/height
    float4 dofParams;    // x nearDist, y transition, z amount, w enabled
    float4 clipParams;   // x nearClip, y farClip, z 0, w 0
    float4 farParams;    // x farDist, y farTransition, z farEnabled, w 0
};

[[vk::binding(0, 0)]]
ConstantBuffer<DofUniformData> ubo;

[[vk::binding(1, 0)]]
Texture2D<float4> sceneColorTexture;

[[vk::binding(2, 0)]]
SamplerState sceneColorSampler;

[[vk::binding(3, 0)]]
Texture2D<float> depthTexture;

[[vk::binding(4, 0)]]
SamplerState depthSampler;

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
    output.uv = uv;
    return output;
}

float linearDistanceFromDepth(float2 uv, float depth)
{
    if (depth >= 0.99999)
    {
        return ubo.clipParams.y;
    }
    float4 clip = float4(uv * 2.0 - 1.0, depth, 1.0);
    float4 viewH = mul(ubo.invProjection, clip);
    float3 viewPos = viewH.xyz / max(abs(viewH.w), 1e-6);
    return length(viewPos);
}

float computeCoc(float dist)
{
    float nearDist = max(ubo.dofParams.x, 0.05);
    float transition = max(ubo.dofParams.y, 0.25);
    float amount = saturate(ubo.dofParams.z);
    float nearCoc = saturate((nearDist - dist) / transition);
    float farCoc = 0.0;
    if (ubo.farParams.z > 0.5)
    {
        float farStart = max(ubo.farParams.x, nearDist);
        float farTransition = max(ubo.farParams.y, 0.25);
        farCoc = saturate((dist - farStart) / farTransition) * 0.9;
    }
    return saturate(max(nearCoc, farCoc) * amount);
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target
{
    float2 uv = input.uv;
    float4 centerSample = sceneColorTexture.Sample(sceneColorSampler, uv);
    if (ubo.dofParams.w < 0.5 || ubo.dofParams.z <= 0.001)
    {
        return centerSample;
    }

    float centerDepth = depthTexture.Sample(depthSampler, uv).r;
    float centerDist = linearDistanceFromDepth(uv, centerDepth);
    float centerCoc = computeCoc(centerDist);
    if (centerCoc <= 0.002)
    {
        return centerSample;
    }

    // 16-tap Vogel spiral bokeh blur in linear display space so foreground and
    // distant background visibly soften while keeping the focus band sharp.
    float2 texel = ubo.screenParams.zw;
    float maxRadiusPx = lerp(2.0, 13.0, centerCoc);
    float3 accum = srgbToLinear(centerSample.rgb);
    float weightSum = 1.0;

    static const float kGoldenAngle = 2.39996323;
    for (int i = 0; i < 16; ++i)
    {
        float r = sqrt((float(i) + 0.5) / 16.0);
        float theta = float(i) * kGoldenAngle;
        float2 offset = float2(cos(theta), sin(theta)) * (r * maxRadiusPx) * texel;
        float2 sampleUv = clamp(uv + offset, float2(0.001, 0.001), float2(0.999, 0.999));

        float sampleDepth = depthTexture.Sample(depthSampler, sampleUv).r;
        float sampleDist = linearDistanceFromDepth(sampleUv, sampleDepth);
        float sampleCoc = computeCoc(sampleDist);

        // Allow foreground bleed and matching-CoC background blur without
        // smearing crisp in-focus subjects over blurred background.
        float w = (sampleDist < centerDist) ? max(sampleCoc, centerCoc * 0.6) : max(sampleCoc, 0.15);
        float3 sampleLinear = srgbToLinear(sceneColorTexture.Sample(sceneColorSampler, sampleUv).rgb);
        accum += sampleLinear * w;
        weightSum += w;
    }

    float3 blurredLinear = accum / max(weightSum, 1e-4);
    float3 centerLinear = srgbToLinear(centerSample.rgb);
    float3 finalLinear = lerp(centerLinear, blurredLinear, saturate(centerCoc * 1.25));
    return float4(linearToSrgb(finalLinear), centerSample.a);
}
