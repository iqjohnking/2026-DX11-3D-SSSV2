#pragma once

#include "Graphics/Material/AlphaDitherParams.h"
#include "Camera/CameraInteractionSettings.h"

// Lucian の描画効果。調整値は assets/settings/rendering.json に置き、ここは中性値だけを持つ。
struct LucianRenderingSettings
{
    bool IsFaceSDFEnabled = false;
    // 顔 SDF に他の物体の投影を重ねる。頭部から光源方向へ FaceShadowSampleOffset だけずらした一点で調べる。
    bool IsFaceCastShadowEnabled = false;
    float FaceShadowSampleOffset = 0.0f;
    AlphaDitherParams AlphaDither{};
    // 剣と無人機は主役の付属物なので、独自の設定は持たず AlphaDither と主役のカメラ設定をそのまま使う。
    // 無人機が撃つ子弾は別の物体なので、カメラ設定を別に持つ。
    CameraInteractionSettings DroneProjectileCameraInteraction{false, false, false, false};
};
