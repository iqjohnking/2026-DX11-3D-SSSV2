#pragma once

#include <string>
#include <nlohmann/json.hpp>

struct AttackWarningSettings;

/// 各敵人の攻撃設定が共用する攻撃予告の設定の変換。
namespace AttackWarningSettingsLoader
{
    /// type は "justEvade" か "justParry"、seconds は正の秒数。両方必須。
    void Read(const nlohmann::json& object, AttackWarningSettings& warning, const std::string& context);
    void Write(nlohmann::ordered_json& object, const AttackWarningSettings& warning);
}
