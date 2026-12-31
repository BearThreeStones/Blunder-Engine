// Step 3 SDFGI: sparser 16^3 probe grid per cascade (1 probe at the center of
// each 4x4x4 voxel block), tracing a fixed uniform Fibonacci-sphere ray set
// through the SDF cascades with cross-cascade promotion, procedural sky miss
// (sun disc excluded), one-bounce feedback from the previous frame's probes,
// and temporal accumulation (reset per cascade when that cascade recenters).
//
// Output: this cascade's 16^3 RGBA16F probe volume:
//   rgb = incoming diffuse irradiance
//   a   = temporal history weight in [currentBlend, 1.0]

#include "procedural_sky.slang"
#include "sdfgi_cascade_common.slang"

[[vk::push_constant]]
ConstantBuffer<SdfgiCascadePushData> push;

[[vk::binding(0, 0)]]
ConstantBuffer<SdfgiProbeUniforms> probe;

[[vk::binding(1, 0)]]
Texture3D<float4> sdfCascade0;

[[vk::binding(2, 0)]]
Texture3D<float4> sdfCascade1;

[[vk::binding(3, 0)]]
Texture3D<float4> sdfCascade2;

[[vk::binding(4, 0)]]
Texture3D<float4> sdfCascade3;

[[vk::binding(5, 0)]]
Texture3D<float4> radianceCascade0;

[[vk::binding(6, 0)]]
Texture3D<float4> radianceCascade1;

[[vk::binding(7, 0)]]
Texture3D<float4> radianceCascade2;

[[vk::binding(8, 0)]]
Texture3D<float4> radianceCascade3;

[[vk::binding(9, 0)]]
Texture3D<float4> probeHistory0;

[[vk::binding(10, 0)]]
Texture3D<float4> probeHistory1;

[[vk::binding(11, 0)]]
Texture3D<float4> probeHistory2;

[[vk::binding(12, 0)]]
Texture3D<float4> probeHistory3;

[[vk::binding(13, 0)]]
SamplerState linearSampler;

[[vk::binding(14, 0)]]
RWTexture3D<float4> probeVolume;

static const float kSdfgiPi = 3.14159265;
static const float kSdfgiGoldenAngle = 2.39996323;
static const uint kSdfgiProbeRayCount = 32u;
static const float kSdfgiProbeMaxIrradiance = 65000.0;

// Symmetric finite clamp: keeps negative-light contributions signed while
// bounding magnitude to what RGBA16F can store.
float3 sdfgiClampSignedIrradiance(float3 v)
{
    return clamp(v, float3(-kSdfgiProbeMaxIrradiance, -kSdfgiProbeMaxIrradiance,
                           -kSdfgiProbeMaxIrradiance),
                 float3(kSdfgiProbeMaxIrradiance, kSdfgiProbeMaxIrradiance,
                        kSdfgiProbeMaxIrradiance));
}

bool sdfgiCascadeHistoryValid(uint level)
{
    if (level == 0u) return probe.historyValid.x > 0.5;
    if (level == 1u) return probe.historyValid.y > 0.5;
    if (level == 2u) return probe.historyValid.z > 0.5;
    return probe.historyValid.w > 0.5;
}

float4 sdfgiSampleSdfAlbedo(uint level, float3 uvw)
{
    if (level == 0u) return sdfCascade0.SampleLevel(linearSampler, uvw, 0.0);
    if (level == 1u) return sdfCascade1.SampleLevel(linearSampler, uvw, 0.0);
    if (level == 2u) return sdfCascade2.SampleLevel(linearSampler, uvw, 0.0);
    return sdfCascade3.SampleLevel(linearSampler, uvw, 0.0);
}

float4 sdfgiSampleRadiance(uint level, float3 uvw)
{
    if (level == 0u) return radianceCascade0.SampleLevel(linearSampler, uvw, 0.0);
    if (level == 1u) return radianceCascade1.SampleLevel(linearSampler, uvw, 0.0);
    if (level == 2u) return radianceCascade2.SampleLevel(linearSampler, uvw, 0.0);
    return radianceCascade3.SampleLevel(linearSampler, uvw, 0.0);
}

float4 sdfgiSampleProbeHistory(uint level, float3 uvw)
{
    if (level == 0u) return probeHistory0.SampleLevel(linearSampler, uvw, 0.0);
    if (level == 1u) return probeHistory1.SampleLevel(linearSampler, uvw, 0.0);
    if (level == 2u) return probeHistory2.SampleLevel(linearSampler, uvw, 0.0);
    return probeHistory3.SampleLevel(linearSampler, uvw, 0.0);
}

float4 sdfgiLoadProbeHistory(uint level, int3 coord)
{
    int3 c = clamp(coord, int3(0, 0, 0), int3(int(kSdfgiProbeResolution) - 1));
    int4 lc = int4(c, 0);
    if (level == 0u) return probeHistory0.Load(lc);
    if (level == 1u) return probeHistory1.Load(lc);
    if (level == 2u) return probeHistory2.Load(lc);
    return probeHistory3.Load(lc);
}

