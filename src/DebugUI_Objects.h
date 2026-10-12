#pragma once
#include <cstdint>
class GameObjectCollection;
namespace DebugUI_Objects
{
    void Draw(GameObjectCollection* objects, const char* sceneName, std::uint64_t& selectedObjectId);
}
