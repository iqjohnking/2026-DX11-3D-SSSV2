#pragma once

#include <SimpleMath.h>

// 各物件が持つ外輪郭の設定。距離と押し出し量はワールド単位。
struct OutlineSettings
{
    bool Enabled = false;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 1.0f};
    float NearDistance = 2.0f;
    float FarDistance = 20.0f;
    float NearExpansion = 0.01f;
    float FarExpansion = 0.005f;
};
