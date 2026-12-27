#include "camera_near_dither.slang"
#include "gpu_driven_common.slang"
#include "vertex_color.slang"

struct GpuSceneLight
{
    float4 positionType;
    float4 colorFlags;
    float4 emitRange;
    float4 coneArea;
    float4 axisX;
};

#include "shadow_sampling_ubo.slang"

struct GlobalUniformData
{
    float4x4 model;
    float4x4 view;
    float4x4 projection;
    float4 cameraPosition;
    float4 lightDirection;
    float4 lightColor;
    float4 baseColorFactor;
    float4 ambientColor;
    float4 diffuseColor;
    float4 specularColorAndShininess;
    float4 materialFlags;
    float4x4 normalMatrix;
    float4x4 lightViewProjection;
    float4 shadowParams;
    float4 metallicRoughnessFactors;
    float4 pbrTextureFlags;
    uint4 bindlessTextureIndices;
    float4 lightCount;
    GpuSceneLight lights[8];
    ShadowSamplingUniform shadowSampling;
};

struct MeshPayload
{
    uint meshletIndex;
    uint compactFirst;
};

[[vk::binding(0, 0)]]
ConstantBuffer<GlobalUniformData> ubo;

[[vk::binding(1, 0)]]
Texture2D<float> shadowMap;

[[vk::binding(2, 0)]]
SamplerComparisonState shadowSampler;

[[vk::binding(3, 0)]]
StructuredBuffer<GpuDrivenInstanceGpu> instances;

[[vk::binding(4, 0)]]
StructuredBuffer<DrawIndexedIndirectCommand> commands;

[[vk::binding(5, 0)]]
ByteAddressBuffer vertexBytes;

[[vk::binding(6, 0)]]
ByteAddressBuffer meshletVertices;

[[vk::binding(7, 0)]]
ByteAddressBuffer meshletTriangles;

[[vk::binding(8, 0)]]
StructuredBuffer<GpuDrivenMeshletGpu> meshlets;

[[vk::binding(9, 0)]]
Texture2DArray<float> vsmPages;

[[vk::binding(10, 0)]]
StructuredBuffer<uint> vsmPageTable;

[[vk::binding(11, 0)]]
TextureCubeArray<float> pointCubes;

[[vk::binding(12, 0)]]
Texture2DArray<float> spotMaps;

[[vk::binding(13, 0)]]
StructuredBuffer<uint> compactIds;

[[vk::binding(0, 1)]]
Texture2D<float4> bindlessTextures[];

[[vk::binding(1, 1)]]
SamplerState bindlessSamplers[];

// VSM compare bias lives in shadow_sampling.slang (5 cm, not shadowParams.x).
#include "shadow_sampling.slang"

struct VertexOutput
{
    float4 sv_position : SV_Position;
    [[vk::location(0)]]
    float3 worldNormal;
    [[vk::location(1)]]
    float2 uv;
    [[vk::location(2)]]
    float3 worldPos;
    [[vk::location(3)]]
    float3 worldTangent;
    [[vk::location(4)]]
    float tangentSign;
    [[vk::location(5)]]
    nointerpolation uint instanceId;
    [[vk::location(6)]]
    float4 color;
    [[vk::location(7)]]
    float3 viewDepthClipXW;
};

float3 loadPosition(uint vertexIndex)
{
    return asfloat(vertexBytes.Load3(vertexIndex * kMeshVertexStride));
}

float3 loadNormal(uint vertexIndex)
{
    return asfloat(vertexBytes.Load3(vertexIndex * kMeshVertexStride + kMeshVertexNormalOffset));
}

float2 loadUv(uint vertexIndex)
{
    return asfloat(vertexBytes.Load2(vertexIndex * kMeshVertexStride + kMeshVertexUvOffset));
}

float4 loadTangent(uint vertexIndex)
{
    return asfloat(vertexBytes.Load4(vertexIndex * kMeshVertexStride + kMeshVertexTangentOffset));
}

float4 loadColor(uint vertexIndex)
{
    return asfloat(vertexBytes.Load4(vertexIndex * kMeshVertexStride + kMeshVertexColorOffset));
}

