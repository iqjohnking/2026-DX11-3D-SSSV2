#include "InstanceOverride.hlsli"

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
    if (TextureEnable != 0) color *= DiffuseTexture.Sample(TextureSampler, input.Uv);
    color = ApplyInstanceOverride(color);
    // 髪や服の透明画素に深度を書き込まない。Toon / AlphaDither は後続の移植で追加する。
    clip(color.a - 1.0f / 255.0f);
    float3 linearColor = saturate(color.rgb);
    color.rgb = float3(
        linearColor.r <= 0.0031308f ? linearColor.r * 12.92f : 1.055f * pow(linearColor.r, 1.0f / 2.4f) - 0.055f,
        linearColor.g <= 0.0031308f ? linearColor.g * 12.92f : 1.055f * pow(linearColor.g, 1.0f / 2.4f) - 0.055f,
        linearColor.b <= 0.0031308f ? linearColor.b * 12.92f : 1.055f * pow(linearColor.b, 1.0f / 2.4f) - 0.055f);
    return color;
}
