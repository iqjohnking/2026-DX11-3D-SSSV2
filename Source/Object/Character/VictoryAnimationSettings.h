#pragma once

#include <string>

// 勝利演出で主役が再生する決めポーズ。
struct VictoryAnimationSettings
{
    std::string Name;
    float BlendSeconds = 0.0f;
    float Speed = 1.0f;
};
