#pragma once

#include <cstdint>

// F3 の物件選択から開く独立した転場エディター。
namespace DebugUI_AnimationTransitions
{
    void Open();
    void Draw(std::uint64_t selectedObjectId);
}
