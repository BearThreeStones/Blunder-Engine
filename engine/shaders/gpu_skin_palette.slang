// GPU skin palette SSBO layout. Must match C++ GpuSkinPaletteData memory:
// 512 tightly packed GLM column-major float4x4 (32 KiB) = 2048 float4 columns.
//
// Do not use float4x4 arrays in a StructuredBuffer. Slang/SPIR-V can emit
// ArrayStride 16 for those, so joint i reads overlapping columns (torn mesh,
// white spikes, stretched limbs). Index float4 columns instead: joint i is
// columns[i * 4 + 0..3], 64 bytes apart.
//
// Do not pass a 32 KiB palette struct by value into blendSkinMatrix.

static const uint kMaxSkinJoints = 512;

int4 skinJointIndicesFromFloat(float4 packed)
{
    return int4(packed + float4(0.5, 0.5, 0.5, 0.5));
}

float4x4 loadSkinJoint(StructuredBuffer<float4> columns, int joint)
{
    int b = joint * 4;
    float4 c0 = columns[b];
    float4 c1 = columns[b + 1];
    float4 c2 = columns[b + 2];
    float4 c3 = columns[b + 3];
    // HLSL 16-scalar constructor is row-major in index space. Columns from
    // GLM memory become the mathematical matrix used by mul(M, v).
    return float4x4(
        c0.x, c1.x, c2.x, c3.x,
        c0.y, c1.y, c2.y, c3.y,
        c0.z, c1.z, c2.z, c3.z,
        c0.w, c1.w, c2.w, c3.w);
}

float4x4 blendSkinMatrix(StructuredBuffer<float4> columns, float4 weights, int4 joints)
{
    float4x4 result = (float4x4)0;
    float weight_sum = weights.x + weights.y + weights.z + weights.w;
    if (weight_sum <= 1e-6)
    {
        return float4x4(
            1, 0, 0, 0,
            0, 1, 0, 0,
            0, 0, 1, 0,
            0, 0, 0, 1);
    }

    if (weights.x > 0.0 && joints.x >= 0 && joints.x < (int)kMaxSkinJoints)
    {
        result += loadSkinJoint(columns, joints.x) * weights.x;
    }
    if (weights.y > 0.0 && joints.y >= 0 && joints.y < (int)kMaxSkinJoints)
    {
        result += loadSkinJoint(columns, joints.y) * weights.y;
    }
    if (weights.z > 0.0 && joints.z >= 0 && joints.z < (int)kMaxSkinJoints)
    {
        result += loadSkinJoint(columns, joints.z) * weights.z;
    }
    if (weights.w > 0.0 && joints.w >= 0 && joints.w < (int)kMaxSkinJoints)
    {
        result += loadSkinJoint(columns, joints.w) * weights.w;
    }

    if (weight_sum < 0.999 || weight_sum > 1.001)
    {
        result /= weight_sum;
    }
    return result;
}
