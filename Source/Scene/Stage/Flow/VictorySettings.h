#pragma once

#include <string>
#include <SimpleMath.h>

struct VictoryCameraSettings
{
    DirectX::SimpleMath::Vector3 PositionOffset{};
    DirectX::SimpleMath::Vector3 LookAtOffset{};
    float DurationSeconds = 0.0f;
};

// 場面が開始する勝利演出。値は assets/settings/victory.json から読む。
struct VictorySettings
{
    std::string Sound;
    float BgmDucking = 1.0f;
    std::string Animation;
    float AnimationBlendSeconds = 0.0f;
    float AnimationSpeed = 1.0f;
    bool IsSkippable = false;
    VictoryCameraSettings Camera;
};
