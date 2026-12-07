/// @file
/// @brief リニア HDR をリニア SDR へ圧縮する。表示用の変換は後段で行う。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
// HDR をリニア SDR へ圧縮する。表示色への変換は後段で一度だけ行う。
Texture2D HdrTexture : register(t0);

cbuffer ToneMappingBuffer : register(b10)
{
    float Exposure;
    float ToneMappingEnabled;
    float2 ToneMappingPadding;
};

// 入力は非負のリニア Rec. 709 HDR 色、出力は [0, 1] のリニア色。
float3 PbrNeutralToneMapping(float3 color)
{
    const float startCompression = 0.8f - 0.04f;
    const float desaturation = 0.15f;
    const float minimumChannel = min(color.r, min(color.g, color.b));
    const float offset = (minimumChannel < 0.08f)
        ? minimumChannel - 6.25f * minimumChannel * minimumChannel
        : 0.04f;

    color -= offset;
    const float peak = max(color.r, max(color.g, color.b));
    float3 mappedColor = color;
    if (peak >= startCompression)
    {
        const float distanceToWhite = 1.0f - startCompression;
        const float newPeak = 1.0f - distanceToWhite * distanceToWhite /
            (peak + distanceToWhite - startCompression);
        mappedColor *= newPeak / max(peak, 0.0001f);

        const float desaturationAmount = 1.0f - 1.0f /
            (desaturation * (peak - newPeak) + 1.0f);
        mappedColor = lerp(mappedColor, newPeak.xxx, desaturationAmount);
    }
    return saturate(mappedColor);
}

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    float3 hdrColor = max(HdrTexture.Load(int3(position.xy, 0)).rgb, 0.0f);
    float3 mappedColor = (ToneMappingEnabled > 0.5f)
        ? PbrNeutralToneMapping(hdrColor * Exposure)
        : saturate(hdrColor);
    return float4(mappedColor, 1.0f);
}

/// @endcond
