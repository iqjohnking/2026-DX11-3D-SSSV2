#pragma once

#include <array>

#include "Scene/Definition/SceneObjectType.h"

class SceneEditor;
class Game;
/// 配置一覧、Inspector と選択中 Lucian のアニメーション編集を描く。
namespace ImGui_SceneEditor
{
    void Draw(SceneEditor& editor, Game& game, bool isVisible);
    /// Inspector を開いて前に出す。次に Inspector を描くときに行う。
    void FocusInspector();
    bool BeginSearchCombo(const char* label, const char* preview);
    bool SearchItem(const char* label, bool isSelected = false);
    void EndSearchCombo();
    /// 一覧と外輪郭の頁で使う、物件の種類の表示名。
    const char* ObjectTypeName(SceneObjectType type);
    /// 画面に並べる種類の順（地形、キャラクター、仕掛け）。enum の値は保存済みの設定が使うため並べ替えない。
    inline constexpr std::array<SceneObjectType, kSceneObjectTypeCount> kObjectTypeOrder = {
        SceneObjectType::StageGround, SceneObjectType::StagePlatform, SceneObjectType::StageRamp, SceneObjectType::StageCylinder, SceneObjectType::StageBuilding,
        SceneObjectType::Lucian, SceneObjectType::EnemyRobot, SceneObjectType::EnemyRobotRanged, SceneObjectType::EnemyRobotFlying, SceneObjectType::EnemyRobotBoss,
        SceneObjectType::StageDoor, SceneObjectType::Checkpoint, SceneObjectType::Goal
    };
}
