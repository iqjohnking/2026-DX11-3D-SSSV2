#pragma once
#include <cstdint>
class ObjectManager;
namespace DebugUI_Objects
{
    void Draw(ObjectManager* objects, const char* sceneName, std::uint64_t& selectedObjectId);
}
