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
    // V1 と同じ Raw 画像と乗算色。既に表示用の色なので再変換しない。
    return ParticleTexture.Sample(ParticleSampler, input.Uv) * input.Color;
}