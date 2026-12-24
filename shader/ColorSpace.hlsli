/// @file
/// @brief リニアの色を、UNORM の画面へ書くための sRGB へ変換する。

/// @cond HLSL_IMPLEMENTATION
#ifndef COLOR_SPACE_INCLUDED
#define COLOR_SPACE_INCLUDED

// 0〜1 に収めてから変換する。
float3 LinearToSrgb(float3 color)
{
    color = saturate(color);
    const float3 lower = color * 12.92f;
    const float3 higher = 1.055f * pow(color, 1.0f / 2.4f) - 0.055f;
    return lerp(lower, higher, step(0.0031308f, color));
}

#endif
/// @endcond
