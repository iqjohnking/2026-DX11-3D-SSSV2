#pragma once

#include <string>
#include "Camera/VictoryCameraSettings.h"
#include "Object/Character/VictoryAnimationSettings.h"

/// 場面が開始する勝利演出。値は assets/settings/victory.json から読む。
struct VictorySettings
{
    std::string Sound;
    float BgmDucking = 1.0f;
    VictoryAnimationSettings Animation;
    bool IsSkippable = false;
    VictoryCameraSettings Camera;
};
