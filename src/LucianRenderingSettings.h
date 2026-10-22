#pragma once

#include "SceneLightingSettings.h"

// Lucian の描画効果。調整値は assets/settings/rendering.json に置き、ここは中性値だけを持つ。
struct LucianRenderingSettings
{
    bool FaceSDFEnabled = false;
    AlphaDitherParams AlphaDither{};
};
