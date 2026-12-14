#pragma once

#include <vector>

#include "Tools/Editor/ImGui_GameSettings.h"

class SceneEditor;

/// 敵ロボットと弾の設定画面。ファイルから読んだ編集用の値を持ち、Save で書き戻す。
/// 敵は生成時にだけ設定ファイルを読むため、動いている敵へは場面を作り直して反映する。
namespace ImGui_CombatSettings
{
    void DrawEnemyMelee(SceneEditor& editor);
    void DrawEnemyRanged(SceneEditor& editor);
    void DrawEnemyFlying(SceneEditor& editor);
    void DrawEnemyBoss(SceneEditor& editor);
    void DrawEnemyAnimations(SceneEditor& editor);
    void DrawBullets(SceneEditor& editor);
    /// 一覧の未保存の印に使う。
    bool IsEnemyMeleeModified();
    bool IsEnemyRangedModified();
    bool IsEnemyFlyingModified();
    bool IsEnemyBossModified();
    bool IsEnemyAnimationsModified();
    bool IsBulletsModified();
    /// 未保存の頁を「全部保存」の対象に加える。
    void AddUnsaved(std::vector<ImGui_GameSettings::UnsavedItem>& items);
}
