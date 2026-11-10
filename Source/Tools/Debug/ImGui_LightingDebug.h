#pragma once

class SceneBase;
class SceneEditor;

namespace ImGui_LightingDebug
{
    // 表示は現在値だけ。編集は editor の選択を生効中の profile へ移して Inspector で行う。
    void Draw(SceneBase* scene, SceneEditor& editor);
}
