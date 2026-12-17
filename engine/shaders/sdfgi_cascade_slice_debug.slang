#include "display_transform.slang"
#include "sdfgi_cascade_common.slang"

[[vk::binding(0, 0)]]
ConstantBuffer<SdfgiSliceDebugUniforms> ubo;

[[vk::binding(1, 0)]]
Texture3D<float4> cascadeVolume;

[[vk::binding(2, 0)]]
SamplerState cascadeSampler;

[[vk::binding(3, 0)]]
Texture3D<float4> radianceVolume;

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]]
    float2 uv;
};

[shader("vertex")]
VertexOutput vertexMain(uint vertexId : SV_VertexID)
{
    VertexOutput output;
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.sv_position = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    output.uv = uv;
    return output;
}

float3 cascadeLevelColor(uint level)
{
    if (level == 0u) return float3(0.20, 0.88, 0.42);
    if (level == 1u) return float3(0.95, 0.80, 0.18);
    if (level == 2u) return float3(0.96, 0.48, 0.16);
    return float3(0.84, 0.28, 0.90);
}

float3 visualizeSignedDistance(float signedDist, float cellSize, float extent)
{
    float normDist = clamp(abs(signedDist) / max(extent * 0.35, 1e-4), 0.0, 1.0);
    float3 col;
    if (signedDist < 0.0)
    {
        // Inside solid geometry: warm amber -> deep crimson.
        col = lerp(float3(1.00, 0.42, 0.16), float3(0.45, 0.04, 0.06), sqrt(normDist));
    }
    else
    {
        // Outside free space: bright cyan near surface -> deep navy far away.
        col = lerp(float3(0.14, 0.72, 0.92), float3(0.03, 0.07, 0.18), sqrt(normDist));
    }

    // Contour isolines every 1 cell and emphasized every 4 cells.
    float cells = abs(signedDist) / max(cellSize, 1e-5);
    float minorWave = abs(frac(cells + 0.5) - 0.5);
    float majorWave = abs(frac(cells * 0.25 + 0.5) - 0.5);
    float minorLine = 1.0 - smoothstep(0.03, 0.09, minorWave);
    float majorLine = 1.0 - smoothstep(0.02, 0.06, majorWave);
    col = lerp(col, col * 0.65, minorLine * 0.45);
    col = lerp(col, float3(0.85, 0.92, 1.0), majorLine * 0.35);

    // Zero-crossing surface highlight (|d| < 0.35 * cellSize).
    float surfaceBand = 1.0 - smoothstep(0.10 * cellSize, 0.35 * cellSize, abs(signedDist));
    col = lerp(col, float3(1.0, 1.0, 1.0), surfaceBand);
    return col;
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target
{
    float2 screenUv = input.uv;
    float2 px = input.sv_position.xy;
    float viewW = max(ubo.viewportAndRange.x, 1.0);
    float viewH = max(ubo.viewportAndRange.y, 1.0);
    float cellSize = max(ubo.cascadeOriginCell.w, 1e-4);
    float extent = max(ubo.viewportAndRange.w, cellSize);
    uint selectedCascade = uint(round(ubo.sliceParams.x));
    uint axis = uint(round(ubo.sliceParams.y));
    float slicePos = clamp(ubo.sliceParams.z, 0.0, 1.0);
    uint visualMode = uint(round(ubo.sliceParams.w));

    // Aspect-preserving square slice centered in the viewport.
    float side = min(viewW, viewH) * 0.88;
    float2 boxOrigin = 0.5 * (float2(viewW, viewH) - float2(side, side));
    float2 localUv = (px - boxOrigin) / max(side, 1.0);

    float3 outColor = float3(0.05, 0.06, 0.08);
    if (localUv.x >= 0.0 && localUv.x <= 1.0 && localUv.y >= 0.0 && localUv.y <= 1.0)
    {
        float3 uvw;
        if (axis == 0u)
        {
            uvw = float3(slicePos, localUv.x, 1.0 - localUv.y);
        }
        else if (axis == 1u)
        {
            uvw = float3(localUv.x, slicePos, 1.0 - localUv.y);
        }
        else
        {
            uvw = float3(localUv.x, 1.0 - localUv.y, slicePos);
        }

        float4 sampleVal = cascadeVolume.SampleLevel(cascadeSampler, uvw, 0);
        float4 radVal = radianceVolume.SampleLevel(cascadeSampler, uvw, 0);
        float3 sdfCol = visualizeSignedDistance(sampleVal.a, cellSize, extent);
        float3 albedoCol = linearToSrgb(clamp(sampleVal.rgb, 0.0, 1.0));
        float3 radLinear = max(radVal.rgb, float3(0.0, 0.0, 0.0));
        float3 radDisplay = linearToSrgb(tonemapReinhard(radLinear));
        float3 radCol = lerp(float3(0.04, 0.05, 0.07), radDisplay, saturate(radVal.a));

        if (visualMode == 3u)
        {
            outColor = radCol;
        }
        else if (visualMode == 2u)
        {
            outColor = albedoCol;
        }
        else if (visualMode == 1u)
        {
            outColor = (localUv.x < 0.5) ? sdfCol : albedoCol;
            if (abs(localUv.x - 0.5) * side < 1.5)
            {
                outColor = float3(1.0, 1.0, 1.0);
            }
        }
        else
        {
            outColor = sdfCol;
        }

        // Camera projection crosshair inside the world-aligned slice.
        float3 camUvw = (ubo.cameraPosPad.xyz - ubo.cascadeOriginCell.xyz) / extent;
        float2 camSliceUv = (axis == 0u) ? float2(camUvw.y, 1.0 - camUvw.z)
                          : (axis == 1u) ? float2(camUvw.x, 1.0 - camUvw.z)
                                         : float2(camUvw.x, 1.0 - camUvw.y);
        float2 deltaPx = abs(localUv - camSliceUv) * side;
        if ((deltaPx.x < 1.5 && deltaPx.y < 10.0) || (deltaPx.y < 1.5 && deltaPx.x < 10.0))
        {
            outColor = float3(1.0, 0.95, 0.25);
        }

        // Colored border matching the active cascade level.
        float edgePx = min(min(localUv.x, 1.0 - localUv.x), min(localUv.y, 1.0 - localUv.y)) * side;
        if (edgePx < 2.5)
        {
            outColor = cascadeLevelColor(selectedCascade);
        }
    }

    // Top-left HUD strip: 4 cascade level indicators (active highlighted) + slice depth bar.
    float2 hudPos = px - float2(18.0, 18.0);
    if (hudPos.x >= 0.0 && hudPos.y >= 0.0 && hudPos.x < 148.0 && hudPos.y < 44.0)
    {
        outColor = float3(0.08, 0.09, 0.12);
        for (uint c = 0u; c < kSdfgiCascadeCount; ++c)
        {
            float x0 = 8.0 + float(c) * 34.0;
            float y0 = 6.0;
            if (hudPos.x >= x0 && hudPos.x < x0 + 28.0 && hudPos.y >= y0 && hudPos.y < y0 + 18.0)
            {
                float3 pip = cascadeLevelColor(c);
                bool active = (c == selectedCascade);
                bool border = (hudPos.x < x0 + 2.0 || hudPos.x >= x0 + 26.0 ||
                               hudPos.y < y0 + 2.0 || hudPos.y >= y0 + 16.0);
                outColor = active ? (border ? float3(1.0, 1.0, 1.0) : pip) : (pip * 0.25);
            }
        }
        // Slice depth bar along y = [30, 38], x = [8, 138].
        if (hudPos.x >= 8.0 && hudPos.x < 138.0 && hudPos.y >= 30.0 && hudPos.y < 38.0)
        {
            float t = (hudPos.x - 8.0) / 130.0;
            outColor = (abs(t - slicePos) < 0.025) ? float3(1.0, 1.0, 1.0)
                     : (t <= slicePos ? cascadeLevelColor(selectedCascade) * 0.75 : float3(0.18, 0.20, 0.25));
        }
    }

    return float4(outColor, 1.0);
}
