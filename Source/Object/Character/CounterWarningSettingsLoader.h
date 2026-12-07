#pragma once

#include <string>
#include <nlohmann/json.hpp>

struct CounterWarningSettings;

/// 各敵人の攻撃設定が共用する予告設定の変換。
namespace CounterWarningSettingsLoader
{
    /// type は "justEvade" か "justParry"、seconds は正の秒数。両方必須。
    void Read(const nlohmann::json& object, CounterWarningSettings& warning, const std::string& context);
    void Write(nlohmann::ordered_json& object, const CounterWarningSettings& warning);
}