// UVW of `pos` in `level`'s 64^3 SDF/radiance volume, or false when outside
// the half-voxel-inset interior where trilinear samples are backed by voxels.
bool sdfgiVoxelLevelUvw(uint level, float3 pos, out float3 uvw)
{
    float4 oc = probe.cascadeOriginCell[level];
    float extent = oc.w * float(kSdfgiCascadeResolution);
    uvw = (pos - oc.xyz) / max(extent, 1e-6);
    float inset = 0.5 / float(kSdfgiCascadeResolution);
    return all(uvw >= float3(inset, inset, inset)) &&
           all(uvw <= float3(1.0 - inset, 1.0 - inset, 1.0 - inset));
}

// UVW of `pos` in `level`'s 16^3 probe volume.
bool sdfgiProbeLevelUvw(uint level, float3 pos, out float3 uvw)
{
    float4 oc = probe.cascadeOriginCell[level];
    float extent = oc.w * float(kSdfgiCascadeResolution);
    uvw = (pos - oc.xyz) / max(extent, 1e-6);
    return all(uvw >= float3(0.0, 0.0, 0.0)) &&
           all(uvw <= float3(1.0, 1.0, 1.0));
}

float3 sdfgiEstimateSdfGradient(uint level, float3 pos, float3 fallbackDir)
{
    float4 oc = probe.cascadeOriginCell[level];
    float extent = max(oc.w * float(kSdfgiCascadeResolution), 1e-6);
    float du = 1.0 / float(kSdfgiCascadeResolution);
    float3 uvw = saturate((pos - oc.xyz) / extent);
    float gx = sdfgiSampleSdfAlbedo(level, saturate(uvw + float3(du, 0.0, 0.0))).a -
               sdfgiSampleSdfAlbedo(level, saturate(uvw - float3(du, 0.0, 0.0))).a;
    float gy = sdfgiSampleSdfAlbedo(level, saturate(uvw + float3(0.0, du, 0.0))).a -
               sdfgiSampleSdfAlbedo(level, saturate(uvw - float3(0.0, du, 0.0))).a;
    float gz = sdfgiSampleSdfAlbedo(level, saturate(uvw + float3(0.0, 0.0, du))).a -
               sdfgiSampleSdfAlbedo(level, saturate(uvw - float3(0.0, 0.0, du))).a;
    float3 g = float3(gx, gy, gz);
    float len = length(g);
    if (len < 1e-5)
    {
        return fallbackDir;
    }
    return g / len;
}

float3 sdfgiEvalSkyMiss(float3 dir)
{
    if (probe.skySun.w <= 0.5 || dir.z <= 0.0)
    {
        return float3(0.0, 0.0, 0.0);
    }
    // Cap high background sky multipliers at 3.0 so cool sky ambient stays
    // balanced against direct suns without washing bright surfaces white.
    float skyScale = min(probe.skyTopEnergy.w, 3.0) / max(probe.skyTopEnergy.w, 0.01);
    return proceduralSkyEval(dir, probe.skyTopEnergy, probe.skyHorizonCurve,
                             probe.skySun, probe.sunDirEnabled.xyz, 0.0) * skyScale;
}

