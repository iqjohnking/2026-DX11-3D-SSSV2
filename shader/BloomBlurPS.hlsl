/// @file
/// @brief Bloom の明部に水平または垂直方向の分離ガウスぼかしをかける。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
#include "BloomCommon.hlsli"

// V1 と同じ分離 Gaussian フィルター。係数とサンプル位置は演算法の定数。
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    const float2 uv = position.xy * TexelSize;
    const float2 stepUv = TexelSize * Direction;
    float3 color = InputTexture.Sample(LinearSampler, uv).rgb * 0.227027f;
    color += InputTexture.Sample(LinearSampler, uv + stepUv * 1.384615f).rgb * 0.316216f;
    color += InputTexture.Sample(LinearSampler, uv - stepUv * 1.384615f).rgb * 0.316216f;
    color += InputTexture.Sample(LinearSampler, uv + stepUv * 3.230769f).rgb * 0.070270f;
    color += InputTexture.Sample(LinearSampler, uv - stepUv * 3.230769f).rgb * 0.070270f;
    return float4(color, 1.0f);
}

/// @endcond
