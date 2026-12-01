#pragma once

#include <string>
#include <nlohmann/json.hpp>
#include "UI/HUD/GameUISettings.h"

namespace GameUISettingsLoader
{
    inline constexpr const char* kPath = "assets/settings/game_ui.json";
    GameUISettings Decode(const nlohmann::json& document);
    bool Load(GameUISettings& outSettings, std::string& error);
}
