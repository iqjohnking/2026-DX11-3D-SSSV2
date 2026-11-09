#pragma once

#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"

// 一動作の完全な設定。調整値は assets/settings/enemy_robot.json の actionDefaults と各動作の差分に置く。
struct EnemyRobotActionSettings
{
    float DetectionRange = 0.0f;
    float StopDistance = 0.0f;
    float MaxSpeed = 0.0f;
    float TurnSpeed = 0.0f; // ラジアン/秒。
};

// 各動作の設定を値で保持する。値は EnemyRobotDataLoader がデータファイルから作る。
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
        case EnemyRobotActionState::ElectricAttack: return nullptr; // 専用の設定を使う。
        case EnemyRobotActionState::Damaged: return &Damaged;
        case EnemyRobotActionState::Dead: return &Dead;
        default: return nullptr;
        }
    }
};
