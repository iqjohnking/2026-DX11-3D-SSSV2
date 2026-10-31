#pragma once

#include <limits>

// 近距離・遠距離の距離フェード。既定値はフェードなし。調整値は assets/settings/rendering.json に置く。
struct AlphaDitherParams
{
    float NearFadeEnd = 0.0f;
    float NearFadeStart = 0.0f;
    float FarFadeStart = (std::numeric_limits<float>::max)();
    float FarFadeEnd = (std::numeric_limits<float>::max)();
    float DitherPatternSize = 1.0f;
};
