/// @file
/// @brief Bloom の各パスで共有するテクスチャと定数バッファ。TexelSize の基準は出力サイズ。

/// @cond HLSL_IMPLEMENTATION
// CPU の BloomBufferData と同じ配置。TexelSize はこのパスの出力サイズの逆数。
Texture2D InputTexture : register(t0);
SamplerState LinearSampler : register(s0);
cbuffer BloomBuffer : register(b10)
{
    float2 TexelSize;
    float2 Direction;
    float Threshold;
    float Intensity;
    // 1 なら RGB の最大値、0 なら輝度で閾値と比べる。
    float ExtractMaxChannel;
    float BloomPadding;
};

/// @endcond
