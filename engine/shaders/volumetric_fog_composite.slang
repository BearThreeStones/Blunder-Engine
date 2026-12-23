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
    return 0.021 * x
           + 4.0111 * x2
           - 25.682 * x2 * x
           + 70.359 * x4
           - 74.778 * x4 * x
           + 27.069 * x4 * x2;
}

float3 tonemapAgx(float3 color)
{
    const float3x3 srgbToRec2020AgxInset = float3x3(
        0.54490813676363087053, 0.37377945959812267119, 0.081384976686407536266,
        0.14044005884001287035, 0.75410959864013760045, 0.10543358536857773485,
        0.088827411851915368603, 0.17887712465043811023, 0.73224999956948382528);
    const float3x3 agxOutsetRec2020ToSrgb = float3x3(
        1.9645509602733325934, -0.85585845117807513559, -0.10886710826831608324,
        -0.29932243390911083839, 1.3264510741502356555, -0.027084020983874825605,
        -0.16436833806080403409, -0.23822464068860595117, 1.402665347143271889);
    const float minEv = -12.4739311883324;
    const float maxEv = 4.02606881166759;
    float3 val = max(color, float3(2e-10, 2e-10, 2e-10));
    val = mul(srgbToRec2020AgxInset, val);
    val = clamp(log2(val), minEv, maxEv);
    val = (val - minEv) / (maxEv - minEv);
    val = agxDefaultContrastApprox(val);
    val = pow(max(val, float3(0.0, 0.0, 0.0)), float3(2.4, 2.4, 2.4));
    val = mul(agxOutsetRec2020ToSrgb, val);
    return max(val, float3(0.0, 0.0, 0.0));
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
    uint sceneW;
    uint sceneH;
    sceneColorTexture.GetDimensions(sceneW, sceneH);
    float2 texel = float2(1.0 / float(max(sceneW, 1u)), 1.0 / float(max(sceneH, 1u)));
    // Lightweight edge-aware luma-contrast subpixel AA filter (runs before
    // UI/menu/cursor). Preserves the exact center texel on low-contrast
    // surfaces so foliage, snow, and paper grain stay crisp while softening
    // high-contrast 1px silhouette aliasing.
    float4 sceneCenter = sceneColorTexture.Sample(sceneColorSampler, uv);
    float3 cN = sceneColorTexture.Sample(sceneColorSampler, uv + float2( 0.0,     -texel.y)).rgb;
    float3 cS = sceneColorTexture.Sample(sceneColorSampler, uv + float2( 0.0,      texel.y)).rgb;
    float3 cW = sceneColorTexture.Sample(sceneColorSampler, uv + float2(-texel.x,  0.0    )).rgb;
    float3 cE = sceneColorTexture.Sample(sceneColorSampler, uv + float2( texel.x,  0.0    )).rgb;
    const float3 kLuma = float3(0.299, 0.587, 0.114);
    float lC = dot(sceneCenter.rgb, kLuma);
    float lN = dot(cN, kLuma);
    float lS = dot(cS, kLuma);
    float lW = dot(cW, kLuma);
    float lE = dot(cE, kLuma);
    float lMin = min(lC, min(min(lN, lS), min(lW, lE)));
    float lMax = max(lC, max(max(lN, lS), max(lW, lE)));
    float contrast = lMax - lMin;
    float blend = smoothstep(0.02, 0.14, contrast) * 0.65;
    float3 avgCross = (cN + cS + cW + cE) * 0.25;
    float4 scene = float4(lerp(sceneCenter.rgb, avgCross, blend), sceneCenter.a);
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
        // Match Godot 4.4 Forward+ volumetric fog composite
        // (`scene_forward_clustered.glsl`: `mix(scene, fog_accum.rgb, 1.0 - T)`).
        // `integratedVolume` stores `(fog_accum.rgb, T)`, matching `fog_map`.
        float3 combined = max(lerp(scene.rgb, fogSample.rgb, 1.0 - transmittance),
                              float3(0.0, 0.0, 0.0));
        return float4(finalizeWorldDisplay(combined), scene.a);
    }
    // Fallback path when scene color is already display-encoded.
    float3 sceneLinear = srgbToLinear(scene.rgb);
    float3 inscatter = tonemapReinhard(max(fogSample.rgb, float3(0.0, 0.0, 0.0)));
    return float4(linearToSrgb(sceneLinear * transmittance + inscatter), scene.a);
}
