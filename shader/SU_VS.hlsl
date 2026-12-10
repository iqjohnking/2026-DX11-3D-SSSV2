/// @file
/// @brief 静的モデルの頂点を変換し、ワールド法線と材質計算に必要な値を渡す。
/// @par エントリーポイント
/// `main`（頂点シェーダー）

/// @cond HLSL_IMPLEMENTATION
// V1 の SU_VS.hlsl を移植。ファイル名と Toon の計算・調整値を維持する。
#include "common.hlsl"

PixelInput main(in VertexInput input)
{
    PixelInput output = (PixelInput)0;

    float4 localPos = float4(input.Position, 1.0f);
    float4 worldPos = mul(localPos, World);
    output.WorldPosition = worldPos.xyz;
    float3x3 world3x3 = (float3x3)World;
    float3 axisLengthSq = float3(
        max(dot(world3x3[0], world3x3[0]), 1.0e-6f),
        max(dot(world3x3[1], world3x3[1]), 1.0e-6f),
        max(dot(world3x3[2], world3x3[2]), 1.0e-6f));
    output.Normal = normalize(mul(input.Normal / axisLengthSq, world3x3));
    output.Tangent = normalize(mul(input.Tangent / axisLengthSq, world3x3));
    output.Color = input.Color;
    output.Uv = input.Uv;
#if defined(PLATFORM_ATLAS)
    output.AtlasBounds = float4(min(input.Uv, input.OppositeUv), max(input.Uv, input.OppositeUv));
    // 面の 2 軸を変換し、Transform の拡大率を繰り返し数に反映する。
    float3 bitangent = cross(input.Normal, input.Tangent);
    float2 faceScale = float2(length(mul(input.Tangent, world3x3)), length(mul(bitangent, world3x3)));
    output.Uv = input.Color.rg * faceScale;
    output.Color = 1.0f;
    // 平台に顔の UV はないため、代わりに砂ぼこり用の座標（左端と下端からの実寸）を渡す。
    // 物体の位置でずらし、同じ形の足場に同じ模様が並ぶのを避ける。
    output.FaceUv = float2(input.Color.b * faceScale.x + World[3].x + World[3].z, input.Color.a * faceScale.y);
#else
    output.FaceUv = input.Uv;
#endif

    float outlineExpansion = OutlineDrawingEnabled > 0.5f ? ComputeOutlineExpansion() : 0.0f;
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
