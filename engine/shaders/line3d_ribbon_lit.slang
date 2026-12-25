// Depth-tested 3D camera-facing world-space lit ribbon renderer for
// Line3DComponent (lit = true). Writes linear HDR radiance into the pre-fog HDR
// scene buffer so VolumetricFogPass composites volumetric fog, AgX tonemapping,
// and the 3D LUT over the ribbon identically to scene geometry.
// Normal is fixed to world UP (0, 0, 1) with specular disabled, matching
// solid billboard spatial ribbons.

#include "display_transform.slang"
#include "procedural_sky.slang"

static const uint kMaxRibbonDirLights = 4;

struct Line3DRibbonLitUniformData
{
    float4x4 viewProj;
    float4 cameraPos;          // xyz = world camera pos, w = segment count
    float4 skyTopEnergy;       // rgb = sky_top (sRGB), w = sky_energy
    float4 skyHorizonCurve;    // rgb = sky_horizon (sRGB), w = sky_curve
    float4 skySun;             // x = sun_angle_max, y = sun_curve, z = bg_energy, w = unused
    float4 ambientLightParams; // x = skyEnabled, y = ambientSkyScale, z = dirLightCount, w = diffuseScaleIsOne
    float4 dirLightColors[kMaxRibbonDirLights]; // rgb = color * intensity, w = active
    float4 dirLightDirs[kMaxRibbonDirLights];   // xyz = world emit (-Z), w = unused
};

struct Line3DRibbonSegment
{
    float4 aWidth; // xyz = start world pos, w = width in meters
    float4 bPad;   // xyz = end world pos, w = unused
    float4 color;  // rgba authored color (sRGB)
};

[[vk::binding(0, 0)]]
ConstantBuffer<Line3DRibbonLitUniformData> ubo;

[[vk::binding(1, 0)]]
StructuredBuffer<Line3DRibbonSegment> segments;

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]]
    float4 color;
    [[vk::location(1)]]
    float across;
};

float3 ribbonSunDir()
{
    if (ubo.ambientLightParams.z > 0.5 && ubo.dirLightColors[0].w > 0.5)
    {
        float3 emit = ubo.dirLightDirs[0].xyz;
        float len = length(emit);
        if (len > 1e-4)
        {
            return -emit / len;
        }
    }
    return normalize(float3(-0.502215, -0.479927, 0.71934));
}

[shader("vertex")]
VertexOutput vertexMain(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    VertexOutput output;
    Line3DRibbonSegment seg = segments[instanceId];
    float3 a = seg.aWidth.xyz;
    float3 b = seg.bPad.xyz;
    float halfWidth = max(seg.aWidth.w * 0.5, 0.002);

    float3 tangent = b - a;
    float len = length(tangent);
    tangent = len > 1e-5 ? tangent / len : float3(1.0, 0.0, 0.0);

    float3 mid = (a + b) * 0.5;
    float3 viewDir = ubo.cameraPos.xyz - mid;
    float vLen = length(viewDir);
    viewDir = vLen > 1e-5 ? viewDir / vLen : float3(0.0, 0.0, 1.0);

    float3 side = cross(viewDir, tangent);
    float sLen = length(side);
    if (sLen < 1e-5)
    {
        side = cross(float3(0.0, 0.0, 1.0), tangent);
        sLen = length(side);
        side = sLen < 1e-5 ? float3(1.0, 0.0, 0.0) : (side / sLen);
    }
    else
    {
        side /= sLen;
    }

    float3 extA = a - tangent * (halfWidth * 0.35);
    float3 extB = b + tangent * (halfWidth * 0.35);
    float3 pos;
    float across;
    if (vertexId == 0u)      { pos = extA - side * halfWidth; across = -1.0; }
    else if (vertexId == 1u) { pos = extA + side * halfWidth; across = 1.0; }
    else if (vertexId == 2u) { pos = extB + side * halfWidth; across = 1.0; }
    else if (vertexId == 3u) { pos = extA - side * halfWidth; across = -1.0; }
    else if (vertexId == 4u) { pos = extB + side * halfWidth; across = 1.0; }
    else                     { pos = extB - side * halfWidth; across = -1.0; }

    output.sv_position = mul(ubo.viewProj, float4(pos, 1.0));
    output.color = seg.color;
    output.across = across;
    return output;
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target
{
    float edgeAlpha = smoothstep(1.0, 0.92, abs(input.across));
    // Match Godot spatial Line3D (`line_3d.gdshaderinc` without
    // `vertex_color_is_srgb`): authored vertex/ribbon color is already linear.
    float3 albedo = saturate(input.color.rgb);
    float3 normal = float3(0.0, 0.0, 1.0);
    float diffuseScale = ubo.ambientLightParams.w > 0.5 ? 1.0 : (1.0 / 3.14159265);

    float3 lighting = float3(0.0, 0.0, 0.0);
    uint dirCount = min(uint(ubo.ambientLightParams.z), kMaxRibbonDirLights);
    for (uint i = 0u; i < kMaxRibbonDirLights; ++i)
    {
        if (i >= dirCount)
        {
            break;
        }
        float4 dc = ubo.dirLightColors[i];
        if (dc.w < 0.5)
        {
            continue;
        }
        float3 emit = ubo.dirLightDirs[i].xyz;
        float eLen = length(emit);
        float3 L = eLen > 1e-5 ? (-emit / eLen) : float3(0.0, 0.0, 1.0);
        float ndotl = saturate(dot(normal, L));
        lighting += dc.rgb * ndotl * diffuseScale;
    }

    if (ubo.ambientLightParams.x > 0.5 && ubo.ambientLightParams.y > 0.0)
    {
        float3 skyIrr = proceduralSkyHemisphereIrradiance(
            normal, ubo.skyTopEnergy, ubo.skyHorizonCurve, ubo.skySun,
            ribbonSunDir(), ubo.skySun.w);
        lighting += skyIrr * ubo.ambientLightParams.y;
    }
    else if (ubo.ambientLightParams.y > 0.0)
    {
        lighting += float3(ubo.ambientLightParams.y,
                           ubo.ambientLightParams.y,
                           ubo.ambientLightParams.y);
    }

    float3 rgb = max(albedo * lighting, float3(0.0, 0.0, 0.0));
    return float4(rgb, input.color.a * edgeAlpha);
}
