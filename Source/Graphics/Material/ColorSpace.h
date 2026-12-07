#pragma once

#include <algorithm>
#include <cmath>
#include <SimpleMath.h>

/// sRGB の色値を描画用のリニア値に変換する。RGB を 0～1 に収めて変換し、アルファはそのまま返す。
namespace ColorSpace
{
    inline float SrgbToLinear(float value)
    {
        value = std::clamp(value, 0.0f, 1.0f);
        if (value <= 0.04045f)
        {
            return value / 12.92f;
        }
        return std::pow((value + 0.055f) / 1.055f, 2.4f);
    }

    inline DirectX::SimpleMath::Color SrgbToLinear(const DirectX::SimpleMath::Color& color)
    {
        return {SrgbToLinear(color.x), SrgbToLinear(color.y), SrgbToLinear(color.z), color.w};
    }
}
