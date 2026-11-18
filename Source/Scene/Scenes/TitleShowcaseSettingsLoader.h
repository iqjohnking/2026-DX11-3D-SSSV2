#pragma once

#include <string>
#include "Scene/Scenes/TitleShowcaseSettings.h"

namespace TitleShowcaseSettingsLoader
{
    inline constexpr const char* kPath = "assets/settings/title_showcase_settings.json";

    bool Load(TitleShowcaseSettings& outSettings, std::string& error);
}
