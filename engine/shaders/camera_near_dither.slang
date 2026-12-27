// Camera-near 4x4 Bayer dither fade (enabled per-material via materialFlags.w > 0.5).
// Matches Godot paper-default.gdshader depth_blend behavior with zero hardcoded mesh names.

float cameraNearDitherHash(float2 p)
{
    return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453123);
}

void clipCameraNearDither(float cameraFadeFlag, float3 viewDepthClipXW, float2 fragPos)
{
    if (cameraFadeFlag < 0.5)
    {
        return;
    }

    int2 pixelCoord = int2(fragPos);
    int row = pixelCoord.y & 3;
    int col = (pixelCoord.x - pixelCoord.y) & 3;

    float bayer = 0.0;
    if (row == 0)
    {
        static const float row0[4] = { -0.5, 0.0, -0.375, 0.125 };
        bayer = row0[col];
    }
    else if (row == 1)
    {
        static const float row1[4] = { 0.25, -0.25, 0.375, -0.125 };
        bayer = row1[col];
    }
    else if (row == 2)
    {
        static const float row2[4] = { -0.3125, 0.1875, -0.4375, 0.0625 };
        bayer = row2[col];
    }
    else
    {
        static const float row3[4] = { 0.4375, -0.0625, 0.3125, -0.1875 };
        bayer = row3[col];
    }

    bayer += cameraNearDitherHash(float2(pixelCoord)) * 0.1;

    float viewDepth = viewDepthClipXW.x;
    float screenUvX = saturate(viewDepthClipXW.y / max(viewDepthClipXW.z, 1e-6) * 0.5 + 0.5);
    float edgeBias = abs(screenUvX - 0.5) * 3.0;
    float blend = (viewDepth - 7.0) / (8.5 - 7.0) + edgeBias * edgeBias;
    clip(blend - bayer);
}
