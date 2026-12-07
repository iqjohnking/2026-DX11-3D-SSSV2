/// @file
/// @brief 赤チャンネルを透明度マスクとして読み、頂点色を sRGB で出力する。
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
    float mask = SpriteTexture.Sample(TextureSampler, input.Uv).r;
    // SpritePS と同じく頂点色はリニア値。UNORM 画面へ出す前に sRGB へ戻す。
    float3 c = saturate(input.Color.rgb);
    float3 srgb = lerp(c * 12.92f, 1.055f * pow(c, 1.0f / 2.4f) - 0.055f, step(0.0031308f, c));
    return float4(srgb, mask * input.Color.a);
}

/// @endcond
