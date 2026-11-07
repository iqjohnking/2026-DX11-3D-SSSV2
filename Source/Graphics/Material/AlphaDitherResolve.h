#pragma once

#include "Camera/CameraInteractionSettings.h"
#include "Graphics/Material/AlphaDitherParams.h"

// 共通値を元に、物体ごとのカメラ設定（有効状態と距離の上書き）を反映した距離フェードを返す。
// 設定の持ち主は Camera、換算して使うのは描画側なので、換算はこちらに置く。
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
