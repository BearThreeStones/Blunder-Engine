// Depth-tested 3D camera-facing world-space ribbon renderer for Line3DComponent.
// Expands each segment (a -> b, width_m) into a world-space quad facing the
// active camera and depth-tests LessOrEqual against the scene depth buffer.

struct Line3DRibbonUniformData
{
    float4x4 viewProj;
    float4 cameraPos; // xyz = world camera pos, w = segment count
};

struct Line3DRibbonSegment
{
    float4 aWidth; // xyz = start world pos, w = width in meters
    float4 bPad;   // xyz = end world pos, w = unused
    float4 color;  // rgba display color
};

[[vk::binding(0, 0)]]
ConstantBuffer<Line3DRibbonUniformData> ubo;

[[vk::binding(1, 0)]]
StructuredBuffer<Line3DRibbonSegment> segments;

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]]
    float4 color;
};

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
    if (vertexId == 0u)      pos = extA - side * halfWidth;
    else if (vertexId == 1u) pos = extA + side * halfWidth;
    else if (vertexId == 2u) pos = extB + side * halfWidth;
    else if (vertexId == 3u) pos = extA - side * halfWidth;
    else if (vertexId == 4u) pos = extB + side * halfWidth;
    else                     pos = extB - side * halfWidth;

    output.sv_position = mul(ubo.viewProj, float4(pos, 1.0));
    output.color = seg.color;
    return output;
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target
{
    return input.color;
}
