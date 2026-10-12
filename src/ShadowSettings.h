#pragma once

enum class ShadowQuality { Performance, Standard, High };

// V1 の保存済み調整値。初期化とリセットで同じ値を使用する。
struct ShadowSettings
{
    bool Enabled = true;
    ShadowQuality Quality = ShadowQuality::High;
    float DepthBias = 0.0f;
    float Strength = 0.82f;
    float NormalOffsetScale = 2.0f;
    // 表面法線と光源方向の内積が閾値未満なら遮蔽する。-1 で無効。
    float ForcedShadowNdotLThreshold = 0.01f;
    int PcfRadius = 1;
    float MaxDistance = 160.0f;
    float FirstSplitFraction = 0.05f;
    float SecondSplitFraction = 0.15625f;
    float CascadeBlendFraction = 0.10f;
    float CasterMargin = 60.0f;
    bool operator==(const ShadowSettings&) const = default;
};
