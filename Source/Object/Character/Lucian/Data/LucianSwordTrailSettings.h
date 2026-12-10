#pragma once

#include <array>
#include <string>
#include <SimpleMath.h>
#include "Collision/AttackSettings.h"

/// 軌跡の重ね方。Refraction は背景をずらして半透明で重ねる。
enum class LucianSwordTrailBlend { Alpha, Additive, Refraction };

/// 軌跡一種類の外見と記録の細かさ。時間は秒、距離はワールド単位。
/// 調整値は assets/settings/sword_trails.json の defaults と各強度の差分に置く。
struct LucianSwordTrailSettings
{
    std::string TexturePath;
    LucianSwordTrailBlend Blend = LucianSwordTrailBlend::Alpha;
    // 色は sRGB の RGBA。Refraction では A だけを使う。
    DirectX::SimpleMath::Color StartColor{};
    DirectX::SimpleMath::Color EndColor{};
    // リニアへ変換した RGB に掛ける。1 を超える値は Bloom で光る。
    float Intensity = 0.0f;
    /// 屈折による背景色の参照位置のずれ。単位は描画画像のピクセル。
    float DistortionPixels = 0.0f;
    /// 屈折で参照した HDR 色の明るさの増加率。
    float BrightnessGain = 0.0f;
    float LifetimeSeconds = 0.0f;
    // 剣身のどこから軌跡を引くか。0 は柄頭側の端、1 は切っ先。
    float BladeStartRatio = 0.0f;
    // 隣り合う記録点の間に補う区間の数。
    int Subdivisions = 0;
    // 補間前に保持する記録点の上限。超えたら古い点から捨てる。
    int MaxPoints = 0;
    // 前回の切っ先からこの距離を超えて離れたら、軌跡を別の一本として始める。
    float BreakDistance = 0.0f;
};

/// 攻撃強度（Light／Medium／Heavy）ごとの軌跡。強度 None には軌跡がない。
struct LucianSwordTrailStyleSet
{
    static constexpr std::size_t kStyleCount = 3;
    std::array<LucianSwordTrailSettings, kStyleCount> Styles{};

    /// None には nullptr を返す。
    const LucianSwordTrailSettings* Find(HitStrength strength) const
    {
        const std::size_t index = static_cast<std::size_t>(strength);
        if (index >= 1 && index <= kStyleCount)
        {
            return &Styles[index - 1];
        }
        return nullptr;
    }
};
