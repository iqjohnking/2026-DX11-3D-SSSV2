/// @file
/// @brief 表示用の色を画面中央へ向かって引き伸ばす。中央は鮮明なまま、外側ほど強くぼかす。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D InputTexture : register(t0);
SamplerState LinearSampler : register(s0);

cbuffer RadialBlurBuffer : register(b10)
{
    float Strength;
    float3 Padding;
};

static const int kSampleCount = 12;

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    uint width, height;
    InputTexture.GetDimensions(width, height);
    const float2 uv = position.xy / float2(width, height);
    const float2 toCenter = float2(0.5f, 0.5f) - uv;
    // 中央の付近はぼかさない。
    const float amount = Strength * smoothstep(0.1f, 0.6f, length(toCenter));

    float3 color = 0.0f;
    [unroll]
    for (int i = 0; i < kSampleCount; ++i)
    {
        const float t = (float)i / (float)(kSampleCount - 1);
        color += InputTexture.SampleLevel(LinearSampler, uv + toCenter * amount * t, 0.0f).rgb;
    }
    return float4(color / kSampleCount, 1.0f);
}

/// @endcond
