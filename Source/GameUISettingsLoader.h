#pragma once

#include <string>
#include "GameUISettings.h"

namespace GameUISettingsLoader
{
    bool Load(GameUISettings& outSettings, std::string& error);
}
