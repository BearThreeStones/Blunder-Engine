// Step 2 SDFGI: inject sun direct light + procedural sky irradiance into the
// surface voxels of one world-aligned 64^3 cascade.
//
// Inputs:  all 4 cascade SDF+albedo volumes (rgb = linear albedo, a = signed
//          distance in world units) from Step 1, sampled read-only.
// Output:  this cascade's radiance volume (RGBA16F):
//            rgb = outgoing diffuse radiance of the surface voxel
//                  = albedo * (E_sun * sunVisibility + E_sky) / PI
//            a   = surface coverage (1 = surface voxel, 0 = empty / deep solid)
//          Non-surface voxels are written as 0 so trilinear rgb / a stays valid
//          for later probe / deferred steps.
//
// Sun occlusion v1: sphere-march the SDF from the voxel's surface point toward
// the sun, walking out through coarser cascades when the ray leaves the
// current one. No shadow map. Sky irradiance is unoccluded in this step
// (sky visibility belongs to the Step 3 probe pass).

#include "procedural_sky.slang"
#include "sdfgi_cascade_common.slang"

[[vk::push_constant]]
ConstantBuffer<SdfgiCascadePushData> push;

[[vk::binding(0, 0)]]
ConstantBuffer<SdfgiInjectUniforms> inject;

[[vk::binding(1, 0)]]
Texture3D<float4> sdfCascade0;

[[vk::binding(2, 0)]]
Texture3D<float4> sdfCascade1;

[[vk::binding(3, 0)]]
Texture3D<float4> sdfCascade2;

[[vk::binding(4, 0)]]
Texture3D<float4> sdfCascade3;

[[vk::binding(5, 0)]]
SamplerState sdfSampler;

[[vk::binding(6, 0)]]
RWTexture3D<float4> radianceVolume;

static const float kSdfgiPi = 3.14159265;
static const uint kSdfgiSkySamples = 16u;
// Voxel counts as "surface" when the zero crossing can pass through its cell
// (|d| <= half the cell diagonal).
static const float kSdfgiSurfaceBandCells = 0.8660254;

float4 sdfgiLoadVoxel(uint level, int3 coord)
{
    int3 c = clamp(coord, int3(0, 0, 0), int3(int(kSdfgiCascadeResolution) - 1));
    int4 lc = int4(c, 0);
    if (level == 0u) return sdfCascade0.Load(lc);
    if (level == 1u) return sdfCascade1.Load(lc);
    if (level == 2u) return sdfCascade2.Load(lc);
    return sdfCascade3.Load(lc);
}

float sdfgiSampleDistance(uint level, float3 uvw)
{
    if (level == 0u) return sdfCascade0.SampleLevel(sdfSampler, uvw, 0.0).a;
    if (level == 1u) return sdfCascade1.SampleLevel(sdfSampler, uvw, 0.0).a;
    if (level == 2u) return sdfCascade2.SampleLevel(sdfSampler, uvw, 0.0).a;
    return sdfCascade3.SampleLevel(sdfSampler, uvw, 0.0).a;
}

// UVW of `pos` in `level`, or false when outside the half-voxel-inset interior
// (where trilinear SDF samples are fully backed by voxel data).
bool sdfgiLevelUvw(uint level, float3 pos, out float3 uvw)
{
    float4 oc = inject.cascadeOriginCell[level];
    float extent = oc.w * float(kSdfgiCascadeResolution);
    uvw = (pos - oc.xyz) / max(extent, 1e-6);
    float inset = 0.5 / float(kSdfgiCascadeResolution);
    return all(uvw >= float3(inset, inset, inset)) &&
           all(uvw <= float3(1.0 - inset, 1.0 - inset, 1.0 - inset));
}

// 1 = sun reaches `start`, 0 = an SDF surface blocks the ray toward the sun.
float sdfgiSunVisibility(float3 start, float3 sunDir, uint startLevel)
{
    uint maxSteps = uint(max(inject.marchParams.x, 1.0));
    float minStepCells = max(inject.marchParams.w, 0.05);

    uint level = startLevel;
    float t = 0.0;
    for (uint i = 0u; i < 256u; ++i)
    {
        if (i >= maxSteps)
        {
            break;
        }
        float3 pos = start + sunDir * t;
        float3 uvw;
        bool inside = sdfgiLevelUvw(level, pos, uvw);
        while (!inside && level + 1u < kSdfgiCascadeCount)
        {
            level += 1u;
            inside = sdfgiLevelUvw(level, pos, uvw);
        }
        if (!inside)
        {
            // Left the coarsest cascade: nothing known blocks the sun.
            return 1.0;
        }
        float d = sdfgiSampleDistance(level, uvw);
        float cell = inject.cascadeOriginCell[level].w;
        float hitEps = inject.marchParams.z * cell;
        if (d < hitEps)
        {
            return 0.0;
        }
        t += max(d, minStepCells * cell);
    }
    // Step budget exhausted in open space: treat as lit.
    return 1.0;
}

