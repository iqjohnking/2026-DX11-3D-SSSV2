#pragma once

#include <cstddef>
#include "Graphics/Material/ColorSpace.h"

/// 平行光源の環境色、光の色、光が進む方向。色はリニア値で渡し、Area 間の切り替えは場面側で行う。
struct DirectionalLightSettings
{
    DirectX::SimpleMath::Color Ambient{0.15f, 0.18f, 0.25f, 1.0f};
    DirectX::SimpleMath::Color Diffuse{1.0f, 0.92f, 0.86f, 1.0f};
    DirectX::SimpleMath::Vector4 Direction{0.4698463f, -0.5735764f, 0.6710101f, 0.0f};
    // xyz は月からの光の進行方向、w は夜の割合。太陽の投影には使わない。
    DirectX::SimpleMath::Vector4 MoonDirection{};
    // w は夜の砂地と建物に残す素材色の彩度。
    DirectX::SimpleMath::Vector4 MoonColor{};
    DirectX::SimpleMath::Vector4 NightShadow{};
};

/// 面の明暗を分ける閾値、縁の幅と影色を持つ。
struct ToonAreaSettings
{
    DirectX::SimpleMath::Color ShadowColor = ColorSpace::SrgbToLinear({0.55f, 0.58f, 0.75f, 1.0f});
    float ShadowThreshold = 0.45f;
    float ShadowSmoothness = 0.04f;
    float MinLight = 0.25f;
    float IsTwoToneEnabled = 0.0f;
};

/// 素材ごとに使う Toon の陰影設定をまとめる。
struct ToonSettings
{
    ToonAreaSettings BodyToon{};
    ToonAreaSettings FaceToon{ColorSpace::SrgbToLinear({0.55f, 0.58f, 0.75f, 1.0f}), 0.0f, 0.0f, 0.35f, 0.0f};
};

static_assert(sizeof(DirectionalLightSettings) == 96);
static_assert(offsetof(DirectionalLightSettings, Direction) == 32);
static_assert(offsetof(DirectionalLightSettings, MoonDirection) == 48);
static_assert(offsetof(DirectionalLightSettings, MoonColor) == 64);
static_assert(offsetof(DirectionalLightSettings, NightShadow) == 80);
static_assert(sizeof(ToonAreaSettings) == 32);
static_assert(offsetof(ToonAreaSettings, IsTwoToneEnabled) == 28);
static_assert(offsetof(ToonAreaSettings, ShadowThreshold) == 16);
static_assert(sizeof(ToonSettings) == 64);
static_assert(offsetof(ToonSettings, FaceToon) == 32);
