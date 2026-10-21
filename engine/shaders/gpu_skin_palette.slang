// GPU skin palette SSBO layout. Must match C++ GpuSkinPaletteData
// (512 tightly packed column-major float4x4, 32 KiB).
//
// StructuredBuffer<float4x4> can compile with ArrayStride 16, so index i
// does not land on joint i. Wrap the array in one structured element and
// read bonePalette[0].joint_matrices[i].

static const uint kMaxSkinJoints = 512;

struct GpuSkinPaletteData
{
    float4x4 joint_matrices[kMaxSkinJoints];
};

int4 skinJointIndicesFromFloat(float4 packed)
{
    return int4(packed + float4(0.5, 0.5, 0.5, 0.5));
}

float4x4 blendSkinMatrix(GpuSkinPaletteData palette, float4 weights, int4 joints)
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
        result += palette.joint_matrices[joints.x] * weights.x;
    }
    if (weights.y > 0.0 && joints.y >= 0 && joints.y < (int)kMaxSkinJoints)
    {
        result += palette.joint_matrices[joints.y] * weights.y;
    }
    if (weights.z > 0.0 && joints.z >= 0 && joints.z < (int)kMaxSkinJoints)
    {
        result += palette.joint_matrices[joints.z] * weights.z;
    }
    if (weights.w > 0.0 && joints.w >= 0 && joints.w < (int)kMaxSkinJoints)
    {
        result += palette.joint_matrices[joints.w] * weights.w;
    }

    if (weight_sum < 0.999 || weight_sum > 1.001)
    {
        result /= weight_sum;
    }
    return result;
}
