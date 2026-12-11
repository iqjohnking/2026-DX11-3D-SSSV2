#pragma once

#include <cstddef>

/// EnemyRobot は近戦ロボット（EnemyRobotMelee）。
enum class SceneObjectType { StageGround, StagePlatform, StageRamp, StageCylinder, Lucian, EnemyRobot, EnemyRobotRanged, Goal, StageBuilding, StageDoor, EnemyRobotFlying, Checkpoint, EnemyRobotBoss };
inline bool IsEnemyType(SceneObjectType type)
{
    return type == SceneObjectType::EnemyRobot || type == SceneObjectType::EnemyRobotRanged ||
        type == SceneObjectType::EnemyRobotFlying || type == SceneObjectType::EnemyRobotBoss;
}
inline bool IsTerrainType(SceneObjectType type)
{
    return type == SceneObjectType::StageDoor || type == SceneObjectType::StageGround || type == SceneObjectType::StagePlatform ||
        type == SceneObjectType::StageRamp || type == SceneObjectType::StageCylinder || type == SceneObjectType::StageBuilding;
}
/// 三軸とも回せる種類か。円柱と高さマップ付きの地面は衝突が直立を前提にするため Yaw のみ。
/// 読み込みと編集画面が、この一か所の規則を共用する。
inline bool AllowsFullRotation(SceneObjectType type, bool hasHeightmap)
{
    switch (type)
    {
    case SceneObjectType::StageBuilding:
    case SceneObjectType::StagePlatform:
    case SceneObjectType::StageDoor:
    case SceneObjectType::StageRamp:
        return true;
    case SceneObjectType::StageGround:
        return !hasHeightmap;
    default:
        return false;
    }
}
/// カメラの避障と遮蔽の対象にできる種類か。
/// 主役とゴール・検査点はカメラの衝突回避と遮蔽の対象外にする。
/// 場面の読み込みと編集画面が、この一か所の規則を共用する。
inline bool AllowsCameraQueries(SceneObjectType type)
{
    return type != SceneObjectType::Lucian && type != SceneObjectType::Goal && type != SceneObjectType::Checkpoint;
}
inline constexpr std::size_t kSceneObjectTypeCount = 13;
static_assert(static_cast<std::size_t>(SceneObjectType::EnemyRobotBoss) + 1 == kSceneObjectTypeCount);
