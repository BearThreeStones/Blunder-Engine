// Deferred Render Path lighting: fullscreen triangle that reads the G-buffer
// plus the shared offscreen depth and writes the viewport offscreen color.
//
// Directional and area lights stay on the UBO list (at most 32). Point and
// spot lights come from the Viewport froxel grid (shared mapping with
// froxel_fill.slang). Per-receiver UBO masks keep the existing 32-bit layout;
// clustered linking uses 256-bit masks without the forward 8-cap. No Bindless.

#include "display_transform.slang"
#include "froxel_common.slang"
#include "procedural_sky.slang"
#include "sdfgi_cascade_common.slang"
#include "shadow_sampling_ubo.slang"

struct GpuSceneLight
{
    float4 positionType;
    float4 colorFlags;
    float4 emitRange;
    float4 coneArea;
    float4 axisX;
};

static const uint kMaxDeferredLights = 32;
static const uint kMaxReceiverSlots = 33024;
static const uint kReceiverSlotMask = 0x3FFFFFFFu;
static const uint kReceiverUnlitBit = 0x40000000u;
static const uint kReceiverTwoSidedBit = 0x80000000u;
static const uint kReceiverNoGeometry = 0xFFFFFFFFu;
static const uint kClusteredMaskWords = 8;

struct DeferredLightingUniformData
{
    float4x4 invViewProjection;
    float4x4 lightViewProjection;
    float4 cameraPosition;
    float4 shadowParams;    // x bias, y enabled, z inv shadow map size
    float4 ambientColor;
    float4 backgroundColor;
    float4 lightCount;      // x = uploaded directional/area list size
    float4x4 view;
    float4 froxelScreen;    // width, height, tilesX, tilesY
    float4 froxelZ;         // near, far, slices, tileSize
    float4 clusteredParams; // x = clustered light count, y = heatmap
                            // z = near-DOF amount (0 off), w = near distance
    GpuSceneLight lights[kMaxDeferredLights];
    ShadowSamplingUniform shadowSampling;
    float4x4 viewProjection;
    float4 paperWearFocus0;
    float4 paperWearFocus1;
    float4 skyTopEnergy;
    float4 skyHorizonCurve;
    float4 lookFlags; // x sky, y ssr, z sdfgi (0 off, 1 screen-space, 2 volume probes), w glow
    float4 ssrParams; // max_steps, fade_in, fade_out, depth_tol
    float4 glowLut;   // strength, bloom, level3, lut
    float4 skySun;    // sun_angle_max, sun_curve, background_energy, unused
    float4 sdfgiCascadeOriginCell[kSdfgiCascadeCount]; // xyz = cascade world min origin, w = voxel cell size
    float4 skyCover;  // x = sky_cover_opacity, yz = shadow IGN output-pixel scale
};

[[vk::binding(0, 0)]]
ConstantBuffer<DeferredLightingUniformData> ubo;

[[vk::binding(1, 0)]]
Texture2D<float4> gbufferAlbedoAo;

[[vk::binding(2, 0)]]
Texture2D<float4> gbufferNormalMetalRough;

[[vk::binding(3, 0)]]
Texture2D<uint> gbufferReceiver;

[[vk::binding(4, 0)]]
Texture2D<float> depthTexture;

[[vk::binding(5, 0)]]
Texture2D<float> shadowMap;

[[vk::binding(6, 0)]]
SamplerComparisonState shadowSampler;

[[vk::binding(7, 0)]]
StructuredBuffer<uint> receiverLightMasks;

[[vk::binding(8, 0)]]
StructuredBuffer<GpuSceneLight> clusteredLights;

[[vk::binding(9, 0)]]
StructuredBuffer<uint> froxelLightIndices;

[[vk::binding(10, 0)]]
StructuredBuffer<uint> froxelLightCount;

[[vk::binding(11, 0)]]
StructuredBuffer<uint> clusteredReceiverMasks;

[[vk::binding(12, 0)]]
Texture2DArray<float> vsmPages;

[[vk::binding(13, 0)]]
StructuredBuffer<uint> vsmPageTable;

[[vk::binding(14, 0)]]
TextureCubeArray<float> pointCubes;

[[vk::binding(15, 0)]]
Texture2DArray<float> spotMaps;

[[vk::binding(16, 0)]]
Texture2D<float4> worldLut;

[[vk::binding(17, 0)]]
SamplerState worldLutSampler;

[[vk::binding(18, 0)]]
Texture3D<float4> sdfgiProbe0;

[[vk::binding(19, 0)]]
Texture3D<float4> sdfgiProbe1;

