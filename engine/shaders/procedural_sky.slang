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
                             bool applyBackgroundEnergy)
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

    // Subtle paper cloud wisps matching world.tscn ProceduralSkyMaterial sky_cover.
    if (d.z > 0.02)
    {
        float2 skyUv = d.xy / (d.z + 0.35);
        float cloud = paperNoise3(float3(skyUv * 1.4, 0.25));
        float wisp = smoothstep(0.56, 0.78, cloud) * saturate(d.z * 2.5);
        col = lerp(col, skySrgbToLinear(float3(0.95, 0.96, 0.99)), wisp * 0.22);
    }

    // Angular sun disc and warm atmospheric halo from sun_angle_max / sun_curve.
    float cosTheta = saturate(dot(d, sunDir));
    float angleRad = max(skySun.x, 0.5) * 0.01745329;
    float sunCos = cos(angleRad);
    float sunDisc = smoothstep(sunCos, min(sunCos + 0.012, 0.9999), cosTheta);
    float sunHalo = pow(cosTheta, lerp(4.0, 24.0, saturate(skySun.y)));
    col += float3(1.0, 0.93, 0.72) *
           (sunDisc * 0.45 * sunDiscWeight + sunHalo * 0.14 * max(skySun.y, 0.05));
    return col * energy;
}

float3 proceduralSkyEval(float3 dir, float4 skyTopEnergy, float4 skyHorizonCurve,
                         float4 skySun, float3 sunDir, float sunDiscWeight)
{
    return proceduralSkyRadiance(dir, skyTopEnergy, skyHorizonCurve, skySun,
                                 sunDir, sunDiscWeight, true);
}

// Cosine-weighted hemisphere average sky radiance matching Godot
// AMBIENT_SOURCE_SKY sampling of the baked ProceduralSky radiance cubemap.
// Godot 4.4 (`render_forward_clustered.cpp`) multiplies the radiance cubemap
// by `bg_energy_multiplier`, so `applyBackgroundEnergy` must be true here.
float3 proceduralSkyHemisphereIrradiance(float3 normal, float4 skyTopEnergy,
                                         float4 skyHorizonCurve, float4 skySun,
                                         float3 sunDir)
{
    float3 n = normalize(normal);
    float3 upRef = abs(n.z) < 0.95 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
    float3 tx = normalize(cross(upRef, n));
    float3 ty = cross(n, tx);

    // Smooth symmetric 13-tap cosine-biased hemisphere sample set (no sign flip
    // across n.z == 0, matching Godot MAX_ROUGHNESS_LOD cubemap convolution).
    float3 sum = float3(0.0, 0.0, 0.0);
    sum += proceduralSkyRadiance(n, skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.16;
    sum += proceduralSkyRadiance(normalize(n + tx * 0.65), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.08;
    sum += proceduralSkyRadiance(normalize(n - tx * 0.65), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.08;
    sum += proceduralSkyRadiance(normalize(n + ty * 0.65), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.08;
    sum += proceduralSkyRadiance(normalize(n - ty * 0.65), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.08;
    sum += proceduralSkyRadiance(normalize(n + tx * 0.90 + ty * 0.90), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.065;
    sum += proceduralSkyRadiance(normalize(n - tx * 0.90 + ty * 0.90), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.065;
    sum += proceduralSkyRadiance(normalize(n + tx * 0.90 - ty * 0.90), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.065;
    sum += proceduralSkyRadiance(normalize(n - tx * 0.90 - ty * 0.90), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.065;
    sum += proceduralSkyRadiance(normalize(n + tx * 1.40), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.065;
    sum += proceduralSkyRadiance(normalize(n - tx * 1.40), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.065;
    sum += proceduralSkyRadiance(normalize(n + ty * 1.40), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.065;
    sum += proceduralSkyRadiance(normalize(n - ty * 1.40), skyTopEnergy, skyHorizonCurve, skySun, sunDir, 0.0, true) * 0.065;
    // Godot cubemap_filter.glsl normalizes by total weight (color /= color.w),
    // and scene_forward_clustered.glsl multiplies directly by albedo without 1/PI.
    return sum;
}
