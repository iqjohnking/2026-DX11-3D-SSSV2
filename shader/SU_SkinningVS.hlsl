// V1 の SU_SkinningVS.hlsl を移植。ファイル名と Toon の計算・調整値を維持する。
#include "common.hlsl"

PixelInput main(in SkinnedVertexInput input)
{
    PixelInput output;

    float4 skinnedPos = 0.0f;
    float3 skinnedNormal = 0.0f;
    float3 skinnedTangent = 0.0f;
    float totalWeight = 0.0f;

    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        const float weight = input.BoneWeights[i];
        const uint boneIndex = input.BoneIndices[i];
        if (weight <= 0.0f || boneIndex >= SKINNING_MAX_BONES)
        {
            continue;
        }

        const matrix bone = BoneMatrices[boneIndex];
        skinnedPos += mul(float4(input.Position, 1.0f), bone) * weight;
        skinnedNormal += mul(input.Normal, (float3x3)bone) * weight;
        skinnedTangent += mul(input.Tangent, (float3x3)bone) * weight;
        totalWeight += weight;
    }

    float4 localPos = totalWeight > 0.0f ? skinnedPos : float4(input.Position, 1.0f);
    float3 localNormal = totalWeight > 0.0f ? normalize(skinnedNormal) : input.Normal;
    float3 localTangent = totalWeight > 0.0f ? normalize(skinnedTangent) : input.Tangent;

    float4 worldPos = mul(localPos, World);
    float4 viewPos = mul(worldPos, View);
    float4 clipPos = mul(viewPos, Projection);

    output.Position = clipPos;
    output.ClipPosition = clipPos;
    output.WorldPosition = worldPos.xyz;

    float3x3 world3x3 = (float3x3)World;
    float3 axisLengthSq = float3(
        max(dot(world3x3[0], world3x3[0]), 1.0e-6f),
        max(dot(world3x3[1], world3x3[1]), 1.0e-6f),
        max(dot(world3x3[2], world3x3[2]), 1.0e-6f));
    output.Normal = normalize(mul(localNormal / axisLengthSq, world3x3));
    output.Tangent = normalize(mul(localTangent / axisLengthSq, world3x3));
    output.Color = input.Color;
    output.Uv = input.Uv;
    output.FaceUv = input.FaceUv;

    return output;
}
