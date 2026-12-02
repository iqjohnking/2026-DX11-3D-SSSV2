#pragma once

class SceneEditor;
class Game;
// 配置一覧、Inspector と選択中 Lucian のアニメーション編集を描く。
namespace ImGui_SceneEditor
{
    void Draw(SceneEditor& editor, Game& game, bool isVisible);
    // Lucian Editor の Combat／Appearance 分頁。どちらも設定ファイルだけを読み書きし、主役がいなくても使える。
    void DrawLucianCombat(SceneEditor& editor);
    void DrawLucianAppearance(SceneEditor& editor);
    bool IsLucianCombatModified();
}
