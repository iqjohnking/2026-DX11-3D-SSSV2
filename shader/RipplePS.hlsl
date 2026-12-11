/// @file
/// @brief 表示用の色に、一点から広がる波紋の歪みと淡い光を掛ける。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D InputTexture : register(t0);
SamplerState LinearSampler : register(s0);

cbuffer RippleBuffer : register(b10)
{
    float2 Center;
    float Radius;
    float Width;
    float Strength;
    float3 Padding;
};

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    uint width, height;
    InputTexture.GetDimensions(width, height);
    const float aspect = (float)width / (float)height;
    const float2 screenUv = position.xy / float2(width, height);

    // 高さを基準にした距離で円にし、帯の上の画素を外向きに押し出す。帯の縁は柔らかく消す。
    const float2 offset = (screenUv - Center) * float2(aspect, 1.0f);
    const float distance = length(offset);
    const float ring = (Width > 0.0f) ? 1.0f - smoothstep(0.0f, Width, abs(distance - Radius)) : 0.0f;
    const float2 outward = (distance > 1.0e-4f) ? offset / distance : float2(0.0f, 0.0f);
    const float2 uv = screenUv - outward / float2(aspect, 1.0f) * ring * Strength;

    float3 color = InputTexture.SampleLevel(LinearSampler, uv, 0.0f).rgb;
    color += ring * Strength * 6.0f * float3(0.85f, 0.8f, 1.0f);
    return float4(saturate(color), 1.0f);
}

/// @endcond
