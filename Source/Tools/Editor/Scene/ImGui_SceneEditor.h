#pragma once

class SceneEditor;
class Game;
enum class SceneObjectType;
/// 配置一覧、Inspector と選択中 Lucian のアニメーション編集を描く。
namespace ImGui_SceneEditor
{
    void Draw(SceneEditor& editor, Game& game, bool isVisible);
    void FocusOutline(SceneEditor& editor, SceneObjectType type);
}
