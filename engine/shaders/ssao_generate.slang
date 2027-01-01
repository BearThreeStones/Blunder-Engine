struct SsaOUniformData
{
    float4x4 invProjection;
    float4x4 projection;
    float4 clipParams; // x=near, y=far, z=radius, w=bias
    float4 screenParams; // xy=invResolution, zw=resolution
    float4 effectParams; // x=enabled, y=strength, z=power, w=unused
};

[[vk::binding(0, 0)]]
ConstantBuffer<SsaOUniformData> ubo;

[[vk::binding(1, 0)]]
Texture2D<float> depthTexture;

[[vk::binding(2, 0)]]
SamplerState depthSampler;

[[vk::binding(3, 0)]]
Texture2D<float4> noiseTexture;

[[vk::binding(4, 0)]]
SamplerState noiseSampler;

static const int kSampleCount = 12;
static const float3 kKernel[kSampleCount] = {
    float3(0.04977, 0.04471, 0.00496),
    float3(0.09648, 0.01414, 0.01980),
    float3(0.06924, 0.07435, 0.01344),
    float3(0.03459, 0.12158, 0.01888),
    float3(-0.03601, 0.10060, 0.01922),
    float3(-0.08927, 0.05856, 0.01117),
    float3(-0.10285, -0.02306, 0.01653),
    float3(-0.07598, -0.07276, 0.01026),
    float3(-0.03866, -0.10952, 0.01448),
    float3(0.03287, -0.10990, 0.01217),
    float3(0.08840, -0.07435, 0.00825),
    float3(0.12096, -0.01414, 0.00690),
};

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
    // Covering-triangle verts sit at NDC -1 and +3 with uv 0/2 so the visible
    // NDC [-1,1] square interpolates to [0,1]. Do not scale by 0.5.
    output.uv = uv;
    return output;
}

float3 reconstructViewPos(float2 uv, float depth)
{
    float4 clip = float4(uv * 2.0 - 1.0, depth, 1.0);
    float4 view = mul(ubo.invProjection, clip);
    return view.xyz / view.w;
}

float3 faceNormal(float3 origin)
{
    // Derivatives of the view position are the surface. The view ray is not:
    // a hemisphere along it sits under the surface and the mid-field shades itself.
    float3 n = cross(ddx(origin), ddy(origin));
    float nlen = length(n);
    n = nlen > 1e-5 ? n / nlen : float3(0.0, 1.0, 0.0);
    // Face the camera. View space is right-handed, origin points into the scene.
    if (dot(n, origin) > 0.0)
    {
        n = -n;
    }
    return n;
}

float computeRawAo(float2 uv, float3 origin, float3 n)
{
    float2 noiseScale = ubo.screenParams.zw / 4.0;
    float3 randomVec = noiseTexture.Sample(noiseSampler, uv * noiseScale).xyz * 2.0 - 1.0;
    randomVec.z = 0.0;
    randomVec = normalize(randomVec);

    float3 tangent = normalize(randomVec - n * dot(randomVec, n));
    float3 bitangent = cross(n, tangent);

    float occlusion = 0.0;
    float radius = ubo.clipParams.z;
    float bias = ubo.clipParams.w;

    for (int i = 0; i < kSampleCount; ++i)
    {
        // Explicit basis. float3x3(t, b, n) is rows in HLSL, and mul(tbn, v)
        // would apply the transpose.
        float3 samplePos = (tangent * kKernel[i].x + bitangent * kKernel[i].y +
                            n * kKernel[i].z) * radius + origin;
        float4 offset = mul(ubo.projection, float4(samplePos, 1.0));
        offset.xyz /= offset.w;
        // projection is already perspectiveZO with proj[1][1] negated, so
        // NDC y=-1 is the top of the depth image. Do not flip uv again.
        float2 sampleUv = offset.xy * 0.5 + 0.5;
        // Off-screen taps clamp to the border. Depth 0 there reads as the near
        // plane and occludes the first rows of the ground.
        if (sampleUv.x <= 0.0 || sampleUv.y <= 0.0 ||
            sampleUv.x >= 1.0 || sampleUv.y >= 1.0)
        {
            continue;
        }

        float sampleDepth = depthTexture.Sample(depthSampler, sampleUv).r;
        float3 sampleView = reconstructViewPos(sampleUv, sampleDepth);
        float dz = sampleView.z - samplePos.z;
        float rangeCheck = smoothstep(0.0, 1.0, radius / max(abs(origin.z - sampleView.z), 1e-4));
        // Smooth depth threshold prevents sharp dashed lines along shallow
        // coplanar decal/path lips while preserving true contact shadows.
        float occ = smoothstep(bias + 0.04, bias + 0.14, dz);
        occlusion += occ * rangeCheck;
    }

    return 1.0 - (occlusion / float(kSampleCount));
}

[shader("fragment")]
float fragmentMain(VertexOutput input) : SV_Target
{
    if (ubo.effectParams.x < 0.5)
    {
        return 1.0;
    }

    float2 uv = input.uv;
    float depth = depthTexture.Sample(depthSampler, uv).r;
    float3 origin = reconstructViewPos(uv, depth);
    // Derivatives before the sky discard so the quad stays uniform.
    float3 n = faceNormal(origin);
    if (depth >= 0.999999)
    {
        return 1.0;
    }

    float ao = computeRawAo(uv, origin, n);

    float2 texel = ubo.screenParams.xy * 1.5;
    float2 offsets[4] = {
        float2(texel.x, 0.0),
        float2(-texel.x, 0.0),
        float2(0.0, texel.y),
        float2(0.0, -texel.y),
    };
    float blurred = ao;
    float weight = 1.0;
    for (int j = 0; j < 4; ++j)
    {
        float2 sampleUv = uv + offsets[j];
        float sampleDepth = depthTexture.Sample(depthSampler, sampleUv).r;
        if (sampleDepth >= 0.9999)
        {
            continue;
        }
        float3 sampleOrigin = reconstructViewPos(sampleUv, sampleDepth);
        if (abs(sampleOrigin.z - origin.z) > max(ubo.clipParams.z * 0.5, 0.25))
        {
            continue;
        }
        blurred += computeRawAo(sampleUv, sampleOrigin, n);
        weight += 1.0;
    }
    blurred /= weight;

    return pow(saturate(blurred), ubo.effectParams.z);
}
