#pragma once

#include <algorithm>
#include <cmath>
#include <SimpleMath.h>

/// 自製コードで共用する小さな数値判定と補助計算。特定の機能に属する計算はここに置かない。
namespace MathUtil
{
    /// 有限で 0 以上。
    inline bool IsNonNegative(float value) { return std::isfinite(value) && value >= 0.0f; }
    /// 有限で 0～1。
    inline bool IsInUnitRange(float value) { return std::isfinite(value) && value >= 0.0f && value <= 1.0f; }
    inline float Clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

    /// 全成分に NaN や無限大が含まれていないか。
    inline bool IsFinite(const DirectX::SimpleMath::Vector2& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y);
    }
    /// 全成分が有限なら true。
    inline bool IsFinite(const DirectX::SimpleMath::Vector3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }
    /// 全成分が有限なら true。
    inline bool IsFinite(const DirectX::SimpleMath::Vector4& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z) && std::isfinite(value.w);
    }
    /// 行列の全 16 要素が有限なら true。
    inline bool IsFinite(const DirectX::SimpleMath::Matrix& value)
    {
        for (int row = 0; row < 4; ++row)
        {
            for (int column = 0; column < 4; ++column)
            {
                if (!std::isfinite(value.m[row][column])) return false;
            }
        }
        return true;
    }
}
