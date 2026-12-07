#pragma once

class SceneBase;
class SceneEditor;

/// 現在の光源を表示し、有効な光源プロファイルを選べるようにする。
namespace ImGui_LightingDebug
{
    /// 現在の光源を表示する。編集する場合は使用中の光源プロファイルを Inspector で選ぶ。
    void Draw(SceneBase* scene, SceneEditor& editor);
}
