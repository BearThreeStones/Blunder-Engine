// GPU skin palette SSBO layout. Must match C++ GpuSkinPaletteData memory:
// 512 tightly packed GLM column-major float4x4 (32 KiB).
//
// Bind as ByteAddressBuffer and Load4 at byte offset joint*64 + col*16.
// StructuredBuffer<float4x4> can emit ArrayStride 16 (torn mesh).
// StructuredBuffer<float4> + float4x4 ctor transposes under SPIR-V.
// Blend GLM columns directly: M * p = c0*px + c1*py + c2*pz + c3*pw.

static const uint kMaxSkinJoints = 512;

int4 skinJointIndicesFromFloat(float4 packed)
{
    return int4(
        packed.x < 0.0 ? -1 : int(packed.x + 0.5),
        packed.y < 0.0 ? -1 : int(packed.y + 0.5),
        packed.z < 0.0 ? -1 : int(packed.z + 0.5),
        packed.w < 0.0 ? -1 : int(packed.w + 0.5));
}

float4 skinLoadColumn(ByteAddressBuffer columns, int joint, int col)
{
    return asfloat(columns.Load4((uint)(joint * 64 + col * 16)));
}

float4 skinJointPoint(ByteAddressBuffer columns, int joint, float4 p)
{
    return skinLoadColumn(columns, joint, 0) * p.x +
           skinLoadColumn(columns, joint, 1) * p.y +
           skinLoadColumn(columns, joint, 2) * p.z +
           skinLoadColumn(columns, joint, 3) * p.w;
}

float3 skinJointNormal(ByteAddressBuffer columns, int joint, float3 n)
{
    return skinLoadColumn(columns, joint, 0).xyz * n.x +
           skinLoadColumn(columns, joint, 1).xyz * n.y +
           skinLoadColumn(columns, joint, 2).xyz * n.z;
}

float4 skinPoint(ByteAddressBuffer columns, float4 weights, int4 joints,
                 float4 p)
{
    float4 result = 0;
    float weight_sum = 0.0;
    if (weights.x > 0.0 && joints.x >= 0 && joints.x < (int)kMaxSkinJoints)
    {
        result += skinJointPoint(columns, joints.x, p) * weights.x;
        weight_sum += weights.x;
    }
    if (weights.y > 0.0 && joints.y >= 0 && joints.y < (int)kMaxSkinJoints)
    {
        result += skinJointPoint(columns, joints.y, p) * weights.y;
        weight_sum += weights.y;
    }
    if (weights.z > 0.0 && joints.z >= 0 && joints.z < (int)kMaxSkinJoints)
    {
        result += skinJointPoint(columns, joints.z, p) * weights.z;
        weight_sum += weights.z;
    }
    if (weights.w > 0.0 && joints.w >= 0 && joints.w < (int)kMaxSkinJoints)
    {
        result += skinJointPoint(columns, joints.w, p) * weights.w;
        weight_sum += weights.w;
    }

    if (weight_sum <= 1e-6)
    {
        return p;
    }
    if (weight_sum < 0.999 || weight_sum > 1.001)
    {
        result /= weight_sum;
    }
    return result;
}

float3 skinNormal(ByteAddressBuffer columns, float4 weights, int4 joints,
                  float3 n)
{
    float3 result = 0;
    float weight_sum = 0.0;
    if (weights.x > 0.0 && joints.x >= 0 && joints.x < (int)kMaxSkinJoints)
    {
        result += skinJointNormal(columns, joints.x, n) * weights.x;
        weight_sum += weights.x;
    }
    if (weights.y > 0.0 && joints.y >= 0 && joints.y < (int)kMaxSkinJoints)
    {
        result += skinJointNormal(columns, joints.y, n) * weights.y;
        weight_sum += weights.y;
    }
    if (weights.z > 0.0 && joints.z >= 0 && joints.z < (int)kMaxSkinJoints)
    {
        result += skinJointNormal(columns, joints.z, n) * weights.z;
        weight_sum += weights.z;
    }
    if (weights.w > 0.0 && joints.w >= 0 && joints.w < (int)kMaxSkinJoints)
    {
        result += skinJointNormal(columns, joints.w, n) * weights.w;
        weight_sum += weights.w;
    }

    if (weight_sum <= 1e-6)
    {
        return n;
    }
    if (weight_sum < 0.999 || weight_sum > 1.001)
    {
        result /= weight_sum;
    }
    return result;
}
