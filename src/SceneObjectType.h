#pragma once

#include <cstddef>

// EnemyRobot は近戦ロボット（EnemyRobotMelee）。
enum class SceneObjectType { StageGround, StagePlatform, StageRamp, StageCylinder, Lucian, EnemyRobot, EnemyRobotRanged, Goal };
inline constexpr std::size_t kSceneObjectTypeCount = 8;
static_assert(static_cast<std::size_t>(SceneObjectType::Goal) + 1 == kSceneObjectTypeCount);
