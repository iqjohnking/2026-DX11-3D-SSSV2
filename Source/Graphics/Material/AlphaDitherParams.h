#pragma once

#include <limits>

/// 距離フェードの入力範囲。設定ファイルの検証と編集画面の上下限で、同じ値を共用する。
namespace AlphaDitherLimits
{
    // 近距離フェードの開始距離の上限。
    inline constexpr float kMaxNearDistance = 100.0f;
    // 遠距離フェードの終了距離の上限。
    inline constexpr float kMaxFarDistance = 1000.0f;
}

// 近距離フェードの範囲が正しいか。終了は 0 以上、開始は終了以上、上限以下。
inline bool IsValidNearFade(float end, float start)
{
    return end >= 0.0f && start >= end && start <= AlphaDitherLimits::kMaxNearDistance;
}

// 遠距離フェードの範囲が正しいか。開始は 0 以上、終了は開始以上、上限以下。
inline bool IsValidFarFade(float start, float end)
{
    return start >= 0.0f && end >= start && end <= AlphaDitherLimits::kMaxFarDistance;
}

/// 近距離と遠距離のフェード設定。共通の調整値は assets/settings/rendering.json から読み、物体ごとに上書きできる。
struct AlphaDitherParams
{
    float NearFadeEnd = 0.0f;
    float NearFadeStart = 0.0f;
    float FarFadeStart = (std::numeric_limits<float>::max)();
    float FarFadeEnd = (std::numeric_limits<float>::max)();
    float DitherPatternSize = 1.0f;

    /// 近距離フェードを使わない。シェーダーの計算が常に 1（不透明）になる範囲を設定する。
    void DisableNearFade()
    {
        NearFadeEnd = -1.0f;
        NearFadeStart = 0.0f;
    }

    /// 開始と終了を float の最大値へ置き、通常の描画距離では遠距離フェードを無効にする。
    void DisableFarFade()
    {
        FarFadeStart = (std::numeric_limits<float>::max)();
        FarFadeEnd = FarFadeStart;
    }
};
