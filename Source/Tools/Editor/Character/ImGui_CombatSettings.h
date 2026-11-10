#pragma once

class SceneEditor;

// 敵ロボットと弾の共通設定の頁。設定ファイルから読んだ編集稿を持ち、Save でファイルへ書く。
// 敵は生成時にだけ設定ファイルを読むため、動いている敵へは場面を作り直して反映する。
namespace ImGui_CombatSettings
{
    void DrawEnemyMelee(SceneEditor& editor);
    void DrawEnemyRanged(SceneEditor& editor);
    void DrawEnemyAnimations(SceneEditor& editor);
    void DrawBullets(SceneEditor& editor);
    // 一覧の未保存の印に使う。
    bool IsEnemyMeleeModified();
    bool IsEnemyRangedModified();
    bool IsEnemyAnimationsModified();
    bool IsBulletsModified();
}
