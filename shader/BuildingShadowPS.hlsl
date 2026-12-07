/// @file
/// @brief 建物の抜き形状をテクスチャのアルファで判定し、残った画素の深度を影へ書く。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
#include "common.hlsl"

Texture2D BuildingTexture : register(t0);
SamplerState BuildingSampler : register(s0);

// SU_VS の出力と同じ並びで受け取る。一部だけ宣言すると UV が別の要素とずれる。
float main(PixelInput input) : SV_Target
{
    clip(BuildingTexture.Sample(BuildingSampler, input.Uv).a - 0.5f);
    return input.Position.z;
}

/// @endcond
