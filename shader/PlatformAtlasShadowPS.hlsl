/// @file
/// @brief 平台のアトラスのアルファで影の抜き形状を決め、残った画素の深度を書く。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
#define PLATFORM_ATLAS
#include "common.hlsl"
#include "PlatformAtlasSampling.hlsli"

Texture2D Atlas : register(t0);
SamplerState AtlasSampler : register(s0);

float main(PixelInput input) : SV_Target
{
    clip(SamplePlatformAtlas(Atlas, AtlasSampler, input.Uv, input.AtlasBounds).a - 0.5f);
    return input.Position.z;
}

/// @endcond
