#pragma once

#include <cstddef>

// EnemyRobot は近戦ロボット（EnemyRobotMelee）。
enum class SceneObjectType { StageGround, StagePlatform, StageRamp, StageCylinder, Lucian, EnemyRobot, EnemyRobotRanged, Goal, StageBuilding };
inline bool IsTerrainType(SceneObjectType type)
{
    return type == SceneObjectType::StageGround || type == SceneObjectType::StagePlatform ||
        type == SceneObjectType::StageRamp || type == SceneObjectType::StageCylinder || type == SceneObjectType::StageBuilding;
}
inline bool AllowsFullRotation(SceneObjectType type)
{
    return type == SceneObjectType::StageBuilding;
}
// カメラの避障と遮蔽の対象にできる種類か。
// 主役はカメラの追従先なので自分自身で遮れず、Goal の触発領域は視線の検索に参加しない。
// 場面の読み込みと編集画面が、この一か所の規則を共用する。
inline bool AllowsCameraQueries(SceneObjectType type)
{
    return type != SceneObjectType::Lucian && type != SceneObjectType::Goal;
}
// StageBuilding のモデル数（building_01 〜 building_11）。
inline constexpr int kStageBuildingModelCount = 11;
inline constexpr std::size_t kSceneObjectTypeCount = 9;
static_assert(static_cast<std::size_t>(SceneObjectType::StageBuilding) + 1 == kSceneObjectTypeCount);