[[vk::binding(20, 0)]]
Texture3D<float4> sdfgiProbe2;

[[vk::binding(21, 0)]]
Texture3D<float4> sdfgiProbe3;

// shadow_sampling.slang: VSM compare bias is 5 cm on the 2048 map, not shadowParams.x.
#include "shadow_sampling.slang"

struct VertexOutput
{
    float4 sv_position : SV_Position;
};

[shader("vertex")]
VertexOutput vertexMain(uint vertexId : SV_VertexID)
{
    VertexOutput output;
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.sv_position = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    return output;
}

float3 decodeOctNormal(float2 e)
{
    float2 f = e * 2.0 - 1.0;
    float3 n = float3(f.x, f.y, 1.0 - abs(f.x) - abs(f.y));
    float t = saturate(-n.z);
    n.xy += float2(n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
    return normalize(n);
}

float3 reconstructWorldPos(float2 uv, float depth)
{
    float4 clip = float4(uv * 2.0 - 1.0, depth, 1.0);
    float4 world = mul(ubo.invViewProjection, clip);
    return world.xyz / world.w;
}

float sampleShadowPCF(float3 worldPos)
{
    if (ubo.shadowParams.y < 0.5)
    {
        return 1.0;
    }

    float4 lightClip = mul(ubo.lightViewProjection, float4(worldPos, 1.0));
    float3 ndc = lightClip.xyz / lightClip.w;
    float2 uv = ndc.xy * 0.5 + 0.5;
    uv.y = 1.0 - uv.y;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 ||
        ndc.z < 0.0 || ndc.z > 1.0)
    {
        return 1.0;
    }
    float refDepth = ndc.z - ubo.shadowParams.x;

    float texel = ubo.shadowParams.z;
    float2 offsets[4] = {
        float2(-texel, -texel),
        float2(texel, -texel),
        float2(-texel, texel),
        float2(texel, texel),
    };

    float shadow = 0.0;
    for (int i = 0; i < 4; ++i)
    {
        shadow += shadowMap.SampleCmp(shadowSampler, uv + offsets[i], refDepth);
    }
    return shadow * 0.25;
}

float distributionGGX(float ndoth, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float denom = ndoth * ndoth * (a2 - 1.0) + 1.0;
    return a2 / max(3.14159265 * denom * denom, 0.0001);
}

float geometrySchlickGGX(float ndotv, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return ndotv / (ndotv * (1.0 - k) + k);
}

float geometrySmith(float ndotv, float ndotl, float roughness)
{
    return geometrySchlickGGX(ndotv, roughness) * geometrySchlickGGX(ndotl, roughness);
}

float3 fresnelSchlick(float cosTheta, float3 f0)
{
    return f0 + (1.0 - f0) * pow(1.0 - cosTheta, 5.0);
}

float punctualAtten(float dist, float range)
{
    if (range <= 1e-6 || dist >= range)
    {
        return 0.0;
    }
    // Match Godot 4.4 default get_omni_attenuation(d, 1/range, decay=1.0)
    // (`scene_forward_lights_inc.glsl`) so authored spot/omni energy falls off
    // across the full cone instead of collapsing as 1/d^2.
    float nd = dist / range;
    nd *= nd;
    nd *= nd;
    float window = max(1.0 - nd, 0.0);
    window *= window;
    return window / max(dist, 0.0001);
}

float3 lightDirAndAtten(GpuSceneLight light, float3 worldPos, out float atten)
{
    float type = light.positionType.w;
    float3 emit = light.emitRange.xyz;
    float emitLen = length(emit);
    emit = emitLen > 1e-6 ? emit / emitLen : float3(0.0, 0.0, -1.0);
    atten = 1.0;
    if (type < 0.5)
    {
        return normalize(-emit);
    }
    float3 toLight = light.positionType.xyz - worldPos;
    float dist = length(toLight);
    float3 L = dist > 1e-6 ? toLight / dist : float3(0.0, 0.0, 1.0);
    atten = punctualAtten(dist, light.emitRange.w);
    if (type > 1.5 && type < 2.5)
    {
        float cd = dot(-L, emit);
        float innerCos = light.coneArea.x;
        float outerCos = light.coneArea.y;
        atten *= saturate((cd - outerCos) / max(innerCos - outerCos, 1e-5));
    }
    return L;
}

