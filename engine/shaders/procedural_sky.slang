// Single procedural sky model shared by deferred lighting (background + the
// legacy screen-space SDFGI approximation) and SDFGI surface-voxel light
// injection. Inputs come from EnvironmentComponent via the uniform fields:
//   skyTopEnergy    rgb = sky_top,      w = sky_energy
//   skyHorizonCurve rgb = sky_horizon,  w = sky_curve
//   skySun          x = sun_angle_max (deg), y = sun_curve, z = background_energy
// `sunDiscWeight` scales the angular sun disc only (1 = deferred background;
// 0 = sky-irradiance integration, where the sun arrives as direct light).

float paperHash31(float3 p)
{
    p = frac(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return frac((p.x + p.y) * p.z);
}

float paperNoise3(float3 p)
{
    float3 i = floor(p);
    float3 f = frac(p);
    float3 u = f * f * (3.0 - 2.0 * f);
    float n000 = paperHash31(i + float3(0.0, 0.0, 0.0));
    float n100 = paperHash31(i + float3(1.0, 0.0, 0.0));
    float n010 = paperHash31(i + float3(0.0, 1.0, 0.0));
    float n110 = paperHash31(i + float3(1.0, 1.0, 0.0));
    float n001 = paperHash31(i + float3(0.0, 0.0, 1.0));
    float n101 = paperHash31(i + float3(1.0, 0.0, 1.0));
    float n011 = paperHash31(i + float3(0.0, 1.0, 1.0));
    float n111 = paperHash31(i + float3(1.0, 1.0, 1.0));
    float nx00 = lerp(n000, n100, u.x);
    float nx10 = lerp(n010, n110, u.x);
    float nx01 = lerp(n001, n101, u.x);
    float nx11 = lerp(n011, n111, u.x);
    float nxy0 = lerp(nx00, nx10, u.y);
    float nxy1 = lerp(nx01, nx11, u.y);
    return lerp(nxy0, nxy1, u.z);
}

float3 skySrgbToLinear(float3 c)
{
    float3 s = saturate(c);
    float3 lo = s / 12.92;
    float3 hi = pow((s + 0.055) / 1.055, float3(2.4, 2.4, 2.4));
    return select(s <= 0.04045, lo, hi);
}

float3 proceduralSkyRadiance(float3 dir, float4 skyTopEnergy, float4 skyHorizonCurve,
                             float4 skySun, float3 sunDir, float sunDiscWeight,
                             bool applyBackgroundEnergy,
                             float skyCoverOpacity = 0.0)
{
    float3 d = normalize(dir);
    float energy = skyTopEnergy.w * (applyBackgroundEnergy ? max(skySun.z, 0.01) : 1.0);

    if (d.z < 0.0)
    {
        float vAngle = acos(clamp(d.z, -1.0, 1.0));
        float gc = saturate((vAngle - 1.57079633) / 1.57079633);
        float gt = clamp(1.0 - pow(saturate(1.0 - gc), 1.0 / 0.02), 0.0, 1.0);
        float3 groundHorizonLin = skySrgbToLinear(float3(0.64625, 0.65575, 0.67075));
        float3 groundBottomLin = skySrgbToLinear(float3(0.2, 0.169, 0.133));
        float3 groundCol = lerp(groundHorizonLin, groundBottomLin, gt);
        return groundCol * energy;
    }

    float vAngle = acos(clamp(d.z, -1.0, 1.0));
    float c = saturate(1.0 - vAngle / 1.57079633);
    float curve = max(skyHorizonCurve.w, 0.01);
    float t = clamp(1.0 - pow(saturate(1.0 - c), 1.0 / curve), 0.0, 1.0);
    float3 skyTopLin = skySrgbToLinear(skyTopEnergy.rgb);
    float3 skyHorizonLin = skySrgbToLinear(skyHorizonCurve.rgb);
    float3 col = lerp(skyHorizonLin, skyTopLin, t);

    // Additive cloud layer matching Godot ProceduralSkyMaterial sky_cover
    // (`sky_material.cpp`: `sky += sky_cover.rgb * sky_cover_modulate.rgb *
    // sky_cover.a * sky_cover_modulate.a`). Coverage/alpha opacity is linear
    // (never sRGB-decoded), and binary white clouds average linearly to `cover`.
    if (skyCoverOpacity > 0.0 && d.z > 0.02)
    {
        float2 skyUv = d.xy / (d.z + 0.35);
        float cloud = paperNoise3(float3(skyUv * 1.4, 0.25));
        float wisp = smoothstep(0.42, 0.72, cloud) * saturate(d.z * 2.5);
        float cover = saturate(skyCoverOpacity);
        col += float3(1.0, 1.0, 1.0) * (cover * lerp(0.5, 2.0, wisp));
    }

    // Angular sun disc bounded inside sun_angle_max (matching Godot 4.4
    // `sky_material.cpp`; no broad atmospheric halo outside sun_angle_max).
    float cosTheta = saturate(dot(d, sunDir));
    float angleRad = max(skySun.x, 0.5) * 0.01745329;
    float sunCos = cos(angleRad);
    float sunDisc = smoothstep(sunCos, min(sunCos + 0.012, 0.9999), cosTheta);
    col += float3(1.0, 0.93, 0.72) * (sunDisc * 0.45 * sunDiscWeight);
    return col * energy;
}

float3 proceduralSkyEval(float3 dir, float4 skyTopEnergy, float4 skyHorizonCurve,
                         float4 skySun, float3 sunDir, float sunDiscWeight)
{
    return proceduralSkyRadiance(dir, skyTopEnergy, skyHorizonCurve, skySun,
                                 sunDir, sunDiscWeight, true);
}

// Analytic sky/ground gradient without per-tap 3D noise for smooth hemisphere
// irradiance convolution.
float3 proceduralSkyBaseRadiance(float3 dir, float4 skyTopEnergy,
                                 float4 skyHorizonCurve, float4 skySun,
                                 float3 sunDir, bool applyBackgroundEnergy,
                                 float skyCoverOpacity = 0.0)
{
    float3 d = normalize(dir);
    float energy = skyTopEnergy.w * (applyBackgroundEnergy ? max(skySun.z, 0.01) : 1.0);

    if (d.z < 0.0)
    {
        float vAngle = acos(clamp(d.z, -1.0, 1.0));
        float gc = saturate((vAngle - 1.57079633) / 1.57079633);
        float gt = clamp(1.0 - pow(saturate(1.0 - gc), 1.0 / 0.02), 0.0, 1.0);
        float3 groundHorizonLin = skySrgbToLinear(float3(0.64625, 0.65575, 0.67075));
        float3 groundBottomLin = skySrgbToLinear(float3(0.2, 0.169, 0.133));
        float3 groundCol = lerp(groundHorizonLin, groundBottomLin, gt);
        return groundCol * energy;
    }

    float vAngle = acos(clamp(d.z, -1.0, 1.0));
    float c = saturate(1.0 - vAngle / 1.57079633);
    float curve = max(skyHorizonCurve.w, 0.01);
    float t = clamp(1.0 - pow(saturate(1.0 - c), 1.0 / curve), 0.0, 1.0);
    float3 skyTopLin = skySrgbToLinear(skyTopEnergy.rgb);
    float3 skyHorizonLin = skySrgbToLinear(skyHorizonCurve.rgb);
    float3 col = lerp(skyHorizonLin, skyTopLin, t);

    // Match Godot ProceduralSkyMaterial additive sky_cover across the upper
    // hemisphere (`sky_material.cpp`: opacity/alpha and white-cloud area
    // coverage add linearly in linear radiance space, never sRGB-decoded).
    // No broad sun halo in diffuse irradiance because Godot bounds sun
    // radiance inside sun_angle_max.
    if (skyCoverOpacity > 0.0)
    {
        float cover = saturate(skyCoverOpacity);
        col += float3(cover, cover, cover);
    }

    return col * energy;
}

// Smooth cosine-weighted hemisphere average sky radiance matching Godot 4.4
// AMBIENT_SOURCE_SKY sampling of the baked ProceduralSky radiance cubemap
// (`cubemap_filter.glsl` MAX_ROUGHNESS_LOD). Fixed world-space Fibonacci
// directions avoid tangent-frame flips and horizon banding on curved geometry.
float3 proceduralSkyHemisphereIrradiance(float3 normal, float4 skyTopEnergy,
                                         float4 skyHorizonCurve, float4 skySun,
                                         float3 sunDir,
                                         float skyCoverOpacity = 0.0)
{
    float3 n = normalize(normal);
    float3 sum = float3(0.0, 0.0, 0.0);
    float weightSum = 0.0;
    const int kSamples = 32;
    const float kGoldenAngle = 2.39996323;
    for (int i = 0; i < kSamples; ++i)
    {
        float fi = float(i) + 0.5;
        float z = 1.0 - 2.0 * fi / float(kSamples);
        float r = sqrt(max(1.0 - z * z, 0.0));
        float phi = kGoldenAngle * fi;
        float3 d = float3(r * cos(phi), r * sin(phi), z);
        float w = dot(n, d);
        if (w > 0.0)
        {
            sum += proceduralSkyBaseRadiance(d, skyTopEnergy, skyHorizonCurve,
                                             skySun, sunDir, true,
                                             skyCoverOpacity) * w;
            weightSum += w;
        }
    }
    return weightSum > 1e-5 ? (sum / weightSum) : float3(0.0, 0.0, 0.0);
}
