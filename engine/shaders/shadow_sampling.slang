// Shared 2x2 hardware comparison PCF for directional VSM pages, point cubes,
// and spot maps. Bindings stay in the including shader.

float sampleCmp2x2(Texture2D<float> map, SamplerComparisonState samp, float2 uv,
                   float refDepth, float texel)
{
    float shadow = 0.0;
    shadow += map.SampleCmp(samp, uv + float2(-texel, -texel), refDepth);
    shadow += map.SampleCmp(samp, uv + float2(texel, -texel), refDepth);
    shadow += map.SampleCmp(samp, uv + float2(-texel, texel), refDepth);
    shadow += map.SampleCmp(samp, uv + float2(texel, texel), refDepth);
    return shadow * 0.25;
}

float sampleCmpArray2x2(Texture2DArray<float> map, SamplerComparisonState samp,
                        float2 uv, uint layer, float refDepth, float texel)
{
    float shadow = 0.0;
    shadow += map.SampleCmp(samp, float3(uv + float2(-texel, -texel), layer), refDepth);
    shadow += map.SampleCmp(samp, float3(uv + float2(texel, -texel), layer), refDepth);
    shadow += map.SampleCmp(samp, float3(uv + float2(-texel, texel), layer), refDepth);
    shadow += map.SampleCmp(samp, float3(uv + float2(texel, texel), layer), refDepth);
    return shadow * 0.25;
}

float sampleCmpCube2x2(TextureCubeArray<float> map, SamplerComparisonState samp,
                       float3 dir, uint cubeIndex, float refDepth, float texel)
{
    float3 n = normalize(dir);
    float3 up = abs(n.z) < 0.999 ? float3(0.0, 0.0, 1.0) : float3(0.0, 1.0, 0.0);
    float3 t = normalize(cross(up, n));
    float3 b = cross(n, t);
    float shadow = 0.0;
    shadow += map.SampleCmp(samp, float4(normalize(n + (-t - b) * texel), cubeIndex), refDepth);
    shadow += map.SampleCmp(samp, float4(normalize(n + (t - b) * texel), cubeIndex), refDepth);
    shadow += map.SampleCmp(samp, float4(normalize(n + (-t + b) * texel), cubeIndex), refDepth);
    shadow += map.SampleCmp(samp, float4(normalize(n + (t + b) * texel), cubeIndex), refDepth);
    return shadow * 0.25;
}

float vsmClipmapRadius(uint level)
{
    return exp2(float(level + 1u));
}

float vsmInterleavedGradientNoise(float2 p)
{
    return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));
}

float2 vsmSafeSingleTapUv(float2 uv, float texel)
{
    // Outermost texel centers sit at 0.5 * texel and 1.0 - 0.5 * texel.
    // A 0.05 * texel margin guarantees zero CLAMP_TO_BORDER white weight
    // even under floating-point rounding.
    float lo = 0.55 * texel;
    float hi = 1.0 - lo;
    return clamp(uv, float2(lo, lo), float2(hi, hi));
}