uint loadMeshletVertex(uint offset)
{
    return meshletVertices.Load(offset * 4u);
}

uint loadTriangleByte(uint byteOffset)
{
    uint word = meshletTriangles.Load((byteOffset / 4u) * 4u);
    uint shift = (byteOffset & 3u) * 8u;
    return (word >> shift) & 0xffu;
}

[shader("amplification")]
[numthreads(1, 1, 1)]
void taskMain(uint3 dtid : SV_DispatchThreadID)
{
    // Surviving-count dispatch (Phase 3): groupCountX = compact surviving cmds,
    // so dtid.x indexes the packed command list (0..surviving-1), not holes.
    // Sparse fallback still launches unique meshlets; culled slots DispatchMesh(0).
    DrawIndexedIndirectCommand cmd = commands[dtid.x];
    MeshPayload payload;
    payload.meshletIndex = cmd.pad0;
    payload.compactFirst = cmd.firstInstance;
    uint n = cmd.instanceCount;
    if (n == 0u)
    {
        DispatchMesh(0, 1, 1, payload);
        return;
    }
    if (n > 32768u)
    {
        n = 32768u;
    }
    DispatchMesh(n, 1, 1, payload);
}

[shader("mesh")]
[outputtopology("triangle")]
[numthreads(128, 1, 1)]
void meshMain(uint gtid : SV_GroupThreadID, uint3 gid : SV_GroupID,
              in payload MeshPayload payload, out vertices VertexOutput verts[64],
              out indices uint3 tris[124])
{
    GpuDrivenMeshletGpu meshlet = meshlets[payload.meshletIndex];
    uint vertCount = meshlet.vertexCount;
    uint triCount = meshlet.triangleCount;
    if (vertCount > 64u)
    {
        vertCount = 64u;
    }
    if (triCount > 124u)
    {
        triCount = 124u;
    }
    SetMeshOutputCounts(vertCount, triCount);

    uint instIndex = compactIds[payload.compactFirst + gid.x];
    GpuDrivenInstanceGpu inst = instances[instIndex];
    if (gtid < vertCount)
    {
        uint index = loadMeshletVertex(meshlet.vertexOffset + gtid);
        float3 pos = loadPosition(index);
        float3 nrm = loadNormal(index);
        float2 uv = loadUv(index);
        float4 tan = loadTangent(index);
        float4 worldPos = mul(inst.world, float4(pos, 1.0));
        float4 viewPos = mul(ubo.view, worldPos);
        verts[gtid].sv_position = mul(ubo.projection, viewPos);
        verts[gtid].viewDepthClipXW = float3(-viewPos.z, verts[gtid].sv_position.x, verts[gtid].sv_position.w);
        verts[gtid].worldNormal = normalize(mul((float3x3)inst.normalMatrix, nrm));
        verts[gtid].worldTangent = normalize(mul((float3x3)inst.normalMatrix, tan.xyz));
        verts[gtid].tangentSign = tan.w;
        verts[gtid].worldPos = worldPos.xyz;
        verts[gtid].uv = uv;
        verts[gtid].color = loadColor(index);
        verts[gtid].instanceId = instIndex;
    }
    if (gtid < triCount)
    {
        uint base = meshlet.triangleOffset + gtid * 3u;
        tris[gtid] = uint3(loadTriangleByte(base), loadTriangleByte(base + 1u),
                           loadTriangleByte(base + 2u));
    }
}

float4 sampleBindless(uint index, float2 uv)
{
    uint i = NonUniformResourceIndex(index);
    return bindlessTextures[i].Sample(bindlessSamplers[i], uv);
}

