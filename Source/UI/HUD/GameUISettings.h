#pragma once

#include <string>
#include <SimpleMath.h>

struct LockOnUISettings
{
    std::string Texture;
    float StartSize = 0.0f;
    float LockedSize = 0.0f;
    float RotationDegrees = 0.0f;
    float AnimationSeconds = 0.0f;
    DirectX::SimpleMath::Color StartColor{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color LockedColor{0.0f, 0.0f, 0.0f, 0.0f};
};

struct MeleeWarningUISettings
{
    float StartLength = 0.0f;
    float ThinThickness = 0.0f;
    float PeakThickness = 0.0f;
    float OutwardOffset = 0.0f;
    float Opacity = 1.0f;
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

struct VictoryUISettings
{
    std::string Text;
    std::string ConfirmText;
    float FontSize = 0.0f;
    float TopRatio = 0.0f;
    float ConfirmFontSize = 0.0f;
    float ConfirmTopRatio = 0.0f;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 0.0f};
};

struct GameOverUISettings
{
    std::string Text;
    std::string RetryText;
    std::string TitleText;
    float FontSize = 0.0f;
    float TopRatio = 0.0f;
    float ItemFontSize = 0.0f;
    float ItemTopRatio = 0.0f;
    float ItemSpacingRatio = 0.0f;
    DirectX::SimpleMath::Color Color{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color ItemColor{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color SelectedItemColor{0.0f, 0.0f, 0.0f, 0.0f};
};

struct JustEvadeUISettings
{
    float FontSize = 0.0f;
    float TopRatio = 0.0f;
};

// 共通の基準解像度と、各 HUD の外観。調整値の正本は JSON とする。
struct GameUISettings
{
    float ReferenceWidth = 0.0f;
    float ReferenceHeight = 0.0f;
    LockOnUISettings LockOn;
    MeleeWarningUISettings MeleeWarning;
    HealthUISettings Health;
    VictoryUISettings Victory;
    GameOverUISettings GameOver;
    JustEvadeUISettings JustEvade;
};
