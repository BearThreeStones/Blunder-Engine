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

[[vk::constant_id(0)]]
const bool kEnableInv45 = true;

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

void getInv45TapSpec1D(int r, out int o0, out float w0, out int o1, out float w1,
                       out int o2, out float w2)
{
    // Exact symmetric right-inverse M of Skia's 4:5 (0.8x) bilinear downsample A:
    //   out[0] = 0.875*s0 + 0.125*s1
    //   out[1] = 0.625*s1 + 0.375*s2
    //   out[2] = 0.375*s2 + 0.625*s3
    //   out[3] = 0.125*s3 + 0.875*s4
    // Given deferred_lighting.slang's output-grid cell map [t0, t1, t2, t2, t3]
    // across each 5-pixel block, M satisfies A * M = I_4 identically with max
    // L1 gain 1.60 and row sum 1.000 (exact identity on uniform open ground).
    if (r == 0)
    {
        o0 = 0; w0 = 1.1428571;
        o1 = 1; w1 = -0.1857143;
        o2 = 2; w2 = 0.0428571;
    }
    else if (r == 1)
    {
        o0 = 0; w0 = 1.30;
        o1 = 1; w1 = -0.30;
        o2 = 0; w2 = 0.0;
    }
    else if (r == 2)
    {
        o0 = 0;  w0 = 0.50;
        o1 = -1; w1 = 0.50;
        o2 = 0;  w2 = 0.0;
    }
    else if (r == 3)
    {
        o0 = 0;  w0 = 1.30;
        o1 = -2; w1 = -0.30;
        o2 = 0;  w2 = 0.0;
    }
    else
    {
        o0 = 0;  w0 = 1.1428571;
        o1 = -1; w1 = -0.1857143;
        o2 = -3; w2 = 0.0428571;
    }
}

float stipplePairMask(float3 cA, float zA, float3 cB, float zB)
{
    float relZ = abs(zA - zB) / max(zA, 1e-4);
    float relB = abs(cA.b - cB.b) / max(max(cA.b, cB.b), 0.25);
    return (1.0 - smoothstep(0.003, 0.012, relZ)) *
           (1.0 - smoothstep(0.035, 0.085, relB));
}

