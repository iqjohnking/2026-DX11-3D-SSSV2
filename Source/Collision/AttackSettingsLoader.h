#pragma once

#include <string>
#include <nlohmann/json.hpp>

struct AttackSettings;

// 複数の戦闘データが共用する攻撃設定の変換。検証規則は従来のまま。
namespace AttackSettingsLoader
{
    void Read(const nlohmann::json& object, AttackSettings& attack, bool isAllRequired, const std::string& context);
    // 全項目を object へ書く。既にある鍵の並びは保つ。
    void Write(nlohmann::ordered_json& object, const AttackSettings& attack);
}
