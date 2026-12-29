#pragma once

class Camera;
class GameUIManager;
struct GameUIState;
struct UiTextData;

/// 戦闘 HUD の設定を編集する窓。未保存の編集稿は、ゲームシーンを作り直しても残す。
namespace ImGui_CombatHUD
{
    /// 新しいゲームシーンの HUD を初期化した直後に呼ぶ。プレビューを止め、未保存の編集稿があれば hud へ反映する。
    void BeginScene(GameUIManager& hud, const UiTextData& texts);
    /// HUD を描く直前に呼ぶ。プレビュー中は state の表示値だけを書き換える。
    void Draw(GameUIManager& hud, const UiTextData& texts, const Camera& camera, GameUIState& state);
    bool IsModified();
}
