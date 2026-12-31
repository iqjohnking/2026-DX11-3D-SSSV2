#pragma once

#include <string>
#include <vector>
#include "Graphics/Animation/AnimationPlaybackEvent.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"

// 素材と表示の定義。利用前に AnimationFile が必須。
// 調整値は assets/settings/enemy_robot_animations.json の defaults と各状態の差分に置く。
struct EnemyRobotAnimationDefinition
{
    std::string AnimationFile;
    bool IsLooping = false;
    float PlaybackSpeed = 1.0f;
    float BlendSeconds = 0.0f;
    std::vector<AnimationEventMarker> Events;
};

/// 各動作の素材・表示定義を値で保持する。イベント位置はクリップ内の 0～1。
/// 射撃中に Shoot を受け取ると弾の発射処理を呼ぶ。ShootEnd と DamageEnd は各動作の終了に使う。
/// 跳び蹴りは Takeoff で踏み切り、KickStart から KickEnd まで足先の判定を開く。
/// DeathRemove は死亡時の削除を予約する。
struct EnemyRobotAnimationDefinitionSet
{
    static constexpr const char* kDirectory = "assets/model/samgrady_mech_low_poly/converted/";

    EnemyRobotAnimationDefinition Idle;
    EnemyRobotAnimationDefinition Walk;
    EnemyRobotAnimationDefinition WalkBack;
    EnemyRobotAnimationDefinition Run;
    EnemyRobotAnimationDefinition Shoot;
    EnemyRobotAnimationDefinition ElectricDischarge;
    EnemyRobotAnimationDefinition JumpKick;
    EnemyRobotAnimationDefinition JumpKickLand;
    EnemyRobotAnimationDefinition Damage;
    EnemyRobotAnimationDefinition Death;

    /// 定義のない状態は nullptr。Idle へ暗黙に置き換えない。
    const EnemyRobotAnimationDefinition* Find(EnemyRobotAnimationState state) const
    {
        switch (state)
        {
        case EnemyRobotAnimationState::Idle: return &Idle;
        case EnemyRobotAnimationState::Walk: return &Walk;
        case EnemyRobotAnimationState::WalkBack: return &WalkBack;
        case EnemyRobotAnimationState::Run: return &Run;
        case EnemyRobotAnimationState::Shoot: return &Shoot;
        case EnemyRobotAnimationState::ElectricDischarge: return &ElectricDischarge;
        case EnemyRobotAnimationState::JumpKick: return &JumpKick;
        case EnemyRobotAnimationState::JumpKickLand: return &JumpKickLand;
        case EnemyRobotAnimationState::Damage: return &Damage;
        case EnemyRobotAnimationState::Death: return &Death;
        default: return nullptr;
        }
    }
};
