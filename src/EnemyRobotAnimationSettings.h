#pragma once

#include <string>
#include <vector>
#include "AnimationPlaybackEvent.h"
#include "EnemyRobotStates.h"

struct EnemyRobotAnimationSettings
{
    EnemyRobotAnimationSettings();

    std::string AnimationFile;
    bool Loop;
    float PlaybackSpeed;
    float BlendSeconds;
    std::vector<AnimationEventMarker> Events;
};

// 初期化前に調整する。イベント位置はクリップ内の 0～1、混合終了とは独立する。
struct EnemyRobotAnimations
{
    EnemyRobotAnimations();

    EnemyRobotAnimationSettings Idle;
    EnemyRobotAnimationSettings Walk;
    EnemyRobotAnimationSettings WalkBack;
    EnemyRobotAnimationSettings Run;
    EnemyRobotAnimationSettings Shoot;
    EnemyRobotAnimationSettings Damage;
    EnemyRobotAnimationSettings Death;

    const EnemyRobotAnimationSettings& Find(EnemyRobotAnimationState state) const
    {
        switch (state)
        {
        case EnemyRobotAnimationState::Walk: return Walk;
        case EnemyRobotAnimationState::WalkBack: return WalkBack;
        case EnemyRobotAnimationState::Run: return Run;
        case EnemyRobotAnimationState::Shoot: return Shoot;
        case EnemyRobotAnimationState::Damage: return Damage;
        case EnemyRobotAnimationState::Death: return Death;
        default: return Idle;
        }
    }
};