float sdfgiRadicalInverse(uint bits)
{
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}

// Cosine-weighted hemisphere estimate of E_sky(n) / PI from the shared
// procedural sky (sun disc excluded: the sun arrives as direct light).
// Divide out sky_energy (world.tscn ProceduralSkyMaterial.energy_multiplier 5):
// that multiplier scales the sky background, not 5x diffuse irradiance on bright ground.
float3 sdfgiSkyIrradianceOverPi(float3 n, float3 sunDir)
{
    float3 up = abs(n.z) < 0.999 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
    float3 tx = normalize(cross(up, n));
    float3 ty = cross(n, tx);
    float3 sum = float3(0.0, 0.0, 0.0);
    float skyScale = min(inject.skyTopEnergy.w, 3.0) / max(inject.skyTopEnergy.w, 0.01);
    for (uint i = 0u; i < kSdfgiSkySamples; ++i)
    {
        float u1 = (float(i) + 0.5) / float(kSdfgiSkySamples);
        float u2 = sdfgiRadicalInverse(i);
        float r = sqrt(u1);
        float phi = 2.0 * kSdfgiPi * u2;
        float3 local = float3(r * cos(phi), r * sin(phi), sqrt(max(1.0 - u1, 0.0)));
        float3 dir = tx * local.x + ty * local.y + n * local.z;
        if (dir.z > 0.0)
        {
            sum += proceduralSkyEval(dir, inject.skyTopEnergy, inject.skyHorizonCurve,
                                     inject.skySun, sunDir, 0.0) * skyScale;
        }
    }
    return sum / float(kSdfgiSkySamples);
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

    // Step 5 cascade scroll: keep preserved overlap radiance untouched and only
    // inject light into the newly exposed slab.
    if (push.preserveMin.w != 0)
    {
        int3 ic = int3(id);
        if (all(ic >= push.preserveMin.xyz) && all(ic < push.preserveMax.xyz))
        {
            return;
        }
    }

    uint level = min(push.gridParams.w, kSdfgiCascadeCount - 1u);
    float3 origin = push.originCell.xyz;
    float cellSize = push.originCell.w;
    int3 ip = int3(id);

    float4 voxel = sdfgiLoadVoxel(level, ip);
    float signedDist = voxel.a;
    if (abs(signedDist) > kSdfgiSurfaceBandCells * cellSize)
    {
        radianceVolume[id] = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    // Surface normal = SDF gradient (central differences, clamped at the edge).
    float gx = sdfgiLoadVoxel(level, ip + int3(1, 0, 0)).a - sdfgiLoadVoxel(level, ip - int3(1, 0, 0)).a;
    float gy = sdfgiLoadVoxel(level, ip + int3(0, 1, 0)).a - sdfgiLoadVoxel(level, ip - int3(0, 1, 0)).a;
    float gz = sdfgiLoadVoxel(level, ip + int3(0, 0, 1)).a - sdfgiLoadVoxel(level, ip - int3(0, 0, 1)).a;
    float3 grad = float3(gx, gy, gz);
    float gradLen = length(grad);
    if (gradLen < 1e-5)
    {
        radianceVolume[id] = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }
    float3 n = grad / gradLen;

    float3 center = sdfgiVoxelWorldCenter(id, origin, cellSize);
    float3 surfacePos = center - n * signedDist;
    float3 albedo = max(voxel.rgb, float3(0.0, 0.0, 0.0));

    float3 sunDir = inject.sunDirEnabled.xyz;
    float3 sunIrradiance = float3(0.0, 0.0, 0.0);
    if (inject.sunDirEnabled.w > 0.5)
    {
        float ndotl = saturate(dot(n, sunDir));
        if (ndotl > 0.0)
        {
            float3 start = surfacePos + n * (inject.marchParams.y * cellSize);
            float visibility = sdfgiSunVisibility(start, sunDir, level);
            sunIrradiance = inject.sunColor.rgb * (ndotl * visibility);
        }
    }

    float3 skyOverPi = float3(0.0, 0.0, 0.0);
    if (inject.skySun.w > 0.5)
    {
        skyOverPi = sdfgiSkyIrradianceOverPi(n, sunDir);
    }

    float3 radiance = albedo * (sunIrradiance / kSdfgiPi + skyOverPi);
    radianceVolume[id] = float4(radiance, 1.0);
}
