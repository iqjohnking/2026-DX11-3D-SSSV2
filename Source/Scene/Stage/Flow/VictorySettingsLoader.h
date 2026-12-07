#pragma once

#include <string>
#include "Scene/Stage/Flow/VictorySettings.h"

/// 勝利時のカメラ、ポーズと通知音の設定を victory.json から読み込む。
namespace VictorySettingsLoader
{
    bool Load(VictorySettings& outSettings, std::string& error);
}
