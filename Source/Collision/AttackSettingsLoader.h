#pragma once

#include <string>
#include <nlohmann/json.hpp>

struct AttackSettings;

/// 複数の戦闘データが共用する攻撃設定の読み書き。鍵と値の型を確認し、攻撃として有効かどうかは読み込み側が確認する。
namespace AttackSettingsLoader
{
    /// JSON の各項目を検証して攻撃設定を更新する。isAllRequired が true なら全項目が必要。
    void Read(const nlohmann::json& object, AttackSettings& attack, bool isAllRequired, const std::string& context);
    /// 全項目を object へ書く。既にある鍵の並びは保つ。
    void Write(nlohmann::ordered_json& object, const AttackSettings& attack);
}
