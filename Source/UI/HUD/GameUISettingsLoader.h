#pragma once

#include <string>
#include "UI/HUD/GameUISettings.h"

namespace GameUISettingsLoader
{
    bool Load(GameUISettings& outSettings, std::string& error);
}
