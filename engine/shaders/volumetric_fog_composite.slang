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

// Godot 4.5+/4.8 Rec.2020 AgX filmic tonemapper (`tonemap.glsl` allenwp_curve,
// default contrast = 1.25, white = 16.29, crossover = 0.18, SDR output max = 1.0).
float3 allenwpCurve(float3 x)
{
    const float awpCrossover = 0.18;
    const float awpShoulderMax = 0.82;
    const float awpContrast = 1.25;
    const float awpToeA = 0.534111561;
    const float awpSlope = 1.025;
    const float awpW = 324.415125;

    float3 s = x - awpCrossover;
    float3 slopeS = awpSlope * s;
    s = slopeS * (1.0 + s / awpW) / (1.0 + (slopeS / awpShoulderMax));
    s += awpCrossover;

    float3 t = pow(max(x, float3(0.0, 0.0, 0.0)), float3(awpContrast, awpContrast, awpContrast));
    t = t / (t + awpToeA);

    return select(x < float3(awpCrossover, awpCrossover, awpCrossover), t, s);
}

float3 tonemapAgx(float3 color)
{
    const float3x3 rec709ToRec2020AgxInset = float3x3(
        0.544814746488245, 0.373787398372697, 0.0813978551390581,
        0.140416948464053, 0.754137554567394, 0.105445496968552,
        0.0888104196149096, 0.178871756420858, 0.732317823964232);
    const float3x3 agxOutsetRec2020ToRec709 = float3x3(
        1.96488741169489, -0.855988495690215, -0.108898916004672,
        -0.299313364904742, 1.32639796461980, -0.0270845997150571,
        -0.164352742528393, -0.238183969428088, 1.40253671195648);
    float3 val = max(color, float3(0.0, 0.0, 0.0));
    val = mul(rec709ToRec2020AgxInset, val);
    val = allenwpCurve(val);
    val = min(val, float3(1.0, 1.0, 1.0));
    val = mul(agxOutsetRec2020ToRec709, val);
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
    float depth = depthTexture.Sample(depthSampler, uv).r;
    float dN = depthTexture.Sample(depthSampler, uv + float2( 0.0,     -texel.y)).r;
    float dS = depthTexture.Sample(depthSampler, uv + float2( 0.0,      texel.y)).r;
    float dW = depthTexture.Sample(depthSampler, uv + float2(-texel.x,  0.0    )).r;
    float dE = depthTexture.Sample(depthSampler, uv + float2( texel.x,  0.0    )).r;
    // Distance-invariant relative linear-depth Laplacian fires on silhouettes at
    // any distance while vanishing on flat or sloped continuous snow planes.
    float zC = 1.0 / max(1.0 - depth, 1e-4);
    float zN = 1.0 / max(1.0 - dN, 1e-4);
    float zS = 1.0 / max(1.0 - dS, 1e-4);
    float zW = 1.0 / max(1.0 - dW, 1e-4);
    float zE = 1.0 / max(1.0 - dE, 1e-4);
    float relDepthLap = max(abs(zN + zS - 2.0 * zC), abs(zW + zE - 2.0 * zC)) / zC;
    float geomEdge = smoothstep(0.005, 0.025, relDepthLap);
    // Keep AA on strong coherent texture edges while leaving non-monotonic
    // screen-space IGN shadow stipple unblurred before AgX tonemapping.
    float dirEdge = max(max(abs(lN - lS), abs(lW - lE)),
                        0.5 * abs((lN + lS) - (lW + lE)));
    float texEdge = smoothstep(0.45, 0.82, dirEdge / max(contrast, 1e-4));
    float blend = smoothstep(0.02, 0.14, contrast) * 0.65 * max(geomEdge, texEdge);
    float3 avgCross = (cN + cS + cW + cE) * 0.25;
    float4 scene = float4(lerp(sceneCenter.rgb, avgCross, blend), sceneCenter.a);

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
        // Physically-based Beer-Lambert volumetric fog composite matching
        // Godot 4.5+ Forward+ (`use_legacy_blending = false`): `integratedVolume`
        // already stores premultiplied inscatter `(fog_accum.rgb, T)`, so add
        // `fogSample.rgb` directly without a second `(1 - T)` attenuation.
        float3 combined = max(scene.rgb * transmittance + fogSample.rgb,
                              float3(0.0, 0.0, 0.0));
        return float4(finalizeWorldDisplay(combined), scene.a);
    }
    // Fallback path when scene color is already display-encoded.
    float3 sceneLinear = srgbToLinear(scene.rgb);
    float3 inscatter = tonemapReinhard(max(fogSample.rgb, float3(0.0, 0.0, 0.0)));
    return float4(linearToSrgb(sceneLinear * transmittance + inscatter), scene.a);
}
