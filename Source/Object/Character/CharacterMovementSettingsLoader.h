#pragma once

#include <string>
#include <nlohmann/json.hpp>

#include "Object/Character/CharacterMovementComponent.h"

/// 主役と敵の設定ファイルが共用する movement の読み書き。
namespace CharacterMovementSettingsLoader
{
    /// movement オブジェクトの全項目を読む。context は movement までの項目名。
    void Read(const nlohmann::json& object, CharacterMovementComponent::Settings& settings, const std::string& context);
    /// 全項目を object へ書く。既にある鍵の並びは保つ。
    void Write(nlohmann::ordered_json& object, const CharacterMovementComponent::Settings& settings);
}
