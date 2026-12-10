#pragma once

#include <cstddef>
#include <string>
#include <SimpleMath.h>
#include "shader/BulletConstants.hlsli"

inline constexpr std::size_t kMaxBulletStyles = BULLET_MAX_STYLES;
static_assert(kMaxBulletStyles > 0);

// 弾の重ね方。Opaque は深度を書き、Additive と Alpha は不透明な物の後に深度を読むだけで描く。
enum class BulletBlendMode { Opaque, IsAdditive, Alpha };

/// 弾一種類の外見。色はリニア RGB。Bloom が有効なら、しきい値を超えた明るさが光のにじみになる。
/// 調整値は assets/settings/bullet_styles.json の defaults と各種類の差分に置く。
struct BulletStyleSettings
{
    std::string Name;
    /// 球モデルでは CoreColor を拡散色、RimColor を発光色に使う。
    bool IsSphereModel = false;
    BulletBlendMode BlendMode = BulletBlendMode::Opaque;
    // 鏡頭へ向く中心の色と、輪郭の発光色。
    DirectX::SimpleMath::Vector3 CoreColor{};
    DirectX::SimpleMath::Vector3 RimColor{};
    // Fresnel の次方。大きいほど輪郭の発光が細くなる。
    float RimPower = 1.0f;
    // Alpha と Additive のときの中心の不透明度（加算では明るさの割合）。輪郭は常に 1 へ近づく。
    float Opacity = 1.0f;
    // 内部を流れる模様の色。0 なら模様を描かない。
    DirectX::SimpleMath::Vector3 NoiseColor{};
    // 模様の細かさと流れる速さ（1/秒）。
    float NoiseScale = 1.0f;
    float NoiseSpeed = 0.0f;
    // 大きいほど模様の明るい部分が細く、暗い部分が広くなる。
    float NoiseContrast = 1.0f;
    // 擬似光源の高光。0 なら描かない。
    DirectX::SimpleMath::Vector3 HighlightColor{};
    float HighlightPower = 1.0f;
    // 擬似光源の方向。x は画面の右、y は上、z は鏡頭側。
    DirectX::SimpleMath::Vector3 HighlightDirection{0.0f, 0.0f, 1.0f};
    // 擬似光源の陰影を中心色と模様へ掛ける割合。0 で陰影なし、1 で裏側が真っ暗。
    float Shading = 0.0f;
    // キャラクターや地形に当たったときの粒子。assets/settings/particles.json のエフェクト名で、空なら出さない。
    std::string HitEffect;
};
