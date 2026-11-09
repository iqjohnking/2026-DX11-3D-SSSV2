#pragma once

#include <string>

struct GameplayCameraSettings;

namespace GameplayCameraSettingsLoader
{
    constexpr const char* kPath = "assets/settings/gameplay_camera.json";
    bool Load(GameplayCameraSettings& outSettings, std::string& message);
}
