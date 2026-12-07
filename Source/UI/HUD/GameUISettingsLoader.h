#pragma once

#include <string>
#include <nlohmann/json.hpp>
#include "UI/HUD/GameUISettings.h"

/// ゲーム中の HUD と演出表示の共通設定を読み込む。
namespace GameUISettingsLoader
{
    inline constexpr const char* kPath = "assets/settings/game_ui.json";
    GameUISettings Decode(const nlohmann::json& document);
    bool Load(GameUISettings& outSettings, std::string& error);
}
