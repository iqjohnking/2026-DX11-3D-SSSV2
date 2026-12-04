#pragma once

#include <string>
#include <SimpleMath.h>

// 地形の重ね貼り・遠景・坂の陰・色むらの値。ステージ配置（JSON）から読み込まれ、地形が描画に使う。
struct TerrainBlendSettings
{
    std::string Texture;
    float MaskScale = 0.0f;
    float MaskLow = 0.0f;
    float MaskHigh = 1.0f;
    float Opacity = 1.0f;
    float DistanceStart = 0.0f;
    float DistanceEnd = 0.0f;
    float FarUvScale = 1.0f;
    float SlopeShadeLow = 0.0f;
    float SlopeShadeHigh = 1.0f;
    float SlopeShadeStrength = 0.0f;
    // 背光坡の暗くなる分に掛ける色（リニアの倍率）。1,1,1 は従来どおり灰色に暗くなる。
    DirectX::SimpleMath::Vector3 SlopeShadeTint{1.0f, 1.0f, 1.0f};
    // 色むら：高さと大きな雑音で、低い所ほど LowTint、高い所ほど HighTint を地面の色に掛ける。Strength 0 は無効。
    float VariationScale = 0.0f;
    float VariationStrength = 0.0f;
    float VariationHeightLow = 0.0f;
    float VariationHeightHigh = 1.0f;
    DirectX::SimpleMath::Vector3 VariationLowTint{1.0f, 1.0f, 1.0f};
    DirectX::SimpleMath::Vector3 VariationHighTint{1.0f, 1.0f, 1.0f};
    bool operator==(const TerrainBlendSettings&) const = default;
};

// 上の各効果を有効にするかどうか。場面の表示設定から地形に必要な分だけを渡す。
struct TerrainEffectToggles
{
    bool IsTextureBlendEnabled = true;
    bool IsDistanceDetailEnabled = true;
    bool IsSlopeShadeEnabled = true;
    bool IsColorVariationEnabled = true;
    bool operator==(const TerrainEffectToggles&) const = default;
};
