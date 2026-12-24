#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
#include "Collision/AttackSettings.h"

/// 軌跡一種類の外見と記録の細かさ。軌跡は背後の画像をずらして明るくし、半透明で重ねる。自身の色は持たない。
/// 時間は秒、距離はワールド単位。
/// 調整値は assets/settings/sword_trails.json の defaults と styles の差分に置く。
struct LucianSwordTrailSettings
{
    // styles の鍵名。
    std::string Name;
    std::string TexturePath;
    // 記録した直後の不透明度。寿命の終わりに 0 になる。
    float Opacity = 0.0f;
    /// 屈折による背景色の参照位置のずれ。単位は描画画像のピクセル。
    float DistortionPixels = 0.0f;
    /// 屈折で参照した HDR 色の明るさの増加率。
    float BrightnessGain = 0.0f;
    /// 背景の明るさに関係なく足す、白い光の強さ。リニア HDR の値。
    float AddedLight = 0.0f;
    // 振り始めから、軌跡を引き始めるまでの時間。0 は最初から引く。
    float StartDelaySeconds = 0.0f;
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

/// 名前で引く軌跡の一覧。強度ごとの既定の三つが先に並び、JSON で足した軌跡が続く。
struct LucianSwordTrailStyleSet
{
    /// Actionが軌跡を指定しないときに使う、攻撃強度ごとの名前。
    static constexpr std::array<const char*, 3> kStrengthNames = {"Light", "Medium", "Heavy"};
    std::vector<LucianSwordTrailSettings> Styles;

    /// 強度 None には軌跡がないため、空の名前を返す。
    static const char* GetStrengthName(HitStrength strength)
    {
        const std::size_t index = static_cast<std::size_t>(strength);
        if (index >= 1 && index <= kStrengthNames.size())
        {
            return kStrengthNames[index - 1];
        }
        return "";
    }

    /// 名前がなければ nullptr を返す。
    const LucianSwordTrailSettings* Find(std::string_view name) const
    {
        const std::vector<LucianSwordTrailSettings>::const_iterator found = std::find_if(Styles.begin(), Styles.end(),
            [name](const LucianSwordTrailSettings& style) { return style.Name == name; });
        return (found == Styles.end()) ? nullptr : &*found;
    }
};
