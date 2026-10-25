#pragma once

#include <SimpleMath.h>

struct LockOnUISettings
{
    float Size = 0.0f;
    float Thickness = 0.0f;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 0.0f};
};

struct HealthUISettings
{
    float Left = 0.0f;
    float Top = 0.0f;
    float FontSize = 0.0f;
    float ShadowOffset = 0.0f;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color ShadowColor{0.0f, 0.0f, 0.0f, 0.0f};
};

// 共通の基準解像度と、各 HUD の外観。調整値の正本は JSON とする。
struct GameUISettings
{
    float ReferenceWidth = 0.0f;
    float ReferenceHeight = 0.0f;
    LockOnUISettings LockOn;
    HealthUISettings Health;
};
