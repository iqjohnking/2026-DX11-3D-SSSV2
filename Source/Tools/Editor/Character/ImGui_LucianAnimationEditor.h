#pragma once

#include <cstdint>

// 選択中 Lucian の動作・素材・遷移設定と再生プレビューを編集する。
// 編集稿と保存状態は SceneEditor が持つ。
class SceneEditor;

/// Action Editor の窓。Lucian の動作、アニメーション、ブレンドと再生プレビューを編集する。
/// 数値だけの設定は Settings 窓にある。編集中の設定は SceneEditor が保持する。
namespace ImGui_LucianAnimationEditor
{
    enum class Tab { None, Actions, Animations, Blends };
    void Open(Tab tab = Tab::None);
    void Draw(std::uint64_t selectedObjectId, SceneEditor& editor, bool isVisible);
}
