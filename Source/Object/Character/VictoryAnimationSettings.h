#pragma once

#include <string>

/// 勝利演出で再生するアニメーションの名前、切り替えの秒数、再生速度。
struct VictoryAnimationSettings
{
    std::string Name;
    float BlendSeconds = 0.0f;
    float Speed = 1.0f;
};
