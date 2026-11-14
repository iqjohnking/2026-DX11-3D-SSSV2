#pragma once

#include <string>
#include "Scene/Scenes/TitleShowcaseSettings.h"

namespace TitleShowcaseSettingsLoader
{
    bool Load(TitleShowcaseSettings& outSettings, std::string& error);
}
