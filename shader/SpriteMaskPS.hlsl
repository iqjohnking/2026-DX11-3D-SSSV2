/// @file
/// @brief 赤チャンネルを透明度マスクとして読み、頂点色を sRGB で出力する。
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
    float mask = SpriteTexture.Sample(TextureSampler, input.Uv).r;
    // SpritePS と同じく頂点色はリニア値。UNORM 画面へ出す前に sRGB へ戻す。
    return float4(LinearToSrgb(input.Color.rgb), mask * input.Color.a);
}

/// @endcond
