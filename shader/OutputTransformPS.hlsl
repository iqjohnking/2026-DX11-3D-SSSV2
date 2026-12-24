/// @file
/// @brief リニア SDR の RGB を表示用の sRGB へ変換する。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
#include "ColorSpace.hlsli"

Texture2D InputTexture : register(t0);

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    return float4(LinearToSrgb(InputTexture.Load(int3(position.xy, 0)).rgb), 1.0f);
}

/// @endcond
