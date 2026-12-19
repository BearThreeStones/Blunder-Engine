#include "display_transform.slang"
#include "volumetric_fog_common.slang"

[[vk::binding(0, 0)]]
ConstantBuffer<VolumetricFogUniforms> ubo;

[[vk::binding(1, 0)]]
Texture2D<float4> sceneColorTexture;

[[vk::binding(2, 0)]]
SamplerState sceneColorSampler;

[[vk::binding(3, 0)]]
Texture2D<float> depthTexture;

[[vk::binding(4, 0)]]
SamplerState depthSampler;

[[vk::binding(5, 0)]]
Texture3D<float4> integratedVolume;

[[vk::binding(6, 0)]]
SamplerState integratedSampler;

[[vk::binding(7, 0)]]
Texture2D<float4> worldLut;

[[vk::binding(8, 0)]]
SamplerState worldLutSampler;

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]]
    float2 uv;
};

float3 agxDefaultContrastApprox(float3 x)
{
    float3 x2 = x * x;
    float3 x4 = x2 * x2;
    return +15.5 * x4 * x2
           - 40.14 * x4 * x
           + 31.96 * x4
           - 6.868 * x2 * x
           + 0.4298 * x2
           + 0.1191 * x
           - 0.00232;
}

float3 tonemapAgx(float3 color)
{
    const float3x3 agxMat = float3x3(
        0.842479062253094, 0.0784335999999992, 0.0792237451477643,
        0.0423282422610123, 0.878468636469772, 0.0791661274605434,
        0.0423756549057051, 0.0784336, 0.879142973793104);
    const float3x3 agxMatInv = float3x3(
        1.19687900512017, -0.0980208811401368, -0.0990297440797205,
        -0.0528968517574562, 1.15190312990417, -0.0989611768448433,
        -0.0529716355144438, -0.0980434501171241, 1.15107367264116);
    float3 val = mul(agxMat, max(color, float3(1e-6, 1e-6, 1e-6)));
    val = clamp(log2(val), -12.47393, 4.026069);
    val = (val + 12.47393) / (4.026069 + 12.47393);
    val = agxDefaultContrastApprox(val);
    val = mul(agxMatInv, val);
    // AgX contrast polynomial outputs gamma-2.2 display space; linearize so the
    // caller's single linearToSrgb() encodes once instead of double-gamma.
    return pow(max(val, float3(0.0, 0.0, 0.0)), float3(2.2, 2.2, 2.2));
}

float3 tonemapAces(float3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float3 sampleWorldLut3D(float3 srgb)
{
    uint lutW;
    uint lutH;
    worldLut.GetDimensions(lutW, lutH);
    float n = float(max(lutH, 2u));
    float3 c = saturate(srgb);
    float sliceF = c.b * (n - 1.0);
    float slice0 = floor(sliceF);
    float slice1 = min(slice0 + 1.0, n - 1.0);
    float fracB = sliceF - slice0;
    float uInSlice = (c.r * (n - 1.0) + 0.5) / n;
    float v = (c.g * (n - 1.0) + 0.5) / n;
    float u0 = (slice0 + uInSlice) / n;
    float u1 = (slice1 + uInSlice) / n;
    float3 col0 = worldLut.SampleLevel(worldLutSampler, float2(u0, v), 0.0).rgb;
    float3 col1 = worldLut.SampleLevel(worldLutSampler, float2(u1, v), 0.0).rgb;
    return lerp(col0, col1, fracB);
}

float3 finalizeWorldDisplay(float3 linearColor)
{
    float3 safe = max(linearColor, float3(0.0, 0.0, 0.0));
    float lookEnabled = ubo.localLightCount.y;
    int tonemapMode = int(round(ubo.localLightCount.z));
    float lutStrength = ubo.localLightCount.w;
    float3 display;
    if (lookEnabled > 0.5 || lutStrength > 0.5)
    {
        if (tonemapMode == 0)
        {
            display = linearToSrgb(tonemapReinhard(safe));
        }
        else if (tonemapMode == 2)
        {
            display = linearToSrgb(tonemapAces(safe));
        }
        else if (tonemapMode == 3)
        {
            display = linearToSrgb(clamp(safe, float3(0.0, 0.0, 0.0), float3(1.0, 1.0, 1.0)));
        }
        else
        {
            display = linearToSrgb(tonemapAgx(safe));
        }
    }
    else
    {
        display = linearToSrgb(tonemapReinhard(safe));
    }
    if (lutStrength > 0.5)
    {
        float3 graded = sampleWorldLut3D(display);
        display = lerp(display, graded, saturate(lutStrength));
    }
    return saturate(display);
}

[shader("vertex")]
VertexOutput vertexMain(uint vertexId : SV_VertexID)
{
    VertexOutput output;
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.sv_position = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    // Covering-triangle verts sit at NDC -1 and +3 with uv 0/2 so the visible
    // NDC [-1,1] square interpolates to [0,1]. uv*0.5 maps the screen to
    // [0,0.5] and samples only the top-left quarter — LOOKAT Sponza then
    // shows empty sky while Unique gizmos (drawn after) stay on the courtyard.
    output.uv = uv;
    return output;
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target
{
    float2 uv = input.uv;
    float4 scene = sceneColorTexture.Sample(sceneColorSampler, uv);
    float depth = depthTexture.Sample(depthSampler, uv).r;

    float viewZ;
    // glm::perspectiveZO plus a 1.0 depth clear: 1 is far / empty sky, matching
    // deferred_lighting.slang. Unprojecting it with Viewport far 100000 gives a
    // point 100 km out, so take the volume far slice directly instead.
    if (depth >= 1.0)
    {
        viewZ = ubo.cameraPosFar.w;
    }
    else
    {
        float4 clip = float4(uv * 2.0 - 1.0, depth, 1.0);
        float4 worldH = mul(ubo.invViewProj, clip);
        float3 worldPos = worldH.xyz / max(worldH.w, 1e-6);
        viewZ = length(worldPos - ubo.cameraPosFar.xyz);
    }
    viewZ = clamp(viewZ, ubo.gridZParams.w, ubo.cameraPosFar.w);

    float slice = sliceFromViewZ(viewZ, ubo.gridZParams.xyz);
    float3 uvw = float3(uv, (slice + 0.5) / ubo.gridSize.z);
    float4 fogSample = integratedVolume.SampleLevel(integratedSampler, uvw, 0);
    float transmittance = fogSample.a;
    if (ubo.gridSize.w > 0.5)
    {
        // Linear HDR pre-LUT path: blend in linear radiance, then apply
        // tonemapping + 3D LUT + sRGB encoding matching Godot Forward+.
        float3 combined = max(scene.rgb * transmittance + fogSample.rgb,
                              float3(0.0, 0.0, 0.0));
        return float4(finalizeWorldDisplay(combined), scene.a);
    }
    // Fallback path when scene color is already display-encoded.
    float3 sceneLinear = srgbToLinear(scene.rgb);
    float3 inscatter = tonemapReinhard(max(fogSample.rgb, float3(0.0, 0.0, 0.0)));
    return float4(linearToSrgb(sceneLinear * transmittance + inscatter), scene.a);
}
