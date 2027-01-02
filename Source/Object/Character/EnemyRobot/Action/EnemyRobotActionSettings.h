#pragma once

#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"

/// 一動作の設定。近戦・遠距離ロボットの JSON がそれぞれ actionDefaults と各動作の差分を持つ。
struct EnemyRobotActionSettings
{
    float DetectionRange = 0.0f;
    float StopDistance = 0.0f;
    float MaxSpeed = 0.0f;
    float TurnSpeed = 0.0f; // ラジアン/秒。
};

/// 各動作の設定を値で保持する。値は EnemyRobotDataLoader がデータファイルから作る。
struct EnemyRobotActionSettingsSet
{
    EnemyRobotActionSettings Idle;
    EnemyRobotActionSettings Walk;
    EnemyRobotActionSettings WalkBack;
    EnemyRobotActionSettings Run;
    EnemyRobotActionSettings Shoot;
    EnemyRobotActionSettings Damaged;
    EnemyRobotActionSettings Dead;

    const EnemyRobotActionSettings* Find(EnemyRobotActionState state) const
    {
        switch (state)
        {
        case EnemyRobotActionState::Idle: return &Idle;
        case EnemyRobotActionState::Walk: return &Walk;
        case EnemyRobotActionState::WalkBack: return &WalkBack;
        case EnemyRobotActionState::Run: return &Run;
        case EnemyRobotActionState::Shoot: return &Shoot;
        // 専用の設定を使う。
        case EnemyRobotActionState::ElectricAttack:
        case EnemyRobotActionState::JumpKick:
        case EnemyRobotActionState::Vulnerable: return nullptr;
        case EnemyRobotActionState::Damaged: return &Damaged;
        case EnemyRobotActionState::Dead: return &Dead;
        default: return nullptr;
        }
    }
};