float sampleVsmPagesImpl(float3 worldPos, float4x4 lightView, float4 originLevels,
                         float4 vsmParams, Texture2DArray<float> pages,
                         StructuredBuffer<uint> pageTable, SamplerComparisonState samp,
                         float shadowBlur, float3 worldNormal, float2 screenPos,
                         bool useDeferredSoftSun)
{
    if (vsmParams.w < 0.5)
    {
        return 1.0;
    }
    float effectiveBlur = shadowBlur > 0.0 ? shadowBlur : 1.0;
    bool softSun = useDeferredSoftSun && effectiveBlur > 4.0;
    bool deferredSun = useDeferredSoftSun;
    // Match Godot 4 DirectionalLight3D default shadow_normal_bias = 2.0 texels
    // along the receiver normal (Sun ~2.5 cm, wider orthogonal SunSoft ~4.5 cm).
    float3 samplePos = deferredSun
                           ? (worldPos + worldNormal * (softSun ? 0.045 : 0.025))
                           : worldPos;
    float3 lightPos = mul(lightView, float4(samplePos, 1.0)).xyz;
    uint firstLevel = uint(originLevels.w + 0.5);
    uint lastLevel = uint(vsmParams.x + 0.5);
    uint pagesPerAxis = uint(vsmParams.y + 0.5);
    if (pagesPerAxis == 0u)
    {
        pagesPerAxis = 128u;
    }
    uint chosen = lastLevel + 1u;
    uint physical = 0xFFFFFFFFu;
    uint chosenPageX = 0u;
    uint chosenPageY = 0u;
    uint chosenLevelBase = 0u;
    for (uint level = firstLevel; level <= lastLevel; ++level)
    {
        float radius = vsmClipmapRadius(level);
        float2 uv = lightPos.xy / (2.0 * radius) + 0.5;
        if (uv.x < 0.0 || uv.x >= 1.0 || uv.y < 0.0 || uv.y >= 1.0)
        {
            continue;
        }
        float2 scaled = uv * float(pagesPerAxis);
        uint pageX = uint(scaled.x);
        uint pageY = uint(scaled.y);
        uint local = level - firstLevel;
        uint levelBase = local * pagesPerAxis * pagesPerAxis;
        uint virt = levelBase + pageY * pagesPerAxis + pageX;
        uint slot = 0xFFFFFFFFu;
        if (virt < 81920u)
        {
            slot = pageTable[virt];
        }
        // This level contains the receiver but has no physical page. A coarser
        // mapped page still has the right rectangle; only a miss at every
        // level stays fully lit.
        if (slot == 0xFFFFFFFFu)
        {
            continue;
        }
        chosen = level;
        physical = slot;
        chosenPageX = pageX;
        chosenPageY = pageY;
        chosenLevelBase = levelBase;
        break;
    }
    if (chosen > lastLevel)
    {
        return 1.0;
    }
    float radius = vsmClipmapRadius(chosen);
    float2 uv = lightPos.xy / (2.0 * radius) + 0.5;
    float2 scaled = uv * float(pagesPerAxis);
    float texel = vsmParams.z;
    if (texel <= 0.0)
    {
        texel = 1.0 / 128.0;
    }
    // Same numbers as k_vsm_near_plane / k_vsm_far_plane / k_vsm_receiver_bias_world.
    // `bias` is the perspective shadowParams.x (0.002). Subtracting that from
    // this linear map is ~4 m and lifts a canopy off the ground.
    const float kVsmNear = 0.05;
    const float kVsmFar = 2048.0;
    const float kVsmWorldBias = 0.05;
    float dist = -lightPos.z - kVsmWorldBias;
    float refDepth = saturate((dist - kVsmNear) / (kVsmFar - kVsmNear));

    // Cross-page rotated Vogel-disk soft PCF scaled by per-light shadowBlur.
    // Each tap resolves into neighboring mapped pages across borders so page
    // seams stay completely invisible, and clamps strictly inside
    // [0.55 * texel, 1.0 - 0.55 * texel] so CLAMP_TO_BORDER white never leaks.
    const float kGoldenAngle = 2.39996323;
    static const float2 kDeferredPoisson4[4] = {
        float2(-0.7728, -0.3274),
        float2( 0.7757, -0.6308),
        float2(-0.0773, -0.7624),
        float2( 0.2830,  0.2411)
    };
    static const float2 kDeferredPoisson8[8] = {
        float2( 0.0581, -0.7656),
        float2(-0.1255,  0.2711),
        float2(-0.3049, -0.6957),
        float2(-0.8533,  0.1644),
        float2( 0.0220, -0.8702),
        float2(-0.3680,  0.3837),
        float2( 0.8061, -0.1992),
        float2( 0.9802,  0.1881)
    };
    static const float2 kSoftSunPoisson8[8] = {
        float2(-0.0833, -0.6874),
        float2(-0.0873,  0.2406),
        float2(-0.2986, -0.4166),
        float2(-0.4713,  0.1955),
        float2(-0.1304, -0.7725),
        float2(-0.2460,  0.3366),
        float2( 0.5728, -0.2672),
        float2( 0.9396, -0.0152)
    };
    int tapCount = deferredSun ? 8 : 16;
    float filterTexels = softSun ? clamp(2.15 * effectiveBlur, 1.5, 20.0)
                                 : (deferredSun ? clamp(3.85 * effectiveBlur, 1.5, 8.0)
                                                : clamp(1.25 * effectiveBlur, 1.5, 6.0));
    float angleOffset = deferredSun
                            ? (2.2200 - vsmInterleavedGradientNoise(screenPos) * 6.28318531)
                            : (vsmInterleavedGradientNoise(lightPos.xy * 128.0) * 6.28318531);
    float cosAng = cos(angleOffset);
    float sinAng = sin(angleOffset);

    // Tangent-plane receiver bias from the G-buffer normal keeps wide deferred
    // taps on sloped ground from self-shadowing open sunlit snow.
    float2 slopeXY = float2(0.0, 0.0);
    float worldPerTexel = 0.0;
    if (deferredSun)
    {
        float3 lightNormal = mul((float3x3)lightView, worldNormal);
        float nz = max(lightNormal.z, 0.35);
        slopeXY = clamp(lightNormal.xy / nz, float2(-2.0, -2.0), float2(2.0, 2.0));
        worldPerTexel = texel * (2.0 * radius / float(pagesPerAxis));
    }

    float shadowSum = 0.0;
    [loop]
    for (int i = 0; i < tapCount; ++i)
    {
        float2 offsetTexels;
        if (deferredSun)
        {
            float2 p = softSun ? kSoftSunPoisson8[i] : kDeferredPoisson8[i];
            offsetTexels = float2(p.x * cosAng - p.y * sinAng,
                                  p.x * sinAng + p.y * cosAng) * filterTexels;
        }
        else
        {
            float r = sqrt((float(i) + 0.5) / float(tapCount)) * filterTexels;
            float theta = float(i) * kGoldenAngle + angleOffset;
            offsetTexels = float2(cos(theta), sin(theta)) * r;
        }
        float2 tapScaled = scaled + offsetTexels * texel;
        int2 tapPage = int2(floor(tapScaled));
        uint tapSlot = physical;
        float2 tapUv;
        if (tapPage.x == int(chosenPageX) && tapPage.y == int(chosenPageY))
        {
            float2 local = tapScaled - float2(float(chosenPageX), float(chosenPageY));
            tapUv = float2(local.x, 1.0 - local.y);
        }
        else if (tapPage.x >= 0 && tapPage.y >= 0 &&
                 tapPage.x < int(pagesPerAxis) && tapPage.y < int(pagesPerAxis))
        {
            uint tapVirt = chosenLevelBase + uint(tapPage.y) * pagesPerAxis + uint(tapPage.x);
            uint neighborSlot = (tapVirt < 81920u) ? pageTable[tapVirt] : 0xFFFFFFFFu;
            if (neighborSlot != 0xFFFFFFFFu)
            {
                tapSlot = neighborSlot;
                float2 local = frac(tapScaled);
                tapUv = float2(local.x, 1.0 - local.y);
            }
            else
            {
                // Neighbor page unmapped: fall back to current page edge.
                float2 local = clamp(tapScaled - float2(float(chosenPageX), float(chosenPageY)),
                                     float2(0.0, 0.0), float2(1.0, 1.0));
                tapUv = float2(local.x, 1.0 - local.y);
            }
        }
        else
        {
            float2 local = clamp(tapScaled - float2(float(chosenPageX), float(chosenPageY)),
                                 float2(0.0, 0.0), float2(1.0, 1.0));
            tapUv = float2(local.x, 1.0 - local.y);
        }
        tapUv = vsmSafeSingleTapUv(tapUv, texel);
        float tapRefDepth = refDepth;
        if (deferredSun)
        {
            float dz = clamp(dot(slopeXY, offsetTexels * worldPerTexel), -0.5, 0.5);
            float tapDist = -lightPos.z + dz - kVsmWorldBias;
            tapRefDepth = saturate((tapDist - kVsmNear) / (kVsmFar - kVsmNear));
        }
        shadowSum += pages.SampleCmpLevelZero(samp, float3(tapUv, tapSlot), tapRefDepth);
    }
    float result = shadowSum * (1.0 / float(tapCount));
    if (deferredSun)
    {
        float2 centerLocal = scaled - float2(float(chosenPageX), float(chosenPageY));
        float2 centerUv = vsmSafeSingleTapUv(float2(centerLocal.x, 1.0 - centerLocal.y), texel);
        float centerShadow = pages.SampleCmpLevelZero(samp, float3(centerUv, physical), refDepth);
        if (softSun)
        {
            result = lerp(result, min(result, centerShadow), 0.60);
        }
        else
        {
            result = lerp(result, min(result, centerShadow), 0.04);
        }
    }
    return result;
}