// Sphere-march one probe ray through the SDF cascades, promoting to coarser
// cascades when leaving the current one. Returns incoming radiance along `dir`.
float3 sdfgiTraceProbeRay(float3 start, float3 dir, uint startLevel)
{
    uint maxSteps = uint(max(probe.traceParams.x, 1.0));
    float hitEpsCells = max(probe.traceParams.y, 0.01);
    float minStepCells = max(probe.traceParams.z, 0.05);
    float bounceAtten = max(probe.traceParams.w, 0.0);

    uint level = startLevel;
    float startCell = probe.cascadeOriginCell[startLevel].w;
    float t = max(probe.blendParams.z, 0.05) * startCell;

    for (uint i = 0u; i < 256u; ++i)
    {
        if (i >= maxSteps)
        {
            break;
        }
        float3 pos = start + dir * t;
        float3 uvw;
        bool inside = sdfgiVoxelLevelUvw(level, pos, uvw);
        while (!inside && level + 1u < kSdfgiCascadeCount)
        {
            level += 1u;
            inside = sdfgiVoxelLevelUvw(level, pos, uvw);
        }
        if (!inside)
        {
            return sdfgiEvalSkyMiss(dir);
        }

        float4 sdfAlbedo = sdfgiSampleSdfAlbedo(level, uvw);
        float d = sdfAlbedo.a;
        float cell = probe.cascadeOriginCell[level].w;
        float hitEps = hitEpsCells * cell;
        if (d < hitEps)
        {
            // Surface hit: sample Step 2 direct surface radiance volume
            // (un-premultiplying by coverage so air voxels do not dilute hits).
            float4 radSample = sdfgiSampleRadiance(level, uvw);
            float3 directRad = float3(0.0, 0.0, 0.0);
            if (radSample.a > 0.01)
            {
                // Keep the sign: negative lights inject negative radiance in
                // Step 2 and must subtract from probe irradiance here too.
                directRad = sdfgiClampSignedIrradiance(radSample.rgb / radSample.a);
            }

            // One extra bounce from the previous frame's probe irradiance
            // (strictly 0 on Frame 0 and on any recentered cascade).
            float3 bounceRad = float3(0.0, 0.0, 0.0);
            if (bounceAtten > 0.0)
            {
                float3 hitNormal = sdfgiEstimateSdfGradient(level, pos, -dir);
                if (dot(hitNormal, -dir) < 0.0)
                {
                    hitNormal = -dir;
                }
                float probeCell = cell * float(kSdfgiProbeVoxelsPerProbe);
                float3 bouncePos = pos + hitNormal * (0.5 * probeCell);
                uint bounceLevel = level;
                float3 bounceUvw;
                bool bounceInside = sdfgiProbeLevelUvw(bounceLevel, bouncePos, bounceUvw);
                while (!bounceInside && bounceLevel + 1u < kSdfgiCascadeCount)
                {
                    bounceLevel += 1u;
                    bounceInside = sdfgiProbeLevelUvw(bounceLevel, bouncePos, bounceUvw);
                }
                if (bounceInside && sdfgiCascadeHistoryValid(bounceLevel))
                {
                    float4 prevProbe = sdfgiSampleProbeHistory(bounceLevel, bounceUvw);
                    if (prevProbe.a > 0.0)
                    {
                        float3 hitAlbedo = saturate(sdfAlbedo.rgb);
                        float3 prevIrr = sdfgiClampSignedIrradiance(prevProbe.rgb);
                        bounceRad = hitAlbedo * (prevIrr / kSdfgiPi) * bounceAtten;
                    }
                }
            }
            return directRad + bounceRad;
        }
        t += max(d, minStepCells * cell);
    }

    // Step budget exhausted in open air: treat as sky miss.
    return sdfgiEvalSkyMiss(dir);
}

[shader("compute")]
[numthreads(4, 4, 4)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint res = push.gridParams.x;
    if (id.x >= res || id.y >= res || id.z >= res)
    {
        return;
    }

    uint level = min(push.gridParams.w, kSdfgiCascadeCount - 1u);
    float3 origin = push.originCell.xyz;
    float cellSize = push.originCell.w;
    float3 probePos = sdfgiProbeWorldCenter(id, origin, cellSize);
    float3 probeUvw = (float3(id) + 0.5) / float(res);

    float d0 = sdfgiSampleSdfAlbedo(level, probeUvw).a;
    float3 currentIrradiance = float3(0.0, 0.0, 0.0);

    // Probes deeply buried inside solid geometry receive zero irradiance so
    // solid walls/floors do not leak light. Probes near a surface are gently
    // nudged onto the open-air side along the SDF gradient before tracing.
    if (d0 > -0.5 * cellSize)
    {
        float3 rayOrigin = probePos;
        if (d0 < 0.5 * cellSize)
        {
            float3 gradN = sdfgiEstimateSdfGradient(level, probePos, float3(0.0, 0.0, 1.0));
            rayOrigin = probePos + gradN * (0.5 * cellSize - d0);
        }

        float3 radSum = float3(0.0, 0.0, 0.0);
        for (uint k = 0u; k < kSdfgiProbeRayCount; ++k)
        {
            float z = 1.0 - (2.0 * (float(k) + 0.5)) / float(kSdfgiProbeRayCount);
            float r = sqrt(max(1.0 - z * z, 0.0));
            float phi = kSdfgiGoldenAngle * float(k);
            float3 dir = float3(r * cos(phi), r * sin(phi), z);
            radSum += sdfgiTraceProbeRay(rayOrigin, dir, level);
        }
        // Omnidirectional diffuse irradiance E = PI * avg(L_i) over the sphere.
        currentIrradiance = (radSum / float(kSdfgiProbeRayCount)) * kSdfgiPi;
    }

    currentIrradiance = sdfgiClampSignedIrradiance(currentIrradiance);

    float histBlend = saturate(probe.blendParams.x);
    float currBlend = saturate(probe.blendParams.y);
    bool hasHistory = (push.gridParams.z != 0u) && sdfgiCascadeHistoryValid(level);

    float3 outIrradiance = currentIrradiance;
    float outWeight = currBlend;
    if (hasHistory)
    {
        float4 prev = sdfgiLoadProbeHistory(level, int3(id));
        if (prev.a > 0.0)
        {
            float3 prevIrr = sdfgiClampSignedIrradiance(prev.rgb);
            outIrradiance = prevIrr * histBlend + currentIrradiance * currBlend;
            outWeight = saturate(prev.a * histBlend + currBlend);
        }
    }

    outIrradiance = sdfgiClampSignedIrradiance(outIrradiance);
    probeVolume[id] = float4(outIrradiance, outWeight);
}
