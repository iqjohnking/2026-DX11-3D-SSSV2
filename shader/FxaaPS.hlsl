/// @file
/// @brief 周辺の明度差から輪郭を検出し、輪郭に沿ってサンプルを混ぜる。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D InputTexture : register(t0);
SamplerState LinearSampler : register(s0);

cbuffer FxaaBuffer : register(b10)
{
    float2 TexelSize;
    float Enabled;
    float Padding;
};

float Luma(float3 color)
{
    return dot(color, float3(0.299f, 0.587f, 0.114f));
}

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    uint width, height;
    InputTexture.GetDimensions(width, height);
    const float2 uv = position.xy / float2(width, height);
    const float3 rgbM = InputTexture.Sample(LinearSampler, uv).rgb;
    if (Enabled <= 0.5f)
    {
        return float4(rgbM, 1.0f);
    }

    const float3 rgbNW = InputTexture.Sample(LinearSampler, uv + TexelSize * float2(-1.0f, -1.0f)).rgb;
    const float3 rgbNE = InputTexture.Sample(LinearSampler, uv + TexelSize * float2( 1.0f, -1.0f)).rgb;
    const float3 rgbSW = InputTexture.Sample(LinearSampler, uv + TexelSize * float2(-1.0f,  1.0f)).rgb;
    const float3 rgbSE = InputTexture.Sample(LinearSampler, uv + TexelSize * float2( 1.0f,  1.0f)).rgb;

    const float lumaNW = Luma(rgbNW);
    const float lumaNE = Luma(rgbNE);
    const float lumaSW = Luma(rgbSW);
    const float lumaSE = Luma(rgbSE);
    const float lumaM = Luma(rgbM);
    const float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    const float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    if (lumaMax - lumaMin < max(0.0312f, lumaMax * 0.125f))
    {
        return float4(rgbM, 1.0f);
    }

    float2 direction;
    direction.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    direction.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));
    const float directionReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.03125f, 0.0078125f);
    const float reciprocalDirectionMinimum = 1.0f / (min(abs(direction.x), abs(direction.y)) + directionReduce);
    direction = clamp(direction * reciprocalDirectionMinimum, -8.0f, 8.0f) * TexelSize;

    const float3 rgbA = 0.5f * (
        InputTexture.Sample(LinearSampler, uv + direction * (1.0f / 3.0f - 0.5f)).rgb +
        InputTexture.Sample(LinearSampler, uv + direction * (2.0f / 3.0f - 0.5f)).rgb);
    const float3 rgbB = rgbA * 0.5f + 0.25f * (
        InputTexture.Sample(LinearSampler, uv + direction * -0.5f).rgb +
        InputTexture.Sample(LinearSampler, uv + direction *  0.5f).rgb);
    const float lumaB = Luma(rgbB);
    return float4((lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB, 1.0f);
}

/// @endcond
