/// @file
/// @brief 骨行列で頂点と法線を変形し、Toon 描画と影の計算に必要な値を渡す。
/// @par エントリーポイント
/// `main`（頂点シェーダー）

/// @cond HLSL_IMPLEMENTATION
// V1 の SU_SkinningVS.hlsl を移植。ファイル名と Toon の計算・調整値を維持する。
#include "common.hlsl"

// 顔の範囲の画像。基本色と同じ UV で、白い所が目・口・顔の正面。結ばれていなければ 0 になり、幅は変わらない。
Texture2D FaceMaskTexture : register(t7);

// 目や口は輪郭の幅より細かく、押し出すと黒い殻が表へ突き抜ける。画像の白い所は押し出さない。
// 画像の外に残る顔の頂点（bodyWeight が 0）はあごの輪郭なので、線を残して幅だけを変える。
float ComputeFaceOutlineScale(float2 uv, float bodyWeight)
{
    uint width;
    uint height;
    FaceMaskTexture.GetDimensions(width, height);
    float mask = FaceMaskTexture.Load(int3(frac(uv) * float2(width, height), 0)).r;
    return (1.0f - mask) * lerp(OutlineFaceScale, 1.0f, bodyWeight);
}

PixelInput main(in SkinnedVertexInput input)
{
    PixelInput output = (PixelInput)0;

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

    float outlineExpansion = OutlineDrawingEnabled > 0.5f
        ? ComputeOutlineExpansion() * ComputeFaceOutlineScale(input.Uv, input.Color.r) : 0.0f;
    float3 outlinedWorldPosition = ComputeOutlinedWorldPosition(output.WorldPosition, output.Normal, outlineExpansion);
    if (OutlineDrawingEnabled > 0.5f && outlineExpansion <= 0.0f)
    {
        // 押し出さない場合は、両面の板にも外輪郭色を重ねない。
        output.Color.a = 0.0f;
    }
    output.Position = mul(mul(float4(outlinedWorldPosition, worldPos.w), View), Projection);
    output.ClipPosition = output.Position;
    return output;
}

/// @endcond