float3 shadePbrLight(float3 L, float3 radiance, float3 normal, float3 viewDir,
                     float3 albedo, float metallic, float roughness, float ao,
                     bool twoSided)
{
    // Two-sided materials flip back-face normals to face the viewer (glTF 2.0
    // section 3.7.4 / Godot `cull_disabled`) rather than taking abs(dot(N, L)), so
    // lights behind an opaque double-sided surface do not bleed through.
    float3 n = (twoSided && dot(normal, viewDir) < 0.0) ? -normal : normal;
    float3 halfDir = normalize(L + viewDir);
    float ndotl = saturate(dot(n, L));
    float ndotv = saturate(dot(n, viewDir));
    float ndoth = saturate(dot(n, halfDir));
    float hdotv = saturate(dot(halfDir, viewDir));
    float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
    float d = distributionGGX(ndoth, roughness);
    float g = geometrySmith(ndotv, ndotl, roughness);
    float3 f = fresnelSchlick(hdotv, f0);
    float3 specular = (d * g * f) / max(4.0 * ndotv * ndotl, 0.001);
    float3 diffuseScale = (ubo.lookFlags.x > 0.5)
                              ? float3(1.0, 1.0, 1.0)
                              : float3(1.0 / 3.14159265, 1.0 / 3.14159265, 1.0 / 3.14159265);
    float3 diffuse = (1.0 - f) * (1.0 - metallic) * albedo * diffuseScale;
    return (diffuse + specular) * radiance * ndotl * ao;
}

float3 shadeAreaLight(GpuSceneLight light, float3 worldPos, float3 normal, float3 viewDir,
                      float3 albedo, float metallic, float roughness, float ao,
                      float shadowTerm, bool twoSided)
{
    float3 emit = light.emitRange.xyz;
    float emitLen = length(emit);
    emit = emitLen > 1e-6 ? emit / emitLen : float3(0.0, 0.0, -1.0);
    float3 center = light.positionType.xyz;
    if (dot(worldPos - center, emit) <= 0.0)
    {
        return float3(0.0, 0.0, 0.0);
    }
    float3 axisX = light.axisX.xyz;
    float axisLen = length(axisX);
    axisX = axisLen > 1e-6 ? axisX / axisLen : float3(1.0, 0.0, 0.0);
    float3 axisY = normalize(cross(emit, axisX));
    float3 accum = float3(0.0, 0.0, 0.0);
    float offsets[2] = { -0.25, 0.25 };
    for (int ix = 0; ix < 2; ++ix)
    {
        for (int iy = 0; iy < 2; ++iy)
        {
            float3 samplePos = center + axisX * (light.coneArea.z * offsets[ix]) +
                               axisY * (light.coneArea.w * offsets[iy]);
            float3 toLight = samplePos - worldPos;
            float dist = length(toLight);
            float3 L = dist > 1e-6 ? toLight / dist : float3(0.0, 0.0, 1.0);
            float atten = 1.0 / max(dist * dist, 1e-4);
            float3 radiance = light.colorFlags.rgb * atten * shadowTerm;
            accum += shadePbrLight(L, radiance, normal, viewDir, albedo, metallic,
                                   roughness, ao, twoSided);
        }
    }
    return accum * 0.25;
}

// paperHash31 / paperNoise3 live in procedural_sky.slang (shared with SDFGI
// surface light injection so there is one procedural sky model).
float paperFiberNoise(float3 worldPos)
{
    float coarse = paperNoise3(worldPos * 4.5);
    float fine = paperNoise3(worldPos * 19.0);
    return saturate(coarse * 0.65 + fine * 0.35);
}

float3 activeSunDir()
{
    if (ubo.lightCount.x > 0.5 && ubo.lights[0].positionType.w < 0.5)
    {
        float3 emit = ubo.lights[0].emitRange.xyz;
        float len = length(emit);
        if (len > 1e-4)
        {
            return -emit / len;
        }
    }
    return normalize(float3(-0.502215, -0.479927, 0.71934));
}

float3 proceduralSky(float3 dir)
{
    return proceduralSkyRadiance(dir, ubo.skyTopEnergy, ubo.skyHorizonCurve,
                                 ubo.skySun, activeSunDir(), 1.0, true,
                                 ubo.skyCover.x);
}

// Godot 4.5+/4.8 Rec.2020 AgX filmic tonemapper (`tonemap.glsl` allenwp_curve,
// default contrast = 1.25, white = 16.29, crossover = 0.18, SDR output max = 1.0).
// Matrices are transposed from GLSL column-major `mat3` in Godot's tonemap.glsl
// to Slang row-major `float3x3` for `mul(M, color)`.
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

// Trilinear sample of DogWalk's real 33x33x33 3D LUT strip (`lut_world_01.png`,
// 1089x33: X = slice_b * N + r, Y = g) applied in display sRGB space to match
// Godot `WorldEnvironment.adjustment_color_correction`.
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