float sampleShadowPCF(float3 worldPos)
{
    if (ubo.shadowParams.y < 0.5 || ubo.shadowSampling.vsmParams.w > 0.5)
    {
        return 1.0;
    }
    float4 lightClip = mul(ubo.lightViewProjection, float4(worldPos, 1.0));
    float3 ndc = lightClip.xyz / lightClip.w;
    float2 uv = ndc.xy * 0.5 + 0.5;
    uv.y = 1.0 - uv.y;
    float refDepth = ndc.z - ubo.shadowParams.x;
    float texel = ubo.shadowParams.z;
    float shadow = 0.0;
    shadow += shadowMap.SampleCmp(shadowSampler, uv + float2(-texel, -texel), refDepth);
    shadow += shadowMap.SampleCmp(shadowSampler, uv + float2(texel, -texel), refDepth);
    shadow += shadowMap.SampleCmp(shadowSampler, uv + float2(-texel, texel), refDepth);
    shadow += shadowMap.SampleCmp(shadowSampler, uv + float2(texel, texel), refDepth);
    return shadow * 0.25;
}

float3 getNormalFromMap(VertexOutput input, GpuDrivenInstanceGpu inst, float4 sampledNormal)
{
    if (inst.pbrTextureFlags.y < 0.5)
    {
        return normalize(input.worldNormal);
    }
    float3 tangent = input.worldTangent;
    if (dot(tangent, tangent) < 1e-4)
    {
        return normalize(input.worldNormal);
    }
    tangent = normalize(tangent);
    float3 bitangent = normalize(cross(input.worldNormal, tangent)) * input.tangentSign;
    float3x3 tbn = float3x3(tangent, bitangent, normalize(input.worldNormal));
    float3 mapNormal = sampledNormal.xyz * 2.0 - 1.0;
    return normalize(mul(tbn, mapNormal));
}

float distributionGGX(float ndoth, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float denom = ndoth * ndoth * (a2 - 1.0) + 1.0;
    return a2 / max(3.14159265 * denom * denom, 0.0001);
}

float geometrySchlickGGX(float ndotv, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return ndotv / (ndotv * (1.0 - k) + k);
}

float geometrySmith(float ndotv, float ndotl, float roughness)
{
    return geometrySchlickGGX(ndotv, roughness) * geometrySchlickGGX(ndotl, roughness);
}

float3 fresnelSchlick(float cosTheta, float3 f0)
{
    return f0 + (1.0 - f0) * pow(1.0 - cosTheta, 5.0);
}

float punctualAtten(float dist, float range)
{
    if (range <= 1e-6 || dist >= range)
    {
        return 0.0;
    }
    float invSq = 1.0 / max(dist * dist, 1e-8);
    float t = 1.0 - dist / range;
    return invSq * t * t;
}

float3 lightDirAndAtten(GpuSceneLight light, float3 worldPos, out float atten)
{
    float type = light.positionType.w;
    float3 emit = light.emitRange.xyz;
    float emitLen = length(emit);
    emit = emitLen > 1e-6 ? emit / emitLen : float3(0.0, 0.0, -1.0);
    atten = 1.0;
    if (type < 0.5)
    {
        return normalize(-emit);
    }
    float3 toLight = light.positionType.xyz - worldPos;
    float dist = length(toLight);
    float3 L = dist > 1e-6 ? toLight / dist : float3(0.0, 0.0, 1.0);
    atten = punctualAtten(dist, light.emitRange.w);
    if (type > 1.5 && type < 2.5)
    {
        float cd = dot(-L, emit);
        float innerCos = light.coneArea.x;
        float outerCos = light.coneArea.y;
        atten *= saturate((cd - outerCos) / max(innerCos - outerCos, 1e-5));
    }
    return L;
}