float sampleVsmPages(float3 worldPos, float4x4 lightView, float4 originLevels,
                     float4 vsmParams, Texture2DArray<float> pages,
                     StructuredBuffer<uint> pageTable, SamplerComparisonState samp,
                     float shadowBlur)
{
    return sampleVsmPagesImpl(worldPos, lightView, originLevels, vsmParams, pages,
                              pageTable, samp, shadowBlur, float3(0.0, 0.0, 1.0),
                              float2(0.0, 0.0), false);
}

float samplePointCubeShadow(GpuSceneLight light, float3 worldPos,
                            TextureCubeArray<float> cubes, SamplerComparisonState samp,
                            float bias, float texel)
{
    float3 toPoint = worldPos - light.positionType.xyz;
    float dist = length(toPoint);
    float range = light.emitRange.w;
    if (range <= 1e-5 || dist >= range)
    {
        return 1.0;
    }
    uint slot = uint(light.axisX.w - 2.0 + 0.5);
    float far = max(range, 0.06);
    float nearP = 0.05;
    float z = max(dist, nearP);
    float a = far / (far - nearP);
    float b = -(far * nearP) / (far - nearP);
    float clipZ = a + b / z;
    return sampleCmpCube2x2(cubes, samp, toPoint, slot, clipZ - bias, texel);
}