float3 sampleInv45DisplayTap(float2 uv, float2 texel, int dx, int dy,
                             float3 cCenter, float zCenter, float3 dispCenter,
                             float transmittance, float3 fogInscatter,
                             inout float maxShadowDelta)
{
    if (dx == 0 && dy == 0)
    {
        return dispCenter;
    }
    float2 tapUv = uv + float2(float(dx) * texel.x, float(dy) * texel.y);
    float3 cTap = sceneColorTexture.Sample(sceneColorSampler, tapUv).rgb;
    float dTap = depthTexture.Sample(depthSampler, tapUv).r;
    float zTap = 1.0 / max(1.0 - dTap, 1e-4);
    float m = stipplePairMask(cCenter, zCenter, cTap, zTap);
    if (m <= 0.001)
    {
        return dispCenter;
    }
    // Direct Sun/SunSoft emit ~0 blue, so linear (R - B) contrast cleanly
    // isolates shadow stipple blocks while leaving deep-shadow terrain, open
    // ground, and non-shadowed meshes at full 1.25x SSAA.
    float rbDelta = abs((cTap.r - cTap.b) - (cCenter.r - cCenter.b)) * m;
    maxShadowDelta = max(maxShadowDelta, rbDelta);
    float3 dispTap = finalizeWorldDisplay(
        max(cTap * transmittance + fogInscatter, float3(0.0, 0.0, 0.0)));
    return lerp(dispCenter, dispTap, m);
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
    // UI/menu/cursor). Gated by distance-invariant relative linear-depth
    // Laplacian (all silhouettes) OR linear Blue-channel contrast (all
    // material/albedo/crease edges). Direct Sun/SunSoft emit ~0 blue, so
    // screen-space IGN shadow stipple on continuous ground has near-zero linear
    // Blue contrast and reaches AgX 100% unblurred with zero Jensen warming.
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

    float bMin = min(sceneCenter.b, min(min(cN.b, cS.b), min(cW.b, cE.b)));
    float bMax = max(sceneCenter.b, max(max(cN.b, cS.b), max(cW.b, cE.b)));
    float relBRange = (bMax - bMin) / max(bMax, 0.25);
    float matEdge = smoothstep(0.065, 0.165, relBRange);

    float depth = depthTexture.Sample(depthSampler, uv).r;
    float zC = 1.0 / max(1.0 - depth, 1e-4);
    float geomEdge = 0.0;
    if (kEnableInv45 || contrast > 0.02)
    {
        float dN = depthTexture.Sample(depthSampler, uv + float2( 0.0,     -texel.y)).r;
        float dS = depthTexture.Sample(depthSampler, uv + float2( 0.0,      texel.y)).r;
        float dW = depthTexture.Sample(depthSampler, uv + float2(-texel.x,  0.0    )).r;
        float dE = depthTexture.Sample(depthSampler, uv + float2( texel.x,  0.0    )).r;
        float zN = 1.0 / max(1.0 - dN, 1e-4);
        float zS = 1.0 / max(1.0 - dS, 1e-4);
        float zW = 1.0 / max(1.0 - dW, 1e-4);
        float zE = 1.0 / max(1.0 - dE, 1e-4);
        float relDepthLap = max(abs(zN + zS - 2.0 * zC), abs(zW + zE - 2.0 * zC)) / zC;
        geomEdge = smoothstep(0.005, 0.025, relDepthLap);
    }

    float blend = smoothstep(0.02, 0.14, contrast) * 0.65 * max(geomEdge, matEdge);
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
        float3 disp00 = finalizeWorldDisplay(combined);

        // When HiDPI-oversampled at 4:5 (e.g. 1600x900 -> 1280x720), Skia's
        // bilinear present downsample mixes adjacent output-grid IGN cells,
        // causing ~43% stipple loss and a 4x4 periodic plaid pattern. Apply
        // the exact symmetric separable right-inverse M (A * M = I_4) in
        // display sRGB strictly on continuous-surface shadow pixels so every
        // output pixel receives exact 1:1 stipple while geometry silhouettes,
        // material edges, text, and open ground keep full 1.25x SSAA untouched.
        if (kEnableInv45)
        {
            float2 presentScale = float2(ubo.dirLightDirs[0].w, ubo.dirLightDirs[1].w);
            float stippleGate = (1.0 - geomEdge) * (1.0 - matEdge);
            if (stippleGate > 0.01 &&
                abs(presentScale.x - 0.8) < 0.01 &&
                abs(presentScale.y - 0.8) < 0.01)
            {
                int rx = int(floor(input.sv_position.x)) % 5;
                int ry = int(floor(input.sv_position.y)) % 5;
                int ox0, ox1, ox2;
                float wx0, wx1, wx2;
                getInv45TapSpec1D(rx, ox0, wx0, ox1, wx1, ox2, wx2);
                int oy0, oy1, oy2;
                float wy0, wy1, wy2;
                getInv45TapSpec1D(ry, oy0, wy0, oy1, wy1, oy2, wy2);

                int oxs[3] = { ox0, ox1, ox2 };
                float wxs[3] = { wx0, wx1, wx2 };
                int oys[3] = { oy0, oy1, oy2 };
                float wys[3] = { wy0, wy1, wy2 };

                float3 outDisp = float3(0.0, 0.0, 0.0);
                float maxShadowDelta = 0.0;
                for (int iy = 0; iy < 3; ++iy)
                {
                    if (abs(wys[iy]) <= 1e-5)
                    {
                        continue;
                    }
                    float3 rowDisp = float3(0.0, 0.0, 0.0);
                    for (int ix = 0; ix < 3; ++ix)
                    {
                        if (abs(wxs[ix]) <= 1e-5)
                        {
                            continue;
                        }
                        float3 tapDisp = sampleInv45DisplayTap(
                            uv, texel, oxs[ix], oys[iy], sceneCenter.rgb, zC,
                            disp00, transmittance, fogSample.rgb, maxShadowDelta);
                        rowDisp += wxs[ix] * tapDisp;
                    }
                    outDisp += wys[iy] * rowDisp;
                }
                const float kInvStrength = 1.00;
                float shadowStippleMask = smoothstep(0.030, 0.075, maxShadowDelta);
                disp00 = saturate(lerp(disp00, outDisp, kInvStrength * stippleGate * shadowStippleMask));
            }
        }
        return float4(disp00, scene.a);
    }
    // Fallback path when scene color is already display-encoded.
    float3 sceneLinear = srgbToLinear(scene.rgb);
    float3 inscatter = tonemapReinhard(max(fogSample.rgb, float3(0.0, 0.0, 0.0)));
    return float4(linearToSrgb(sceneLinear * transmittance + inscatter), scene.a);
}
