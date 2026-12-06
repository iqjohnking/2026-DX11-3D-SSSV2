#pragma once

#include "Scene/SceneFlow/SceneFlowData.h"

namespace SceneFlowLoader
{
    inline constexpr const char* kPath = "assets/settings/scene_flow.json";

    bool Load(SceneFlowData& outData, std::string& error);
}
