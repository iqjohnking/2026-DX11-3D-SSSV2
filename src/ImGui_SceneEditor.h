#pragma once

class SceneEditor;
class Game;
class Camera;
// 配置一覧、Inspector、Area 表示と選択中 Lucian のアニメーション編集を描く。
namespace ImGui_SceneEditor
{
    void Draw(SceneEditor& editor, Game& game, const Camera& camera, float width, float height, bool visible);
}
