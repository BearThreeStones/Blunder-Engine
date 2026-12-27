// Packed GPU-driven instance / meshlet records. Must match
// engine/src/runtime/function/render/gpu_driven/gpu_driven_types.h.

struct GpuDrivenInstanceGpu
{
    float4x4 world;
    float4x4 normalMatrix;
    uint4 bindlessTextureIndices;
    float4 baseColorFactor;
    float4 metallicRoughnessFactors;
    float4 pbrTextureFlags;
    float4 materialFlags;  // x unlit/paper, y albedo map, z roughness-only MR, w camera-near dither fade
    uint receiverId;
    uint flags;
    uint meshletOffset;
    uint meshletCount;
    uint lightMask;
    uint pad0;
    uint pad1;
    uint pad2;
};

struct GpuDrivenMeshletGpu
{
    float4 sphere;
    float4 cone;
    uint instanceIndex;
    uint firstIndex;
    uint indexCount;
    uint flags;
    uint vertexOffset;
    uint vertexCount;
    uint triangleOffset;
    uint triangleCount;
};

struct GpuDrivenCullUniforms
{
    float4x4 viewProjection;
    float4 cameraPosition;
    float4 frustumPlanes[6];
    uint meshletCount;
    uint hizEnabled;
    uint hizMipCount;
    uint skipCone;
    uint compactCommands;
    uint pad0;
    uint pad1;
    uint pad2;
    float4 hizSize;
    uint castersOnly;
    uint linkCount;
    uint pad3;
    uint pad4;
    uint4 linkIds[4];
};

struct GpuDrivenEmitUniforms
{
    uint uniqueCount;
    uint compactCommands;
    uint skipLate;
    uint pad1;
};

struct GpuDrivenMeshTaskPackUniforms
{
    uint batchCount;
    uint packShadow;
    uint pad1;
    uint pad2;
};

struct GpuDrivenHizRetestUniforms
{
    float4x4 viewProjection;
    float4 cameraPosition;
    float4 hizSize; // xy pixels, z mip count, w enabled
    uint uniqueCount;
    uint pad0;
    uint pad1;
    uint pad2;
};

struct DrawIndexedIndirectCommand
{
    uint indexCount;
    uint instanceCount;
    uint firstIndex;
    uint vertexOffset;
    uint firstInstance;
    uint pad0;
    uint pad1;
    uint pad2;
};

/// Matches VkDrawMeshTasksIndirectCommandEXT (12 bytes) plus pad for SSBO
/// StructuredBuffer alignment. Indirect stride uses the full 16 bytes.
struct DrawMeshTasksIndirectCommand
{
    uint groupCountX;
    uint groupCountY;
    uint groupCountZ;
    uint pad0;
};

static const uint kGpuDrivenFlagTwoSided = 1u;
static const uint kGpuDrivenFlagSkipCone = 2u;
static const uint kGpuDrivenFlagNotShadowCaster = 8u;
static const uint kGpuDrivenMeshletBatchShift = 16u;

// Packed MeshVertex / Vertex. Must match mesh_asset.h and vulkan_buffer.h.
static const uint kMeshVertexStride = 64u;
static const uint kMeshVertexNormalOffset = 12u;
static const uint kMeshVertexUvOffset = 24u;
static const uint kMeshVertexTangentOffset = 32u;
static const uint kMeshVertexColorOffset = 48u;