float sampleSpotShadow(GpuSceneLight light, float3 worldPos, float4x4 spotVP,
                       Texture2DArray<float> spots, SamplerComparisonState samp,
                       float bias, float texel, uint slot)
{
    float4 clip = mul(spotVP, float4(worldPos, 1.0));
    if (clip.w <= 0.0)
    {
        return 1.0;
    }
    float3 ndc = clip.xyz / clip.w;
    float2 uv = ndc.xy * 0.5 + 0.5;
    uv.y = 1.0 - uv.y;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
    {
        return 1.0;
    }
    return sampleCmpArray2x2(spots, samp, uv, slot, ndc.z - bias, texel);
}

float sampleLightShadowTermDeferred(GpuSceneLight light, float3 worldPos,
                                    float3 worldNormal, float2 screenPos,
                                    float directional, Texture2D<float> classicMap,
                                    SamplerComparisonState samp,
                                    float4x4 classicVP, float4 shadowParams,
                                    float4x4 vsmLightView, float4 vsmOriginLevels,
                                    float4 vsmParams, Texture2DArray<float> vsmPages,
                                    StructuredBuffer<uint> pageTable,
                                    TextureCubeArray<float> pointCubes,
                                    Texture2DArray<float> spotMaps,
                                    float4x4 spotViewProjections[8])
{
    float code = light.axisX.w;
    if (code < 0.5)
    {
        return 1.0;
    }
    if (code < 1.5)
    {
        if (vsmParams.w > 0.5)
        {
            float shadowBlur = light.coneArea.z > 0.0 ? light.coneArea.z : 1.0;
            float vsmShadow = sampleVsmPagesImpl(worldPos, vsmLightView, vsmOriginLevels,
                                                 vsmParams, vsmPages, pageTable, samp,
                                                 shadowBlur, worldNormal, screenPos, true);
            return min(vsmShadow, directional);
        }
        return directional;
    }
    if (code < 9.5)
    {
        return samplePointCubeShadow(light, worldPos, pointCubes, samp, shadowParams.x,
                                     1.0 / 512.0);
    }
    uint slot = uint(code - 10.0 + 0.5);
    if (slot >= 8u)
    {
        return 1.0;
    }
    return sampleSpotShadow(light, worldPos, spotViewProjections[slot], spotMaps, samp,
                            shadowParams.x, 1.0 / 512.0, slot);
}

float sampleLightShadowTerm(GpuSceneLight light, float3 worldPos, float directional,
                            Texture2D<float> classicMap, SamplerComparisonState samp,
                            float4x4 classicVP, float4 shadowParams,
                            float4x4 vsmLightView, float4 vsmOriginLevels, float4 vsmParams,
                            Texture2DArray<float> vsmPages, StructuredBuffer<uint> pageTable,
                            TextureCubeArray<float> pointCubes, Texture2DArray<float> spotMaps,
                            float4x4 spotViewProjections[8])
{
    float code = light.axisX.w;
    if (code < 0.5)
    {
        return 1.0;
    }
    if (code < 1.5)
    {
        if (vsmParams.w > 0.5)
        {
            float shadowBlur = light.coneArea.z > 0.0 ? light.coneArea.z : 1.0;
            float vsmShadow = sampleVsmPages(worldPos, vsmLightView, vsmOriginLevels, vsmParams,
                                             vsmPages, pageTable, samp, shadowBlur);
            return min(vsmShadow, directional);
        }
        return directional;
    }
    if (code < 9.5)
    {
        return samplePointCubeShadow(light, worldPos, pointCubes, samp, shadowParams.x,
                                     1.0 / 512.0);
    }
    uint slot = uint(code - 10.0 + 0.5);
    if (slot >= 8u)
    {
        return 1.0;
    }
    return sampleSpotShadow(light, worldPos, spotViewProjections[slot], spotMaps, samp,
                            shadowParams.x, 1.0 / 512.0, slot);
}
