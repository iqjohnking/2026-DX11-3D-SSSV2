/// @file
/// @brief テクスチャと頂点色を合成し、表示用の sRGB に変換する。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
#include "ColorSpace.hlsli"

Texture2D SpriteTexture : register(t0);
SamplerState TextureSampler : register(s0);

struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
};
float4 main(PixelInput input) : SV_TARGET
{
    float4 color = SpriteTexture.Sample(TextureSampler, input.Uv) * input.Color;
    // 色画像の sRGB サンプルはリニア値。現在の UNORM 画面へ出す前に RGB を戻す。
    color.rgb = LinearToSrgb(color.rgb);
    return color;
}

/// @endcond
