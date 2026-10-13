#pragma once

#include <cstdint>

class SceneBase;

namespace DebugUI_Shader
{
    void Draw(SceneBase* scene, std::uint64_t selectedObjectId);
}
