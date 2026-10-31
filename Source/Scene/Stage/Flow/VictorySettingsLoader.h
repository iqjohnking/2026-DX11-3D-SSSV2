#pragma once

#include <string>
#include "Scene/Stage/Flow/VictorySettings.h"

namespace VictorySettingsLoader
{
    bool Load(VictorySettings& outSettings, std::string& error);
}
