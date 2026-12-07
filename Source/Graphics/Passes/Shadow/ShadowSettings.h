#pragma once

enum class ShadowQuality { Performance, Standard, High };

/// 調整値は assets/settings/rendering.json に置く。既定値は影を無効にした安全な下限値。
struct ShadowSettings
{
    bool IsEnabled = false;
    ShadowQuality Quality = ShadowQuality::Performance;
    float DepthBias = 0.0f;
    float Strength = 0.0f;
    float NormalOffsetScale = 0.0f;
    // 表面法線と光源方向の内積が閾値未満なら遮蔽する。-1 で無効。
    float ForcedShadowNdotLThreshold = -1.0f;
    int PcfRadius = 0;
    float MaxDistance = 1.0f;
    float FirstSplitFraction = 0.001f;
    float SecondSplitFraction = 0.002f;
    float CascadeBlendFraction = 0.0f;
    float CasterMargin = 1.0f;

    bool operator==(const ShadowSettings&) const = default;
};
