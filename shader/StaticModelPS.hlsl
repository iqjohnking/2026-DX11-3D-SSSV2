#include "InstanceOverride.hlsli"

// MaterialData は 80 バイト。CPU の項目順序と 32 ビットのフラグを維持する。
cbuffer Material : register(b1)
{
    float4 Ambient;
    float4 Diffuse;
    float4 Specular;
    float4 Emission;
    float Shininess;
    uint TextureEnable;
    uint FaceSDFEnable;
    uint Padding;
};
Texture2D DiffuseTexture : register(t0);
SamplerState TextureSampler : register(s0);

struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
};
float4 main(PixelInput input) : SV_TARGET
{
    float4 color = input.Color * Diffuse;
    if (TextureEnable != 0)
        color *= DiffuseTexture.Sample(TextureSampler, input.Uv);
    color = ApplyInstanceOverride(color);
    // sRGB 画像のサンプリング後はリニア値。UNORM の画面出力用に RGB だけを sRGB に戻す。
    float3 linearColor = saturate(color.rgb);
    color.rgb = float3(
        linearColor.r <= 0.0031308f ? linearColor.r * 12.92f : 1.055f * pow(linearColor.r, 1.0f / 2.4f) - 0.055f,
        linearColor.g <= 0.0031308f ? linearColor.g * 12.92f : 1.055f * pow(linearColor.g, 1.0f / 2.4f) - 0.055f,
        linearColor.b <= 0.0031308f ? linearColor.b * 12.92f : 1.055f * pow(linearColor.b, 1.0f / 2.4f) - 0.055f);
    return color;
}
