#pragma once

#include <cstddef>
#include <limits>
#include "ColorSpace.h"

// V1 assets/stage/test3d.json の調整値。光源は既存のリニア値をそのまま渡す。
struct DirectionalLightSettings
{
    DirectX::SimpleMath::Color Ambient{0.15f, 0.18f, 0.25f, 1.0f};
    DirectX::SimpleMath::Color Diffuse{1.0f, 0.92f, 0.86f, 1.0f};
    DirectX::SimpleMath::Vector4 Direction{0.4698463f, -0.5735764f, 0.6710101f, 0.0f};
};

struct ToonAreaSettings
{
    DirectX::SimpleMath::Color ShadowColor = ColorSpace::SrgbToLinear({0.55f, 0.58f, 0.75f, 1.0f});
    float ShadowThreshold = 0.45f;
    float ShadowSmoothness = 0.04f;
    float MinLight = 0.25f;
    float Padding = 0.0f;
};

struct ToonSettings
{
    ToonAreaSettings BodyToon{};
    ToonAreaSettings FaceToon{ColorSpace::SrgbToLinear({0.55f, 0.58f, 0.75f, 1.0f}), 0.0f, 0.0f, 0.35f, 0.0f};
    float MaskThreshold = 0.0f;
    float MaskSmoothness = 0.02f;
    float UseAreaMask = 0.0f;
    float ShowAreaMask = 0.0f;
};

// 近距離・遠距離の距離フェード。既定値はフェードなし。調整値は assets/settings/rendering.json に置く。
struct AlphaDitherParams
{
    float NearFadeEnd = 0.0f;
    float NearFadeStart = 0.0f;
    float FarFadeStart = (std::numeric_limits<float>::max)();
    float FarFadeEnd = (std::numeric_limits<float>::max)();
    float DitherPatternSize = 1.0f;
};

static_assert(sizeof(DirectionalLightSettings) == 48);
static_assert(offsetof(DirectionalLightSettings, Direction) == 32);
static_assert(sizeof(ToonAreaSettings) == 32);
static_assert(offsetof(ToonAreaSettings, ShadowThreshold) == 16);
static_assert(sizeof(ToonSettings) == 80);
static_assert(offsetof(ToonSettings, FaceToon) == 32);
static_assert(offsetof(ToonSettings, MaskThreshold) == 64);
