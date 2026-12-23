#pragma once

#include <optional>
#include <SimpleMath.h>

/// 不透明物を背景色になじませる距離霧。
struct DistanceFogSettings
{
    float Start = 0.0f;
    float End = 1.0f;
    float Strength = 0.0f;
    bool operator==(const DistanceFogSettings&) const = default;
};

/// 地形や建物の前を流れる砂の模様。向きと速さはステージの風で決まる。
struct DustNoiseSettings
{
    DirectX::SimpleMath::Vector3 Color{};
    float Strength = 0.0f;
    float StartDistance = 0.0f;
    float Scale = 1.0f;
    float Stretch = 1.0f;
    bool operator==(const DustNoiseSettings&) const = default;
};

/// 地表から指数的に薄くなる霧。
struct HeightFogSettings
{
    DirectX::SimpleMath::Vector3 Color{};
    float Density = 0.0f;
    float HeightFalloff = 0.0f;
    float StartDistance = 0.0f;
    float MaxOpacity = 0.0f;
    float SkyDistance = 1.0f;
    bool operator==(const HeightFogSettings&) const = default;
};

/// Area では未指定の項目だけステージから引き継ぐ。
struct FogSettings
{
    std::optional<DistanceFogSettings> Distance;
    std::optional<HeightFogSettings> HeightFog;
    std::optional<DustNoiseSettings> DustNoise;
    bool operator==(const FogSettings&) const = default;
};

/// 描画時の値。風の位相は設定ファイルに保存しない。
struct FogData
{
    static constexpr float kNoisePeriod = 64.0f;
    DistanceFogSettings Distance;
    DirectX::SimpleMath::Vector3 BackgroundColor{};
    HeightFogSettings HeightFog;
    DustNoiseSettings DustNoise;
    DirectX::SimpleMath::Vector2 WindDirection{};
    float NoisePhase = 0.0f;
};
