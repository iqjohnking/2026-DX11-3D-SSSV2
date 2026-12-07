/// @file
/// @brief カメラ設定と描画の共通値から、物体の距離ディザ設定を求める。

#pragma once

#include "Camera/CameraInteractionSettings.h"
#include "Graphics/Material/AlphaDitherParams.h"

/// 共通値を元に、物体ごとのカメラ設定（有効状態と距離の上書き）を反映した距離フェードを返す。
/// 無効な距離フェードは、描画に使う値へ変換するときに取り除く。
inline AlphaDitherParams ResolveCameraDitherParams(const CameraInteractionSettings& settings, const AlphaDitherParams& defaults)
{
    AlphaDitherParams params = defaults;
    if (settings.IsNearFadeEnabled)
    {
        params.NearFadeEnd = settings.NearFadeEnd.value_or(params.NearFadeEnd);
        params.NearFadeStart = settings.NearFadeStart.value_or(params.NearFadeStart);
    }
    else
    {
        params.DisableNearFade();
    }
    if (settings.IsFarFadeEnabled)
    {
        params.FarFadeStart = settings.FarFadeStart.value_or(params.FarFadeStart);
        params.FarFadeEnd = settings.FarFadeEnd.value_or(params.FarFadeEnd);
    }
    else
    {
        params.DisableFarFade();
    }
    return params;
}
