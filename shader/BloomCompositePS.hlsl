/// @file
/// @brief ぼかした明部を HDR のシーン色へ強度付きで加算する。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
#include "BloomCommon.hlsli"
Texture2D BloomTexture : register(t1);

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    const float2 uv = position.xy * TexelSize;
    const float3 sceneColor = InputTexture.Load(int3(position.xy, 0)).rgb;
    const float3 bloomColor = BloomTexture.Sample(LinearSampler, uv).rgb;
    return float4(sceneColor + bloomColor * Intensity, 1.0f);
}

/// @endcond
