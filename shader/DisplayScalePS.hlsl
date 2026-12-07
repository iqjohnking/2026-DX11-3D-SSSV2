/// @file
/// @brief 縦横比を保って描画結果を画面の中央へ拡大縮小し、余白を黒で埋める。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D InputTexture : register(t0);
SamplerState LinearSampler : register(s0);

cbuffer DisplayBuffer : register(b10)
{
    float2 OutputSize;
    float2 Padding;
};

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    uint width, height;
    InputTexture.GetDimensions(width, height);
    float2 inputSize = float2(width, height);
    float scale = min(OutputSize.x / inputSize.x, OutputSize.y / inputSize.y);
    float2 displayedSize = inputSize * scale;
    float2 uv = (position.xy - (OutputSize - displayedSize) * 0.5f) / displayedSize;
    if (any(uv < 0.0f) || any(uv > 1.0f)) return float4(0.0f, 0.0f, 0.0f, 1.0f);
    return InputTexture.Sample(LinearSampler, uv);
}

/// @endcond
