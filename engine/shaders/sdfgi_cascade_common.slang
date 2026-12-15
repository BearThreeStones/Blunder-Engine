// Shared structures and math for Step 1 SDFGI mid-tier 4-level world-aligned
// camera-centered 64^3 cascade signed-distance + albedo volumes.

static const uint kSdfgiCascadeCount = 4u;
static const uint kSdfgiCascadeResolution = 64u;
static const uint kSdfgiProbeVoxelsPerProbe = 4u;
static const uint kSdfgiProbeResolution = kSdfgiCascadeResolution / kSdfgiProbeVoxelsPerProbe;
static const float kSdfgiProbeBounceAttenuation = 0.5;
static const float kSdfgiProbeHistoryBlend = 0.9;
static const float kSdfgiProbeCurrentBlend = 0.1;
static const float kSdfgiProbeMinHistoryWeight = 1e-4;
static const uint kSdfgiTriIndexBits = 19u;
static const uint kSdfgiTriIndexMask = 0x7FFFFu;
static const uint kSdfgiEmptyVoxel = 0xFFFFFFFFu;

struct SdfgiTriangleGpu
{
    float4 v0AlbedoR; // xyz = world v0, w = linear albedo.r
    float4 v1AlbedoG; // xyz = world v1, w = linear albedo.g
    float4 v2AlbedoB; // xyz = world v2, w = linear albedo.b
    float4 normalPad; // xyz = unit outward normal, w = 0
};

struct SdfgiCascadePushData
{
    float4 originCell;  // xyz = cascade world min origin, w = cellSize
    uint4 gridParams;   // x = resolution (64), y = triangleCount, z = jfaStep / historyFlag, w = cascadeIndex
    int4 preserveMin;   // xyz = valid scrolled overlap min (inclusive), w = 1 when preserving overlap
    int4 preserveMax;   // xyz = valid scrolled overlap max (exclusive), w = 0
    int4 regionMin;     // xyz = active clear/voxelize/JFA/finalize region min (inclusive), w = 0
    int4 regionMax;     // xyz = active clear/voxelize/JFA/finalize region max (exclusive), w = 0
};

// Step 2 surface-voxel light injection inputs (mirrors SdfgiInjectUniformData
// in sdfgi_cascade_pass.h). Written with vkCmdUpdateBuffer each injection.
struct SdfgiInjectUniforms
{
    float4 cascadeOriginCell[kSdfgiCascadeCount]; // xyz = world min origin, w = cellSize
    float4 sunDirEnabled;   // xyz = unit direction TOWARD the sun, w = 1 when sun lights voxels
    float4 sunColor;        // rgb = sun color * intensity (deferred lights[0].colorFlags.rgb)
    float4 skyTopEnergy;    // rgb = sky_top, w = sky_energy
    float4 skyHorizonCurve; // rgb = sky_horizon, w = sky_curve
    float4 skySun;          // x = sun_angle_max, y = sun_curve, z = background_energy, w = sky enabled
    float4 marchParams;     // x = max sun march steps, y = start bias (cells), z = hit epsilon (cells), w = min step (cells)
};

// Step 3 probe update inputs (mirrors SdfgiProbeUniformData in
// sdfgi_cascade_pass.h). Written with vkCmdUpdateBuffer each probe update.
struct SdfgiProbeUniforms
{
    float4 cascadeOriginCell[kSdfgiCascadeCount]; // xyz = world min origin, w = cellSize
    float4 historyValid;    // x,y,z,w = 1 when cascade 0..3 probe history is valid
    float4 sunDirEnabled;   // xyz = unit direction TOWARD the sun, w = sun enabled
    float4 skyTopEnergy;    // rgb = sky_top, w = sky_energy
    float4 skyHorizonCurve; // rgb = sky_horizon, w = sky_curve
    float4 skySun;          // x = sun_angle_max, y = sun_curve, z = background_energy, w = sky enabled
    float4 traceParams;     // x = max march steps, y = hit epsilon (cells), z = min step (cells), w = bounce attenuation
    float4 blendParams;     // x = history blend (0.9), y = current blend (0.1), z = start bias (cells), w = unused
};

struct SdfgiSliceDebugUniforms
{
    float4 cascadeOriginCell; // xyz = selected cascade world origin, w = cellSize
    float4 sliceParams;       // x = cascadeIndex, y = axis (0=X,1=Y,2=Z), z = slicePos [0..1], w = mode (0=sdf,1=split,2=albedo,3=radiance)
    float4 viewportAndRange;  // x = viewportW, y = viewportH, z = resolution (64), w = extent
    float4 cameraPosPad;      // xyz = camera world pos, w = 0
};

uint sdfgiVoxelIndex(uint3 coord, uint res)
{
    return coord.x + coord.y * res + coord.z * res * res;
}

float3 sdfgiVoxelWorldCenter(uint3 coord, float3 origin, float cellSize)
{
    return origin + (float3(coord) + 0.5) * cellSize;
}

float3 sdfgiProbeWorldCenter(uint3 coord, float3 origin, float cellSize)
{
    float probeCell = cellSize * float(kSdfgiProbeVoxelsPerProbe);
    return origin + (float3(coord) + 0.5) * probeCell;
}

// Exact closest point on triangle (a, b, c) to query point p
// (Christer Ericson, Real-Time Collision Detection). Mirrored in sdfgi_cascade_math.h.
float3 sdfgiClosestPointOnTriangle(float3 p, float3 a, float3 b, float3 c)
{
    float3 ab = b - a;
    float3 ac = c - a;
    float3 ap = p - a;
    float d1 = dot(ab, ap);
    float d2 = dot(ac, ap);
    if (d1 <= 0.0 && d2 <= 0.0)
    {
        return a;
    }

    float3 bp = p - b;
    float d3 = dot(ab, bp);
    float d4 = dot(ac, bp);
    if (d3 >= 0.0 && d4 <= d3)
    {
        return b;
    }

    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0)
    {
        float v = d1 / max(d1 - d3, 1e-12);
        return a + v * ab;
    }

    float3 cp = p - c;
    float d5 = dot(ab, cp);
    float d6 = dot(ac, cp);
    if (d6 >= 0.0 && d5 <= d6)
    {
        return c;
    }

    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0)
    {
        float w = d2 / max(d2 - d6, 1e-12);
        return a + w * ac;
    }

    float va = d3 * d6 - d5 * d4;
    if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0)
    {
        float denom = (d4 - d3) + (d5 - d6);
        float w = (d4 - d3) / max(denom, 1e-12);
        return b + w * (c - b);
    }

    float denom = 1.0 / max(va + vb + vc, 1e-12);
    float v = vb * denom;
    float w = vc * denom;
    return a + ab * v + ac * w;
}
