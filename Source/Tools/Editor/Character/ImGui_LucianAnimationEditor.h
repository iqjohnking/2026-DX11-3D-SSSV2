#pragma once

#include <cstdint>

// 選択中 Lucian の動作・素材・遷移設定と再生プレビューを編集する。
// 編集稿と保存状態は SceneEditor が持つ。
class SceneEditor;

namespace ImGui_LucianAnimationEditor
{
    void Open();
    void Draw(std::uint64_t selectedObjectId, SceneEditor& editor, bool isVisible);
}
