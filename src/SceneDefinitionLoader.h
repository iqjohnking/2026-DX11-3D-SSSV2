#pragma once

#include <string>
#include <nlohmann/json.hpp>
#include "SceneDefinition.h"

namespace SceneDefinitionLoader
{
    // 解析失敗時は出力を変更しない。素材パスの解決は ResourceManager に任せる。
    bool Decode(const nlohmann::json& document, SceneDefinition& outDefinition, std::string& error);
    bool Load(const std::string& filePath, SceneDefinition& outDefinition, std::string& error);
}
