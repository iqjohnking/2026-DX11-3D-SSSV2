/// @file
/// @brief 粒子のテクスチャ色と頂点色を乗算し、リニア HDR 色を返す。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D ParticleTexture : register(t0);
SamplerState ParticleSampler : register(s0);

struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
};
float4 main(PixelInput input) : SV_TARGET
{
    // sRGB 画像のサンプルと頂点色はリニア値。HDR へ出し、sRGB 変換は Tone Mapping に任せる。
    return ParticleTexture.Sample(ParticleSampler, input.Uv) * input.Color;
}

/// @endcond
