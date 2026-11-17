#pragma once

#include <algorithm>
#include <cmath>
#include <SimpleMath.h>

// V1 と同じく、設定・画像の sRGB 色をライティング用のリニア値へ変換する。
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
