#pragma once

#include <SimpleMath.h>

/// オブジェクトの外輪郭の設定。距離と押し出し量はワールド単位。
/// 調整値は assets/settings/rendering.json の outline に置き、ここは外輪郭なしの中性値だけを持つ。
struct OutlineSettings
{
    bool IsEnabled = false;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 1.0f};
    float NearDistance = 0.0f;
    float FarDistance = 0.0f;
    float NearExpansion = 0.0f;
    float FarExpansion = 0.0f;

    bool operator==(const OutlineSettings& other) const
    {
        return IsEnabled == other.IsEnabled && Color == other.Color && NearDistance == other.NearDistance &&
            FarDistance == other.FarDistance && NearExpansion == other.NearExpansion &&
            FarExpansion == other.FarExpansion;
    }
};
