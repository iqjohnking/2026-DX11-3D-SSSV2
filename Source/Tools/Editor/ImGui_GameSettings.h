#pragma once

#include <functional>
#include <string>

class SceneEditor;
class Game;
enum class SceneObjectType;

/// 全ステージ共通のゲーム設定（Game Settings）。調べたい主題ごとに左の分類から頁を選び、右に描く。どのファイルに入るかは各頁が受け持つ。
/// 上端に未保存の一覧と「Save game settings」を置く。関卡の選択とは別に頁を覚える。
namespace ImGui_GameSettings
{
    enum class Page { None, LucianFootsteps, LucianAppearance, SwordTrail, SecondaryMotion,
        EnemyMelee, EnemyRanged, EnemyFlying, EnemyBoss, EnemyAnimations, Bullets,
        HitStop, HitCameraShake, HitVibration, PlayerHit, SwordKill, JustEvade, JustEvadeEffects, Drone, LockOnCamera, CameraShots, CameraAutoTurn, CameraOcclusion,
        Rendering, Outlines, Footprints, SceneTransition };

    /// 「Save game settings」の対象一件。Save は失敗時に false と理由を返す。成功したら未保存の印を消すのも Save の役目。
    struct UnsavedItem
    {
        std::string Label;
        std::function<bool(std::string&)> Save;
    };

    void Draw(SceneEditor& editor, Game& game);
    /// 窓を開いて前に出す。None なら今の頁のまま。
    void Open(Page page = Page::None);
    void OpenCameraShot(const std::string& name);
    /// Outlines 頁を開き、その種類の外輪郭を展開して見せる。
    void FocusOutline(SceneObjectType type);
}
