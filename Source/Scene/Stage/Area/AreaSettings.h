#pragma once

#include <optional>
#include <vector>
#include <SimpleMath.h>
#include "Graphics/Passes/PostProcess/FogSettings.h"
#include "Graphics/Settings/LightingSettings.h"
#include "Object/Character/AreaMovementSettings.h"

// ステージの Area が切り替える移動・光源設定。移動の型は Object/Character/AreaMovementSettings.h、カメラプロファイルは AreaCameraSettings.h に置く。

// ===== 光源 =====
struct DayNightSettings
{
    float StartDegrees = 0.0f;
    float NightDegrees = 0.0f;
};

struct MoonlightSettings
{
    float MoonYawDegrees = 0.0f;
    float MoonPitchDegrees = 0.0f;
    float MoonIntensity = 0.0f;
    DirectX::SimpleMath::Vector3 MoonColor{};
    DirectX::SimpleMath::Vector3 NightShadow{};
    DirectX::SimpleMath::Vector3 NightAmbient{};
};

struct AreaLightingSettings
{
    DirectionalLightSettings Directional{};
    ToonSettings Toon{};
    MoonlightSettings Moonlight{};
};

/// 天候と風はステージ側で決め、ここでは空や霧の見た目を指定する。
struct AreaEnvironmentSettings
{
    std::optional<DirectX::SimpleMath::Color> BackgroundColor;
    bool IsSkyboxEnabled = true;
    bool IsDistanceFogEnabled = true;
    bool IsHeightFogEnabled = true;
    bool IsDustNoiseEnabled = true;
    FogSettings Fog;
    float NightSurfaceSaturation = 0.0f;
    DirectX::SimpleMath::Vector3 NightSky{};
    float NightSkyBrightness = 0.0f;
    DirectX::SimpleMath::Vector3 NightFog{};
    DirectX::SimpleMath::Vector3 NightHeightFog{};
    DirectX::SimpleMath::Vector3 NightDust{};
    DirectX::SimpleMath::Vector3 NightSandTint{};
    bool operator==(const AreaEnvironmentSettings&) const = default;
};
