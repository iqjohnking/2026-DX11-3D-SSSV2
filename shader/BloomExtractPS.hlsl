#include "BloomCommon.hlsli"

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    const float2 uv = position.xy * TexelSize;
    const float3 color = max(InputTexture.Sample(LinearSampler, uv).rgb, 0.0f);
    const float luminance = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    // 閾値を超えた分だけ抽出し、境界で急に画像全体が加算されるのを避ける。
    const float weight = max(luminance - Threshold, 0.0f) / max(luminance, 0.0001f);
    return float4(color * weight, 1.0f);
}
