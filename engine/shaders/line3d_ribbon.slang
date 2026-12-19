// Depth-tested 3D camera-facing world-space ribbon renderer for Line3DComponent.
// Expands each segment (a -> b, width_m) into a world-space quad facing the
// active camera, depth-tests LessOrEqual against the scene depth buffer, and
// applies the active world display transform (tonemap + 3D LUT + sRGB) so
// ribbons match scene color grading instead of drawing raw neon sRGB.

#include "display_transform.slang"

struct Line3DRibbonUniformData
{
    float4x4 viewProj;
    float4 cameraPos;    // xyz = world camera pos, w = segment count
    float4 displayFlags; // x = lookEnabled, y = tonemapMode, z = lutStrength, w = unused
};

struct Line3DRibbonSegment
{
    float4 aWidth; // xyz = start world pos, w = width in meters
    float4 bPad;   // xyz = end world pos, w = unused
    float4 color;  // rgba linear/scene color
};

[[vk::binding(0, 0)]]
ConstantBuffer<Line3DRibbonUniformData> ubo;

[[vk::binding(1, 0)]]
StructuredBuffer<Line3DRibbonSegment> segments;

[[vk::binding(2, 0)]]
Texture2D<float4> worldLut;

[[vk::binding(3, 0)]]
SamplerState worldLutSampler;

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]]
    float4 color;
    [[vk::location(1)]]
    float across;
};

float3 agxDefaultContrastApprox(float3 x)
{
    float3 x2 = x * x;
    float3 x4 = x2 * x2;
    return +15.5 * x4 * x2
           - 40.14 * x4 * x
           + 31.96 * x4
           - 6.868 * x2 * x
           + 0.4298 * x2
           + 0.1191 * x
           - 0.00232;
}

float3 tonemapAgx(float3 color)
{
    const float3x3 agxMat = float3x3(
        0.842479062253094, 0.0784335999999992, 0.0792237451477643,
        0.0423282422610123, 0.878468636469772, 0.0791661274605434,
        0.0423756549057051, 0.0784336, 0.879142973793104);
    const float3x3 agxMatInv = float3x3(
        1.19687900512017, -0.0980208811401368, -0.0990297440797205,
        -0.0528968517574562, 1.15190312990417, -0.0989611768448433,
        -0.0529716355144438, -0.0980434501171241, 1.15107367264116);
    float3 val = mul(agxMat, max(color, float3(1e-6, 1e-6, 1e-6)));
    val = clamp(log2(val), -12.47393, 4.026069);
    val = (val + 12.47393) / (4.026069 + 12.47393);
    val = agxDefaultContrastApprox(val);
    val = mul(agxMatInv, val);
    return pow(max(val, float3(0.0, 0.0, 0.0)), float3(2.2, 2.2, 2.2));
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

float3 finalizeRibbonDisplay(float3 color)
{
    float lookEnabled = ubo.displayFlags.x;
    int tonemapMode = int(round(ubo.displayFlags.y));
    float lutStrength = ubo.displayFlags.z;
    if (lookEnabled < 0.5 && lutStrength < 0.5)
    {
        return saturate(color);
    }
    float3 safe = max(color, float3(0.0, 0.0, 0.0));
    float3 display;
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
    if (lutStrength > 0.5)
    {
        float3 graded = sampleWorldLut3D(display);
        display = lerp(display, graded, saturate(lutStrength));
    }
    return saturate(display);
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
        if (sLen < 1e-5)
        {
            side = float3(1.0, 0.0, 0.0);
        }
        else
        {
            side /= sLen;
        }
    }
    else
    {
        side /= sLen;
    }

    // Two triangles (6 vertices) forming a world-space ribbon quad.
    // Slightly extend endpoints along tangent to seal miter gaps on bends.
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
    float edgeAlpha = smoothstep(1.0, 0.55, abs(input.across));
    float3 rgb = finalizeRibbonDisplay(input.color.rgb);
    return float4(rgb, input.color.a * edgeAlpha);
}
