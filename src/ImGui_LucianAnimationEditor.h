#pragma once

#include <cstdint>

// 選択中 Lucian のアニメーション遷移設定と再生プレビューを編集する。
class LucianAnimationTransitions;

namespace ImGui_LucianAnimationEditor
{
    void Open();
    bool Draw(std::uint64_t selectedObjectId, LucianAnimationTransitions& settings, bool visible);
}
