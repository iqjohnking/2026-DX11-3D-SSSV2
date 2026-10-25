#pragma once

#include <string>
#include "VictorySettings.h"

namespace VictorySettingsLoader
{
    bool Load(VictorySettings& outSettings, std::string& error);
}
