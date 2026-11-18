#pragma once

#include "Scene/Flow/SceneFlowData.h"

namespace SceneFlowLoader
{
    inline constexpr const char* kPath = "assets/settings/scene_flow.json";

    bool Load(SceneFlowData& outData, std::string& error);
}
