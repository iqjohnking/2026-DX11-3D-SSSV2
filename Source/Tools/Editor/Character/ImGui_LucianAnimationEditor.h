#pragma once

#include <cstdint>

// 選択中 Lucian の動作・素材・遷移設定と再生プレビューを編集する。
// 編集稿と保存状態は SceneEditor が持つ。
class SceneEditor;

/// Lucian の動作、素材、遷移と再生プレビューを編集する。編集中の設定は SceneEditor が保持する。
namespace ImGui_LucianAnimationEditor
{
    // Keep は前回の分頁のまま開く。
    enum class Tab { Keep, Combat, Appearance };
    void Open(Tab tab = Tab::Keep);
    void Draw(std::uint64_t selectedObjectId, SceneEditor& editor, bool isVisible);
}
