#pragma once

#include <string>
#include <vector>
#include <SimpleMath.h>
#include "Graphics/Material/OutlineSettings.h"
#include "Object/Character/Lucian/Action/LucianActionSettings.h"

// 調整値は title_showcase_settings.json に置く。
struct TitleShowcaseSettings
{
    std::string StagePath;
    std::string OverlayTexture;
    float OverlayArtworkHeightRatio = 1.0f;
    std::string BackgroundMusic;
    float OpeningFadeInSeconds = 0.0f;
    float TimeScale = 1.0f;
    float FadeInSeconds = 0.0f;
    float FadeOutSeconds = 0.0f;
    float MinShowSeconds = 0.0f;
    float MaxShowSeconds = 0.0f;
    float HoldSeconds = 0.0f;
    float CameraDistance = 0.0f;
    float PitchDegrees = 0.0f;
    float FieldOfViewDegrees = 0.0f;
    float OrbitDegreesPerSecond = 0.0f;
    DirectX::SimpleMath::Vector3 TargetOffset{};
    DirectX::SimpleMath::Vector3 LightDirection{};
    float LightRotationDegreesPerSecond = 0.0f;
    int InitialPaletteIndex = 0;
    struct Palette
    {
        std::string Name;
        DirectX::SimpleMath::Color LightColor{};
        DirectX::SimpleMath::Color ShadowColor{};
        DirectX::SimpleMath::Color OutlineColor{};
    };
    std::vector<Palette> Palettes;
    float ShadowThreshold = 0.0f;
    OutlineSettings Outline;
    struct Performance
    {
        DirectX::SimpleMath::Vector3 Direction{};
        std::vector<LucianActionState> Actions;
    };
    std::vector<Performance> Performances;
};
