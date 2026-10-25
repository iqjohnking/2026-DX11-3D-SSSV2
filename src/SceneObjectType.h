#pragma once

#include <cstddef>

// EnemyRobot は近戦ロボット（EnemyRobotMelee）。
enum class SceneObjectType { StageGround, StagePlatform, StageRamp, StageCylinder, Lucian, EnemyRobot, EnemyRobotRanged };
inline constexpr std::size_t kSceneObjectTypeCount = 7;
static_assert(static_cast<std::size_t>(SceneObjectType::EnemyRobotRanged) + 1 == kSceneObjectTypeCount);
