#pragma once

#include <map>
#include <string>
#include "Camera/GameplayCameraSettings.h"

using CameraShotPresets = std::map<std::string, CameraShotSettings, std::less<>>;

namespace CameraShotSettingsLoader
{
    inline constexpr const char* kPath = "assets/settings/camera_shots.json";
    bool Load(CameraShotPresets& presets, std::string& error);
#if defined(_DEBUG)
    bool Save(const CameraShotPresets& presets, std::string& error);
#endif
}
