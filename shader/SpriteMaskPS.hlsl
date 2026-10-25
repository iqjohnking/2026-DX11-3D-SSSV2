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
    return float4(input.Color.rgb, mask * input.Color.a);
}
