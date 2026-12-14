#pragma once

class SceneEditor;
class Game;
enum class SceneObjectType;
/// 配置一覧、Inspector と選択中 Lucian のアニメーション編集を描く。
namespace ImGui_SceneEditor
{
    void Draw(SceneEditor& editor, Game& game, bool isVisible);
    /// Inspector を開いて前に出す。次に Inspector を描くときに行う。
    void FocusInspector();
    /// 一覧と外輪郭の頁で使う、物件の種類の表示名。
    const char* ObjectTypeName(SceneObjectType type);
}
