#pragma once

#include <cstddef>

// EnemyRobot は近戦ロボット（EnemyRobotMelee）。
enum class SceneObjectType { StageGround, StagePlatform, StageRamp, StageCylinder, Lucian, EnemyRobot, EnemyRobotRanged, Goal };
inline bool IsTerrainType(SceneObjectType type)
{
    return type == SceneObjectType::StageGround || type == SceneObjectType::StagePlatform ||
        type == SceneObjectType::StageRamp || type == SceneObjectType::StageCylinder;
}
inline constexpr std::size_t kSceneObjectTypeCount = 8;
static_assert(static_cast<std::size_t>(SceneObjectType::Goal) + 1 == kSceneObjectTypeCount);
