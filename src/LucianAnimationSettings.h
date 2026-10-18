#pragma once

#include <cstddef>
#include <string>
#include <vector>
#include "AnimationPlaybackEvent.h"

enum class LucianAnimationState : std::size_t
{
    Idle, CombatIdle, Walk, Jog, Run, RunTurn180, DashForward, DashBackward,
    AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC, JumpStart, AirIdle, Land,
    Count,
};

// 表示と素材の時刻だけを設定する。開始条件・移動・連段は動作側に置く。
struct LucianAnimationSettings
{
    LucianAnimationSettings();

    std::string AnimationFile;
    bool Loop;
    float PlaybackSpeed;
    float BlendSeconds;
    bool FootIKEnabled;
    // 共通 IK 設定に対する下限。0 は範囲を広げない。
    float FootIKSearchDown;
    float FootIKContactRange;
    float ModelYawOffsetDegrees;
    std::vector<AnimationEventMarker> Events;
};

struct LucianAnimations
{
    LucianAnimations();

    LucianAnimationSettings Idle;
    LucianAnimationSettings CombatIdle;
    LucianAnimationSettings Walk;
    LucianAnimationSettings Jog;
    LucianAnimationSettings Run;
    LucianAnimationSettings RunTurn180;
    LucianAnimationSettings DashForward;
    LucianAnimationSettings DashBackward;
    LucianAnimationSettings AttackA;
    LucianAnimationSettings AttackARecovery;
    LucianAnimationSettings AttackB;
    LucianAnimationSettings AttackBRecovery;
    LucianAnimationSettings AttackC;
    LucianAnimationSettings JumpStart;
    LucianAnimationSettings AirIdle;
    LucianAnimationSettings Land;

    const LucianAnimationSettings* Find(LucianAnimationState state) const
    {
        switch (state)
        {
        case LucianAnimationState::Idle: return &Idle;
        case LucianAnimationState::CombatIdle: return &CombatIdle;
        case LucianAnimationState::Walk: return &Walk;
        case LucianAnimationState::Jog: return &Jog;
        case LucianAnimationState::Run: return &Run;
        case LucianAnimationState::RunTurn180: return &RunTurn180;
        case LucianAnimationState::DashForward: return &DashForward;
        case LucianAnimationState::DashBackward: return &DashBackward;
        case LucianAnimationState::AttackA: return &AttackA;
        case LucianAnimationState::AttackARecovery: return &AttackARecovery;
        case LucianAnimationState::AttackB: return &AttackB;
        case LucianAnimationState::AttackBRecovery: return &AttackBRecovery;
        case LucianAnimationState::AttackC: return &AttackC;
        case LucianAnimationState::JumpStart: return &JumpStart;
        case LucianAnimationState::AirIdle: return &AirIdle;
        case LucianAnimationState::Land: return &Land;
        default: return nullptr;
        }
    }
};
