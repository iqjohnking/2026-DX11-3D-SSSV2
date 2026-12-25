#pragma once

#include "Graphics/Material/AlphaDitherParams.h"

/// Lucian の描画効果。調整値は assets/settings/rendering.json に置き、ここは中性値だけを持つ。
struct LucianRenderingSettings
{
    bool IsFaceSDFEnabled = false;
    // 顔 SDF に他の物体の投影を重ねる。頭部から光源方向へ FaceShadowSampleOffset だけずらした一点で調べる。
    bool IsFaceCastShadowEnabled = false;
    float FaceShadowSampleOffset = 0.0f;
    // あごの輪郭線の幅の倍率。目と口の周りには外輪郭を描かない。顔 SDF を使う時だけ有効。
    float FaceOutlineScale = 1.0f;
    AlphaDitherParams AlphaDither{};
    // 剣と無人機は主役の付属物なので、独自の設定は持たず AlphaDither と主役のカメラ設定をそのまま使う。
};
