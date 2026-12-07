/// @file
/// @brief リニア SDR の RGB を表示用の sRGB へ変換する。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D InputTexture : register(t0);

float3 LinearToSrgb(float3 color)
{
    color = saturate(color);
    const float3 lower = color * 12.92f;
    const float3 higher = 1.055f * pow(color, 1.0f / 2.4f) - 0.055f;
    return lerp(lower, higher, step(0.0031308f, color));
}

float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    return float4(LinearToSrgb(InputTexture.Load(int3(position.xy, 0)).rgb), 1.0f);
}

/// @endcond
