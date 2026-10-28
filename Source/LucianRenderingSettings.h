#pragma once

#include "AlphaDitherParams.h"

// Lucian の描画効果。調整値は assets/settings/rendering.json に置き、ここは中性値だけを持つ。
struct LucianRenderingSettings
{
    bool IsFaceSDFEnabled = false;
    AlphaDitherParams AlphaDither{};
};
