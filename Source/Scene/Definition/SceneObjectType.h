#pragma once

#include <cstddef>

// EnemyRobot は近戦ロボット（EnemyRobotMelee）。
enum class SceneObjectType { StageGround, StagePlatform, StageRamp, StageCylinder, Lucian, EnemyRobot, EnemyRobotRanged, Goal };
inline bool IsTerrainType(SceneObjectType type)
{
    return type == SceneObjectType::StageGround || type == SceneObjectType::StagePlatform ||
        type == SceneObjectType::StageRamp || type == SceneObjectType::StageCylinder;
}
// カメラの避障と遮蔽の対象にできる種類か。
// 主役はカメラの追従先なので自分自身で遮れず、Goal の触発領域は視線の検索に参加しない。
// 場面の読み込みと編集画面が、この一か所の規則を共用する。
inline bool AllowsCameraQueries(SceneObjectType type)
{
    return type != SceneObjectType::Lucian && type != SceneObjectType::Goal;
}
inline constexpr std::size_t kSceneObjectTypeCount = 8;
static_assert(static_cast<std::size_t>(SceneObjectType::Goal) + 1 == kSceneObjectTypeCount);
