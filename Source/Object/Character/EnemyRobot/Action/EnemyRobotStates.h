#pragma once

#include <optional>
#include <string_view>
#include <utility>

/// 行動の状態と、表示するアニメーションを別々に管理する。Vulnerable は攻撃をジャストパリィされて崩れ、決まった秒数だけ動けない状態。
enum class EnemyRobotActionState { Idle, Walk, WalkBack, Run, Shoot, ElectricAttack, JumpKick, Damaged, Vulnerable, Dead };
enum class EnemyRobotAnimationState { Idle, Walk, WalkBack, Run, Shoot, ElectricDischarge, JumpKick, JumpKickLand, Damage, Death };

/// 演出が名前で動作を指すときに使う。名前は enemy_robot_animations.json の animations の鍵と同じ。
inline constexpr std::pair<std::string_view, EnemyRobotAnimationState> kEnemyRobotAnimationNames[] =
{
    {"Idle", EnemyRobotAnimationState::Idle}, {"Walk", EnemyRobotAnimationState::Walk},
    {"WalkBack", EnemyRobotAnimationState::WalkBack}, {"Run", EnemyRobotAnimationState::Run},
    {"Shoot", EnemyRobotAnimationState::Shoot}, {"ElectricDischarge", EnemyRobotAnimationState::ElectricDischarge},
    {"JumpKick", EnemyRobotAnimationState::JumpKick}, {"JumpKickLand", EnemyRobotAnimationState::JumpKickLand},
    {"Damage", EnemyRobotAnimationState::Damage}, {"Death", EnemyRobotAnimationState::Death},
};

inline std::optional<EnemyRobotAnimationState> FindEnemyRobotAnimationState(std::string_view name)
{
    for (const auto& [key, state] : kEnemyRobotAnimationNames)
    {
        if (key == name) return state;
    }
    return std::nullopt;
}
