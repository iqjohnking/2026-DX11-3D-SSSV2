/// @file
/// @brief テクスチャと頂点色を合成し、表示用の sRGB に変換する。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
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
    float3 linearColor = saturate(color.rgb);
    color.rgb = float3(
        linearColor.r <= 0.0031308f ? linearColor.r * 12.92f : 1.055f * pow(linearColor.r, 1.0f / 2.4f) - 0.055f,
        linearColor.g <= 0.0031308f ? linearColor.g * 12.92f : 1.055f * pow(linearColor.g, 1.0f / 2.4f) - 0.055f,
        linearColor.b <= 0.0031308f ? linearColor.b * 12.92f : 1.055f * pow(linearColor.b, 1.0f / 2.4f) - 0.055f);
    return color;
}

/// @endcond
