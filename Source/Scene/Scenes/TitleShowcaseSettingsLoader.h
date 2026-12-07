#pragma once

#include <string>
#include "Scene/Scenes/TitleShowcaseSettings.h"

/// タイトル展示用の構図、キャラクター動作、表示設定を読み込む。
namespace TitleShowcaseSettingsLoader
{
    inline constexpr const char* kPath = "assets/settings/title_showcase_settings.json";

    bool Load(TitleShowcaseSettings& outSettings, std::string& error);
}