float3 tonemapAces(float3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float3 finalizeWorldDisplay(float3 linearColor)
{
    float3 safe = max(linearColor, float3(0.0, 0.0, 0.0));
    if (ubo.lightCount.z > 0.5)
    {
        return safe;
    }
    float3 display;
    int tonemapMode = int(round(ubo.lightCount.y));
    if (ubo.lookFlags.x > 0.5 || ubo.glowLut.w > 0.5)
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
    if (ubo.glowLut.w > 0.5)
    {
        float3 graded = sampleWorldLut3D(display);
        display = lerp(display, graded, saturate(ubo.glowLut.w));
    }
    return saturate(display);
}

// Multi-tap screen-space GI color bleed + hemisphere sky + sun-lit snow bounce
// approximating Godot SDFGI (`sdfgi_use_occlusion`, `sdfgi_bounce_feedback`).
float3 computeSdfgiIndirect(int2 pixelXY, float3 worldPos, float3 normal,
                            float ao, uint depthWidth, uint depthHeight)
{
    float bounceFeedback = max(ubo.skySun.w, 0.25);
    float skyWeight = saturate(normal.z * 0.5 + 0.5);
    // Cap high background sky multipliers at 3.0 so cool sky ambient stays
    // balanced against direct suns without washing snow white.
    float skyScale = min(ubo.skyTopEnergy.w, 3.0) / max(ubo.skyTopEnergy.w, 0.01);
    float3 skyIrradiance = proceduralSky(normal) * skyScale;
    float3 sunDir = activeSunDir();
    float3 sunCol = (ubo.lightCount.x > 0.5 && ubo.lights[0].positionType.w < 0.5)
                        ? ubo.lights[0].colorFlags.rgb
                        : float3(1.0, 0.94, 0.85);
    float sunFacingBounce = saturate(dot(normal, -sunDir) * 0.5 + 0.5);
    float3 snowGroundBounce = lerp(float3(0.58, 0.67, 0.82),
                                   float3(0.86, 0.85, 0.88) * saturate(sunCol * 0.65 + 0.35),
                                   sunFacingBounce) *
                              max(ubo.skySun.z, 0.25);

    // Local screen-space color bleeding (cascade0 ~9.375m neighborhood bounce).
    int2 maxPx = int2(int(depthWidth) - 1, int(depthHeight) - 1);
    static const int2 kOffsets[8] = {
        int2(6, 0), int2(-6, 0), int2(0, 6), int2(0, -6),
        int2(11, 11), int2(-11, 11), int2(11, -11), int2(-11, -11),
    };
    float3 localBounce = float3(0.0, 0.0, 0.0);
    float localWeight = 0.0;
    for (int i = 0; i < 8; ++i)
    {
        int2 sp = clamp(pixelXY + kOffsets[i], int2(0, 0), maxPx);
        uint sRec = gbufferReceiver.Load(int3(sp, 0));
        if (sRec == kReceiverNoGeometry)
        {
            continue;
        }
        float sDepth = depthTexture.Load(int3(sp, 0));
        float2 sUv = (float2(sp) + 0.5) / float2(depthWidth, depthHeight);
        float3 sPos = reconstructWorldPos(sUv, sDepth);
        float3 toNeighbor = sPos - worldPos;
        float distSq = dot(toNeighbor, toNeighbor);
        if (distSq < 1e-4 || distSq > 88.0)
        {
            continue;
        }
        float dist = sqrt(distSq);
        float3 dirToN = toNeighbor / dist;
        float w = saturate(dot(normal, dirToN) + 0.35) * saturate(1.0 - dist / 9.375);
        float3 sAlb = srgbToLinear(gbufferAlbedoAo.Load(int3(sp, 0)).rgb);
        localBounce += sAlb * w;
        localWeight += w;
    }
    if (localWeight > 1e-4)
    {
        localBounce /= localWeight;
    }
    else
    {
        localBounce = snowGroundBounce;
    }

    float3 hemi = lerp(snowGroundBounce, skyIrradiance, skyWeight);
    float occlusion = lerp(1.0, ao, 0.85);
    return (hemi * 0.24 + localBounce * (0.14 * saturate(localWeight * 0.25)) * bounceFeedback) *
           occlusion * bounceFeedback;
}

float4 sdfgiLoadProbe(uint level, int3 coord)
{
    int3 c = clamp(coord, int3(0, 0, 0), int3(int(kSdfgiProbeResolution) - 1));
    int4 lc = int4(c, 0);
    if (level == 0u) return sdfgiProbe0.Load(lc);
    if (level == 1u) return sdfgiProbe1.Load(lc);
    if (level == 2u) return sdfgiProbe2.Load(lc);
    return sdfgiProbe3.Load(lc);
}

// Probe volumes store irradiance E = PI * avg(incoming radiance); diffuse
// outgoing radiance from a Lambertian surface is albedo * E / PI.
static const float kSdfgiProbeLambertPi = 3.14159265;

// Step 4 SDFGI volume sampling: select the finest 16^3 probe cascade containing
// `worldPos` (falling back to the coarsest cascade's edge clamp outside all
// cascades) and trilinearly interpolate the 8 surrounding probes while ignoring
// probes with history weight near 0 and renormalizing the remaining weights.
float3 sampleSdfgiProbeIrradiance(float3 worldPos)
{
    int selectedLevel = -1;
    for (uint c = 0u; c < kSdfgiCascadeCount; ++c)
    {
        float4 oc = ubo.sdfgiCascadeOriginCell[c];
        if (oc.w > 1e-6)
        {
            float extent = oc.w * float(kSdfgiCascadeResolution);
            float3 uvw = (worldPos - oc.xyz) / extent;
            if (all(uvw >= float3(0.0, 0.0, 0.0)) &&
                all(uvw <= float3(1.0, 1.0, 1.0)))
            {
                selectedLevel = int(c);
                break;
            }
        }
    }
    if (selectedLevel < 0)
    {
        selectedLevel = int(kSdfgiCascadeCount - 1u);
    }

    float4 oc = ubo.sdfgiCascadeOriginCell[uint(selectedLevel)];
    if (oc.w <= 1e-6)
    {
        return float3(0.0, 0.0, 0.0);
    }

    float probeCell = oc.w * float(kSdfgiProbeVoxelsPerProbe);
    float maxIdx = float(kSdfgiProbeResolution - 1u);
    float3 probeSpace = (worldPos - oc.xyz) / max(probeCell, 1e-6) - 0.5;
    float3 p = clamp(probeSpace, float3(0.0, 0.0, 0.0), float3(maxIdx, maxIdx, maxIdx));
    int3 p0 = int3(floor(p));
    int3 p1 = min(p0 + int3(1, 1, 1), int3(int(kSdfgiProbeResolution) - 1));
    float3 f = p - float3(p0);

    float3 irradianceSum = float3(0.0, 0.0, 0.0);
    float weightSum = 0.0;
    for (int dz = 0; dz < 2; ++dz)
    {
        int cz = (dz == 0) ? p0.z : p1.z;
        float wz = (dz == 0) ? (1.0 - f.z) : f.z;
        for (int dy = 0; dy < 2; ++dy)
        {
            int cy = (dy == 0) ? p0.y : p1.y;
            float wy = (dy == 0) ? (1.0 - f.y) : f.y;
            for (int dx = 0; dx < 2; ++dx)
            {
                int cx = (dx == 0) ? p0.x : p1.x;
                float wx = (dx == 0) ? (1.0 - f.x) : f.x;
                float w = wx * wy * wz;
                float4 probeSample = sdfgiLoadProbe(uint(selectedLevel), int3(cx, cy, cz));
                if (probeSample.a > kSdfgiProbeMinHistoryWeight)
                {
                    irradianceSum += max(probeSample.rgb, float3(0.0, 0.0, 0.0)) * w;
                    weightSum += w;
                }
            }
        }
    }

    return weightSum > 1e-5 ? (irradianceSum / weightSum) : float3(0.0, 0.0, 0.0);
}

float paperWearAt(float3 worldPos)
{
    if (ubo.paperWearFocus0.w < 0.5)
    {
        return 0.0;
    }
    float d0 = length(worldPos - ubo.paperWearFocus0.xyz);
    float d1 = length(worldPos - ubo.paperWearFocus1.xyz);
    return saturate(1.0 - min(d0, d1) / 2.0);
}

float3 traceSsr(float3 worldPos, float3 normal, float3 viewDir, uint depthWidth,
                uint depthHeight)
{
    float3 r = reflect(-viewDir, normal);
    float3 pos = worldPos + r * max(ubo.ssrParams.y, 0.05);
    int steps = clamp(int(ubo.ssrParams.x), 4, 32);
    float3 hit = float3(0.0, 0.0, 0.0);
    for (int i = 0; i < 32; ++i)
    {
        if (i >= steps)
        {
            break;
        }
        pos += r * 0.35;
        float4 clip = mul(ubo.viewProjection, float4(pos, 1.0));
        if (clip.w <= 1e-4)
        {
            continue;
        }
        // viewProjection already has Vulkan Y-down (projection[1][1] *= -1),
        // matching reconstructWorldPos(uv, depth) without a second Y flip.
        float2 uv = clip.xy / clip.w * 0.5 + 0.5;
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
        {
            break;
        }
        int2 pixel = clamp(int2(uv * float2(depthWidth, depthHeight)),
                           int2(0, 0),
                           int2(int(depthWidth) - 1, int(depthHeight) - 1));
        float sceneDepth = depthTexture.Load(int3(pixel, 0));
        float3 scenePos = reconstructWorldPos(uv, sceneDepth);
        float along = dot(scenePos - worldPos, r);
        if (along > 0.05 && abs(dot(scenePos - pos, r)) < max(ubo.ssrParams.w, 0.05))
        {
            float fade = saturate(1.0 - float(i) / float(steps));
            fade *= saturate(ubo.ssrParams.z);
            float ndotv = saturate(dot(normal, viewDir));
            float fresnel = 0.08 + 0.92 * pow(1.0 - ndotv, 4.0);
            hit = srgbToLinear(gbufferAlbedoAo.Load(int3(pixel, 0)).rgb) * fade * fresnel;
            break;
        }
    }
    return hit;
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target
{
    int3 pixel = int3(int2(input.sv_position.xy), 0);
    uint tilesX = max(uint(ubo.froxelScreen.z), 1u);
    uint tilesY = max(uint(ubo.froxelScreen.w), 1u);
    uint slices = max(uint(ubo.froxelZ.z), 1u);
    uint tileSize = max(uint(ubo.froxelZ.w), 1u);
    uint tileX = min(uint(input.sv_position.x) / tileSize, tilesX - 1u);
    uint tileY = min(uint(input.sv_position.y) / tileSize, tilesY - 1u);
    if (ubo.clusteredParams.y > 0.5)
    {
        // Debug overlay: color the 64px screen tile by the busiest Z slice
        // so occupancy is visible even when the surface sits in an empty slice.
        uint listed = 0u;
        for (uint s = 0u; s < slices; ++s)
        {
            uint cell = froxelIndex(tileX, tileY, s, tilesX, tilesY);
            listed = max(listed, min(froxelLightCount[cell], kFroxelLightsPerCell));
        }
        float3 heat = occupancyHeatColor(listed);
        uint px = uint(input.sv_position.x) % tileSize;
        uint py = uint(input.sv_position.y) % tileSize;
        if (px == 0u || py == 0u)
        {
            heat *= 0.45;
        }
        return float4(heat, 1.0);
    }

    uint receiver = gbufferReceiver.Load(pixel);
    float depth = depthTexture.Load(pixel);
    // Receiver 0xFFFF is the G-buffer clear. Do not also discard on depth>=1:
    // centimetre Sponza at LOOKAT ~9000 with near 0.1 / far 100000 stores
    // ~0.99999, which lighting/SSAO used to treat as empty sky while Unique
    // gizmos (no depth test) stayed on the courtyard.
    if (receiver == kReceiverNoGeometry)
    {
        if (ubo.lookFlags.x > 0.5)
        {
            uint skyW;
            uint skyH;
            depthTexture.GetDimensions(skyW, skyH);
            float2 skyUv = input.sv_position.xy / float2(skyW, skyH);
            float3 dir = reconstructWorldPos(skyUv, 1.0) - ubo.cameraPosition.xyz;
            float3 sky = proceduralSky(dir);
            return float4(finalizeWorldDisplay(sky), 1.0);
        }
        return float4(ubo.backgroundColor.rgb, 1.0);
    }

    uint depthWidth;
    uint depthHeight;
    depthTexture.GetDimensions(depthWidth, depthHeight);
    float2 uv = input.sv_position.xy / float2(depthWidth, depthHeight);
    float3 worldPos = reconstructWorldPos(uv, depth);

    float4 albedoAo = gbufferAlbedoAo.Load(pixel);
    float3 albedo = srgbToLinear(albedoAo.rgb);
    float ao = albedoAo.a;
    // Post-process Depth-of-Field runs in dof.slang over final lit scene color.
    if ((receiver & kReceiverUnlitBit) != 0)
    {
        // Paper/unlit cards still need the same display transform as lit pixels.
        // Skipping Reinhard+sRGB let near-white snow/path albedo (and Godot paper
        // cards) write straight into the UNORM target and wash the hub white.
        float wear = paperWearAt(worldPos);
        float3 paper = lerp(albedo, lerp(albedo, float3(0.65, 0.69, 0.57), 0.35), wear);
        return float4(finalizeWorldDisplay(paper), 1.0);
    }

    float4 nmr = gbufferNormalMetalRough.Load(pixel);
    float3 normal = decodeOctNormal(nmr.xy);
    float metallic = nmr.z;
    float roughness = nmr.w;
    bool twoSided = (receiver & kReceiverTwoSidedBit) != 0;

    float3 viewDir = normalize(ubo.cameraPosition.xyz - worldPos);
    if (twoSided && dot(normal, viewDir) < 0.0)
    {
        normal = -normal;
    }
    if (ubo.paperWearFocus0.w > 0.5)
    {
        // Keep subtle paper fiber/proximity roughness micro-variation without
        // globally bleaching albedo on materials authored with wear_strength = 0.
        float wear = paperWearAt(worldPos);
        float grain = paperFiberNoise(worldPos);
        float wearMask = saturate(wear * (0.75 + 0.5 * grain));
        roughness = clamp(roughness + wearMask * 0.15 + grain * 0.04, 0.04, 1.0);
    }
    float shadow = sampleShadowPCF(worldPos);
    float2 ignScale = ubo.skyCover.yz;
    float2 shadowScreenPos = (ignScale.x > 0.0 && ignScale.y > 0.0 && ignScale.x < 0.999)
                                 ? (floor(input.sv_position.xy * ignScale) + float2(0.5, 0.5))
                                 : input.sv_position.xy;

    uint slot = receiver & kReceiverSlotMask;
    uint mask = receiverLightMasks[slot];

    float3 color = float3(0.0, 0.0, 0.0);
    float occluder = 1.0;
    int count = int(ubo.lightCount.x);
    for (int i = 0; i < int(kMaxDeferredLights); ++i)
    {
        if (i >= count)
        {
            break;
        }
        if ((mask & (1u << uint(i))) == 0)
        {
            continue;
        }
        GpuSceneLight light = ubo.lights[i];
        // Point (1) and spot (2) are shaded from the froxel list, not the UBO.
        if (light.positionType.w > 0.5 && light.positionType.w < 2.5)
        {
            continue;
        }
        if (light.colorFlags.w >= 0.5 && light.positionType.w <= 2.5)
        {
            float atten = 1.0;
            float3 lightDir = lightDirAndAtten(light, worldPos, atten);
            if (atten <= 0.0 || dot(normal, lightDir) <= 0.0)
            {
                continue;
            }
            float shadowTerm = sampleLightShadowTermDeferred(
                light, worldPos, normal, shadowScreenPos, shadow, shadowMap, shadowSampler,
                ubo.lightViewProjection, ubo.shadowParams, ubo.shadowSampling.vsmLightView,
                ubo.shadowSampling.vsmOriginLevels, ubo.shadowSampling.vsmParams,
                vsmPages, vsmPageTable, pointCubes, spotMaps,
                ubo.shadowSampling.spotViewProjections);
            float3 radiance = light.colorFlags.rgb * atten * shadowTerm;
            color += shadePbrLight(lightDir, radiance, normal, viewDir, albedo, metallic,
                                   roughness, ao, twoSided);
            continue;
        }
        float shadowTerm = sampleLightShadowTermDeferred(
            light, worldPos, normal, shadowScreenPos, shadow, shadowMap, shadowSampler,
            ubo.lightViewProjection, ubo.shadowParams, ubo.shadowSampling.vsmLightView,
            ubo.shadowSampling.vsmOriginLevels, ubo.shadowSampling.vsmParams,
            vsmPages, vsmPageTable, pointCubes, spotMaps,
            ubo.shadowSampling.spotViewProjections);
        if (light.colorFlags.w < 0.5)
        {
            occluder *= shadowTerm;
            continue;
        }
        color += shadeAreaLight(light, worldPos, normal, viewDir, albedo,
                                metallic, roughness, ao, shadowTerm, twoSided);
    }

    float3 viewPos = mul(ubo.view, float4(worldPos, 1.0)).xyz;
    float viewZ = max(-viewPos.z, ubo.froxelZ.x);
    uint slice = viewZToSlice(viewZ, ubo.froxelZ.x, ubo.froxelZ.y, slices);
    uint cell = froxelIndex(tileX, tileY, slice, tilesX, tilesY);
    uint listed = min(froxelLightCount[cell], kFroxelLightsPerCell);
    for (uint i = 0; i < kFroxelLightsPerCell; ++i)
    {
        if (i >= listed)
        {
            break;
        }
        uint li = froxelLightIndices[cell * kFroxelLightsPerCell + i];
        if (li >= kMaxClusteredLights)
        {
            continue;
        }
        uint word = clusteredReceiverMasks[slot * kClusteredMaskWords + (li >> 5u)];
        if ((word & (1u << (li & 31u))) == 0)
        {
            continue;
        }
        GpuSceneLight light = clusteredLights[li];
        if (light.colorFlags.w >= 0.5)
        {
            float atten = 1.0;
            float3 lightDir = lightDirAndAtten(light, worldPos, atten);
            if (atten <= 0.0 || dot(normal, lightDir) <= 0.0)
            {
                continue;
            }
            float shadowTerm = sampleLightShadowTermDeferred(
                light, worldPos, normal, shadowScreenPos, shadow, shadowMap, shadowSampler,
                ubo.lightViewProjection, ubo.shadowParams, ubo.shadowSampling.vsmLightView,
                ubo.shadowSampling.vsmOriginLevels, ubo.shadowSampling.vsmParams,
                vsmPages, vsmPageTable, pointCubes, spotMaps,
                ubo.shadowSampling.spotViewProjections);
            float3 radiance = light.colorFlags.rgb * atten * shadowTerm;
            color += shadePbrLight(lightDir, radiance, normal, viewDir, albedo, metallic,
                                   roughness, ao, twoSided);
            continue;
        }
        float shadowTerm = sampleLightShadowTermDeferred(
            light, worldPos, normal, shadowScreenPos, shadow, shadowMap, shadowSampler,
            ubo.lightViewProjection, ubo.shadowParams, ubo.shadowSampling.vsmLightView,
            ubo.shadowSampling.vsmOriginLevels, ubo.shadowSampling.vsmParams,
            vsmPages, vsmPageTable, pointCubes, spotMaps,
            ubo.shadowSampling.spotViewProjections);
        occluder *= shadowTerm;
    }

    // Accumulate ambient and indirect/sky radiance before applying shadow-only
    // occluders and clamping negative local lights (Godot 4.x `light_negative`),
    // matching `scene_forward_clustered.glsl` + `tonemap.glsl` so negative fill
    // lights (e.g. `HubDarken*`) darken sky/ambient radiance evenly instead of
    // clipping against direct lights alone.
    color += albedo * ubo.ambientColor.rgb * ao;
    if (ubo.lookFlags.z >= 1.5)
    {
        // Probes store irradiance E = PI * avg(L_i); divide by PI so sky GI
        // stays balanced with direct directional lighting instead of washing
        // elevated surfaces (e.g. hanging props) toward pale blue-gray.
        float sdfgiScale = 1.0 / kSdfgiProbeLambertPi;
        color += albedo * (sampleSdfgiProbeIrradiance(worldPos) * sdfgiScale);
    }
    else if (ubo.lookFlags.z > 0.5)
    {
        color += albedo * computeSdfgiIndirect(pixel.xy, worldPos, normal, ao,
                                               depthWidth, depthHeight);
    }
    else if (ubo.lookFlags.x > 0.5 && ubo.ambientColor.w > 0.0)
    {
        float3 skyIrradiance = proceduralSkyHemisphereIrradiance(
            normal, ubo.skyTopEnergy, ubo.skyHorizonCurve, ubo.skySun,
            activeSunDir(), ubo.skyCover.x);
        color += albedo * (1.0 - metallic) * skyIrradiance *
                 ubo.ambientColor.w * ao;
        if (metallic > 0.0)
        {
            float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
            float specScale = max(1.0 - roughness * 0.5, 0.0);
            color += f0 * skyIrradiance * specScale * ubo.ambientColor.w * ao;
        }
    }
    color *= occluder;
    color = max(color, float3(0.0, 0.0, 0.0));
    if (ubo.lookFlags.y > 0.5 && roughness < 0.45)
    {
        color += traceSsr(worldPos, normal, viewDir, depthWidth, depthHeight) *
                 (1.0 - roughness);
    }
    if (ubo.lookFlags.w > 0.5)
    {
        // HDR glow above 1.0 scaled by world.tscn glow_strength, glow_bloom,
        // and glow_levels/3. Do not sample raw unlit G-buffer albedo here or
        // snow washes white even in shadow.
        float3 excess = max(color - float3(1.0, 1.0, 1.0), float3(0.0, 0.0, 0.0));
        color += excess * ubo.glowLut.x * ubo.glowLut.y * max(ubo.glowLut.z, 0.0);
    }
    return float4(finalizeWorldDisplay(color), 1.0);
}
