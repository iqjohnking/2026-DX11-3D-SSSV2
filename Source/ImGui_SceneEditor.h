#pragma once

class SceneEditor;
class Game;
// 配置一覧、Inspector と選択中 Lucian のアニメーション編集を描く。
namespace ImGui_SceneEditor
{
    void Draw(SceneEditor& editor, Game& game, bool isVisible);
}
