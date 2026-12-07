/// @file
/// @brief リニア SDR 色へコントラスト、彩度、暖色・寒色の補正をかける。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D InputTexture : register(t0);
SamplerState LinearSampler : register(s0);

cbuffer ColorGradingBuffer : register(b10)
{
    float Enabled;
    float Contrast;
    float Saturation;
    float Temperature;
};

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    uint width, height;
    InputTexture.GetDimensions(width, height);
    const float2 uv = position.xy / float2(width, height);
    float3 color = saturate(InputTexture.Sample(LinearSampler, uv).rgb);
    if (Enabled <= 0.5f)
    {
        return float4(color, 1.0f);
    }

    color = (color - 0.5f) * Contrast + 0.5f;
    const float luminance = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    color = lerp(luminance.xxx, color, Saturation);
    const float warm = max(Temperature, 0.0f);
    const float cool = max(-Temperature, 0.0f);
    color *= float3(1.0f + warm * 0.10f, 1.0f, 1.0f + cool * 0.10f);
    return float4(saturate(color), 1.0f);
}

/// @endcond
