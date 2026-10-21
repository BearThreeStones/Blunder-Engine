// GPU skin palette SSBO layout. Must match C++ GpuSkinPaletteData memory:
// 512 tightly packed GLM column-major float4x4 (32 KiB) = 2048 float4 columns.
//
// Do not use float4x4 arrays in a StructuredBuffer. Slang/SPIR-V can emit
// ArrayStride 16 for those, so joint i reads overlapping columns (torn mesh,
// white spikes, stretched limbs). Index float4 columns instead: joint i is
// columns[i * 4 + 0..3], 64 bytes apart.
//
// Do not reconstruct a float4x4 from those columns. HLSL 16-scalar / m[i]
// constructors are row-major; SPIR-V matrices are column-major. The 16:25
// float4 load still built a transposed matrix, so Chocomel stayed torn while
// Pinda (fewer joints, less obvious) looked mostly intact. Blend GLM columns
// directly: M * p = c0*px + c1*py + c2*pz + c3*pw.
//
// Do not pass a 32 KiB palette struct by value into skinPoint.

static const uint kMaxSkinJoints = 512;

int4 skinJointIndicesFromFloat(float4 packed)
{
    return int4(packed + float4(0.5, 0.5, 0.5, 0.5));
}

float4 skinJointPoint(StructuredBuffer<float4> columns, int joint, float4 p)
{
    int b = joint * 4;
    return columns[b] * p.x + columns[b + 1] * p.y + columns[b + 2] * p.z +
           columns[b + 3] * p.w;
}

float3 skinJointNormal(StructuredBuffer<float4> columns, int joint, float3 n)
{
    int b = joint * 4;
    return columns[b].xyz * n.x + columns[b + 1].xyz * n.y +
           columns[b + 2].xyz * n.z;
}

float4 skinPoint(StructuredBuffer<float4> columns, float4 weights, int4 joints,
                 float4 p)
{
    float weight_sum = weights.x + weights.y + weights.z + weights.w;
    if (weight_sum <= 1e-6)
    {
        return p;
    }

    float4 result = 0;
    if (weights.x > 0.0 && joints.x >= 0 && joints.x < (int)kMaxSkinJoints)
    {
        result += skinJointPoint(columns, joints.x, p) * weights.x;
    }
    if (weights.y > 0.0 && joints.y >= 0 && joints.y < (int)kMaxSkinJoints)
    {
        result += skinJointPoint(columns, joints.y, p) * weights.y;
    }
    if (weights.z > 0.0 && joints.z >= 0 && joints.z < (int)kMaxSkinJoints)
    {
        result += skinJointPoint(columns, joints.z, p) * weights.z;
    }
    if (weights.w > 0.0 && joints.w >= 0 && joints.w < (int)kMaxSkinJoints)
    {
        result += skinJointPoint(columns, joints.w, p) * weights.w;
    }

    if (weight_sum < 0.999 || weight_sum > 1.001)
    {
        result /= weight_sum;
    }
    return result;
}

float3 skinNormal(StructuredBuffer<float4> columns, float4 weights, int4 joints,
                  float3 n)
{
    float weight_sum = weights.x + weights.y + weights.z + weights.w;
    if (weight_sum <= 1e-6)
    {
        return n;
    }

    float3 result = 0;
    if (weights.x > 0.0 && joints.x >= 0 && joints.x < (int)kMaxSkinJoints)
    {
        result += skinJointNormal(columns, joints.x, n) * weights.x;
    }
    if (weights.y > 0.0 && joints.y >= 0 && joints.y < (int)kMaxSkinJoints)
    {
        result += skinJointNormal(columns, joints.y, n) * weights.y;
    }
    if (weights.z > 0.0 && joints.z >= 0 && joints.z < (int)kMaxSkinJoints)
    {
        result += skinJointNormal(columns, joints.z, n) * weights.z;
    }
    if (weights.w > 0.0 && joints.w >= 0 && joints.w < (int)kMaxSkinJoints)
    {
        result += skinJointNormal(columns, joints.w, n) * weights.w;
    }

    if (weight_sum < 0.999 || weight_sum > 1.001)
    {
        result /= weight_sum;
    }
    return result;
}
