// CPU の BloomBufferData と同じ配置。TexelSize はこのパスの出力サイズの逆数。
Texture2D InputTexture : register(t0);
SamplerState LinearSampler : register(s0);
cbuffer BloomBuffer : register(b10)
{
    float2 TexelSize;
    float2 Direction;
    float Threshold;
    float Intensity;
    float2 BloomPadding;
};