float3 shadePbrLight(float ndotlScale, float3 L, float3 radiance, float3 normal,
                     float3 viewDir, float3 albedo, float metallic, float roughness,
                     float ao, bool twoSided)
{
    float3 n = (twoSided && dot(normal, viewDir) < 0.0) ? -normal : normal;
    float3 halfDir = normalize(L + viewDir);
    float ndotl = saturate(dot(n, L));
    float ndotv = saturate(dot(n, viewDir));
    float ndoth = saturate(dot(n, halfDir));
    float hdotv = saturate(dot(halfDir, viewDir));
    float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
    float d = distributionGGX(ndoth, roughness);
    float g = geometrySmith(ndotv, ndotl, roughness);
    float3 f = fresnelSchlick(hdotv, f0);
    float3 specular = (d * g * f) / max(4.0 * ndotv * ndotl, 0.001);
    float3 diffuse = (1.0 - f) * (1.0 - metallic) * albedo / 3.14159265;
    return (diffuse + specular) * radiance * ndotl * ao * ndotlScale;
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target
{
    GpuDrivenInstanceGpu inst = instances[input.instanceId];
    float4 sampledAlbedo = sampleBindless(inst.bindlessTextureIndices.x, input.uv);
    float4 sampledMr = sampleBindless(inst.bindlessTextureIndices.y, input.uv);
    float4 sampledNormal = sampleBindless(inst.bindlessTextureIndices.z, input.uv);
    float4 sampledAo = sampleBindless(inst.bindlessTextureIndices.w, input.uv);
    float4 baseSample = inst.materialFlags.y > 0.5 ? sampledAlbedo : float4(1.0, 1.0, 1.0, 1.0);
    float3 albedo = applyVertexColorToAlbedo(
        baseSample.rgb * inst.baseColorFactor.rgb, input.color,
        inst.materialFlags.y, inst.materialFlags.z);
    float alpha = baseSample.a * inst.baseColorFactor.a * input.color.a;
    clipCameraNearDither(inst.materialFlags.w, input.viewDepthClipXW, input.sv_position.xy);
    clipPackedVertexColorCoverage(input.color, inst.materialFlags.y);
    if (inst.metallicRoughnessFactors.w > 0.5 &&
        inst.metallicRoughnessFactors.w < 1.5)
    {
        clip(alpha - inst.metallicRoughnessFactors.z);
    }
    if (inst.materialFlags.x > 0.5)
    {
        return float4(albedo, alpha);
    }
    float metallic = inst.metallicRoughnessFactors.x;
    float roughness = inst.metallicRoughnessFactors.y;
    if (inst.pbrTextureFlags.x > 0.5)
    {
        roughness *= sampledMr.g;
        if (inst.materialFlags.z > 0.5)
        {
            metallic = 0.0;
        }
        else
        {
            metallic *= sampledMr.b;
        }
    }
    if (inst.materialFlags.z > 0.5)
    {
        metallic = 0.0;
    }
    float ao = inst.pbrTextureFlags.z > 0.5 ? sampledAo.r : 1.0;
    float3 normal = getNormalFromMap(input, inst, sampledNormal);
    float3 viewDir = normalize(ubo.cameraPosition.xyz - input.worldPos);
    float shadow = sampleShadowPCF(input.worldPos);
    bool twoSided = inst.pbrTextureFlags.w > 0.5;
    float3 color = float3(0.0, 0.0, 0.0);
    float occluder = 1.0;
    int count = int(ubo.lightCount.x);
    for (int i = 0; i < 8; ++i)
    {
        if (i >= count)
        {
            break;
        }
        GpuSceneLight light = ubo.lights[i];
        if ((inst.lightMask & (1u << i)) == 0u)
        {
            continue;
        }
        float shadowTerm = sampleLightShadowTerm(
            light, input.worldPos, shadow, shadowMap, shadowSampler,
            ubo.lightViewProjection, ubo.shadowParams, ubo.shadowSampling.vsmLightView,
            ubo.shadowSampling.vsmOriginLevels, ubo.shadowSampling.vsmParams,
            vsmPages, vsmPageTable, pointCubes, spotMaps,
            ubo.shadowSampling.spotViewProjections);
        if (light.colorFlags.w < 0.5)
        {
            occluder *= shadowTerm;
            continue;
        }
        float atten = 1.0;
        float3 lightDir = lightDirAndAtten(light, input.worldPos, atten);
        float3 radiance = light.colorFlags.rgb * atten * shadowTerm;
        color += shadePbrLight(1.0, lightDir, radiance, normal, viewDir, albedo,
                               metallic, roughness, ao, twoSided);
    }
    color += albedo * ubo.ambientColor.rgb * ao;
    color *= occluder;
    return float4(color, alpha);
}
