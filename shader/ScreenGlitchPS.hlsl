/// @file
/// @brief 表示用の色を、上下の錯開・横帯のずれ・色の分離・横の残像・白み で乱す。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D InputTexture : register(t0);
SamplerState LinearSampler : register(s0);

cbuffer ScreenGlitchBuffer : register(b10)
{
    float TearOffsetX;
    float TearOffsetY;
    float TearLine;
    float BandStrength;
    float RgbSplit;
    float Ghost;
    float Wash;
    float Seed;
};

static const float kBandCount = 36.0f;
static const float kGhostOffset = 0.012f;

float Hash(float value)
{
    return frac(sin(value * 12.9898f + Seed * 78.233f) * 43758.5453f);
}

// 縦は画面の上下でつなげ、錯開でできた隙間に反対側の絵を見せる。
float3 SampleColor(float2 uv)
{
    uv.y = frac(uv.y);
    return InputTexture.SampleLevel(LinearSampler, uv, 0.0f).rgb;
}

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    uint width, height;
    InputTexture.GetDimensions(width, height);
    float2 uv = position.xy / float2(width, height);

    // 上下の錯開：境の上と下を逆向きにずらす。
    const float side = (uv.y < TearLine) ? 1.0f : -0.5f;
    uv += float2(TearOffsetX, TearOffsetY) * side;

    // 選ばれた横帯だけを横へずらす。
    const float band = floor(uv.y * kBandCount);
    const float pick = Hash(band);
    if (pick < BandStrength * 0.35f)
    {
        uv.x += (Hash(band + 17.0f) - 0.5f) * 0.12f * BandStrength;
    }

    float3 color;
    color.r = SampleColor(uv + float2(RgbSplit, 0.0f)).r;
    color.g = SampleColor(uv).g;
    color.b = SampleColor(uv - float2(RgbSplit, 0.0f)).b;
    color = lerp(color, SampleColor(uv + float2(kGhostOffset, 0.0f)), Ghost * 0.5f);
    color = lerp(color, color * 0.8f + 0.18f, Wash);
    return float4(saturate(color), 1.0f);
}

/// @endcond
